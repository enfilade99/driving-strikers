// Copyright (C) 2025 Reality Jump and LD2K
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <https://www.gnu.org/licenses/>.

#include <cstring>
#include <simulant/logging.h>

#include "utils.h"
#include "server.h"
#include "netcode/netcode.h"

#define MAX_QUEUED_PACKETS 64

namespace smlt {
namespace network {

Server::Server(NetworkManager *manager, const NetLoc &address, const ServerConfig& config):
    manager_(manager),
    config_(config),
    final_address_(address.to_string()) {

    assert(config_.max_clients <= NETCODE_MAX_CLIENTS);
}

Server::~Server() {
    if(netcode_server_) {
        netcode_server_stop(netcode_server_);
        netcode_server_destroy(netcode_server_);
        netcode_server_ = nullptr;
    }
}

bool Server::start() {
    S_INFO("Beginning netcode server boot");

    struct netcode_server_config_t server_config;
    netcode_default_server_config(&server_config);

    server_config.connect_disconnect_callback = &Server::connect_disconnect_callback;
    server_config.callback_context = this;

    // FIXME: Only use this for non-public games!
    server_config.verify_server_address_in_connect_token = 0;

    server_config.protocol_id = manager_->config->protocol_id;
    std::memcpy(
        &server_config.private_key,
        manager_->config->private_key,
        NETCODE_KEY_BYTES
    );

    S_INFO("Creating netcode server");
    netcode_server_ = netcode_server_create(
        final_address_.c_str(),
        &server_config,
        manager_->network_time()
    );

    if(!netcode_server_) {
        S_ERROR("There was an error creating the netcode server!");
        return false;
    }

    S_INFO("Starting netcode server");
    netcode_server_start(netcode_server_, config_.max_clients);

    S_INFO("Netcode server started");
    return true;
}

void Server::stop() {
    netcode_server_stop(netcode_server_);
    netcode_server_destroy(netcode_server_);
    netcode_server_ = nullptr;
}

bool Server::send(MessageTypeID id, const NetworkStream &data, ClientID client) {
    smlt::thread::Lock<smlt::thread::RecursiveMutex> lock(clients_mutex_);

    /* DC99: ids are slots, not positions. Slot 2 is valid even when only one player is left */
    if(client != -1 && !clients_.count(client)) {
        return false;
    }

    if(data.size() >= NETCODE_MAX_PACKET_SIZE) {
        S_ERROR("Couldn't send packet as data size was >= {0} bytes", NETCODE_MAX_PACKET_SIZE);
        return false;
    }

    MessageTypeID nbo = to_network(id);
    uint8_t* ptr = (uint8_t*) &nbo;

    auto packet = NetworkStream();
    packet.push_back(*ptr);
    packet.push_back(*(ptr + 1));

    packet.insert(packet.end(), data.begin(), data.end());

    /* Send to all clients if the ID is -1 */
    if(client == -1) {
        smlt::thread::Lock<smlt::thread::Mutex> l(outbox_mutex_);
        outbox_.push(packet);
    } else {
        auto& c = clients_[client];
        smlt::thread::Lock<smlt::thread::Mutex> l(c->outbox_mutex_);
        c->outbox_.push(packet);
    }
    return true;
}

smlt::optional<MessageTypeID> Server::peek(ClientID client) const {
    smlt::thread::Lock<smlt::thread::RecursiveMutex> lock(clients_mutex_);

    if(client < 0 || !clients_.count(client)) {
        S_WARN("No such client when peeking packet");
        return smlt::optional<MessageTypeID>();
    }

    auto& c = clients_.at(client);

    smlt::thread::Lock<smlt::thread::Mutex> l(
        *const_cast<smlt::thread::Mutex*>(&c->received_mutex_)
    );

    auto& packets = c->received_packets;
    if(packets.empty()) {
        return smlt::optional<MessageTypeID>();
    }

    return packets.front().id;
}

bool Server::skip(ClientID client) {
    smlt::thread::Lock<smlt::thread::RecursiveMutex> lock(clients_mutex_);
    if(!clients_.count(client)) {
        return false;
    }

    auto& c = clients_.at(client);

    smlt::thread::Lock<smlt::thread::Mutex> l(c->received_mutex_);
    if(!c->received_packets.empty()) {
        c->received_packets.pop();
        return true;
    }

    return false;
}

std::size_t Server::client_count() const {
    smlt::thread::Lock<smlt::thread::RecursiveMutex> lock(clients_mutex_);

    return clients_.size();
}

std::vector<ClientID> Server::client_ids() const {
    smlt::thread::Lock<smlt::thread::RecursiveMutex> lock(clients_mutex_);

    std::vector<ClientID> ret;
    for(auto& p: clients_) {
        ret.push_back(p.first);
    }

    return ret;
}

int16_t Server::client_index(ClientID cid) const {
    smlt::thread::Lock<smlt::thread::RecursiveMutex> lock(clients_mutex_);

    auto it = std::find_if(clients_.begin(), clients_.end(), [=](const std::pair<ClientID, std::shared_ptr<RemoteClient>>& p) -> bool {
        return p.first == cid;
    });

    if(it == clients_.end()) {
        return -1;
    }

    return std::distance(clients_.begin(), it);
}

smlt::optional<std::string> Server::client_extra_data(ClientID client) const {
    smlt::thread::Lock<smlt::thread::RecursiveMutex> lock(clients_mutex_);

    if(!clients_.count(client)) {
        return smlt::optional<std::string>();
    }

    return clients_.at(client)->extra_data;
}

void Server::update(uint64_t network_time) {
    if(!netcode_server_) {
        /* Server hasn't been started yet */
        return;
    }

    netcode_server_update(netcode_server_, network_time);

    smlt::thread::Lock<smlt::thread::RecursiveMutex> lock(clients_mutex_);

    for(auto& c: clients_) {
        if (netcode_server_client_connected(netcode_server_, c.first)) {
            /* Now receive packets from the client */
            while(true) {
                int packet_bytes;
                uint64_t packet_sequence;
                void* packet = netcode_server_receive_packet(netcode_server_, c.first, &packet_bytes, &packet_sequence);

                if (!packet) {
                    break;
                }

                if(packet_bytes < 2) {
                    netcode_server_free_packet(netcode_server_, packet);
                    continue;
                }

                /* First two bytes of the packet will be the message ID */
                char mid [] = {
                    ((char*) packet)[0],
                    ((char*) packet)[1]
                };

                MessageTypeID id = *((MessageTypeID*) &mid);
                id = from_network(id);

                if(c.second->received_packets.size() < MAX_QUEUED_PACKETS) {
                    ReceivedPacket p;
                    p.id = id;
                    p.data = (packet_bytes > 2) ? NetworkStream((uint8_t*) packet + 2, (uint8_t*) packet + packet_bytes) : NetworkStream();
                    p.sequence = packet_sequence;
                    c.second->received_packets.push(p);
                } else {
                    S_WARN_ONCE("Dropping packet as MAX_QUEUED_PACKETS reached for client {0}", c.first);
                }

                netcode_server_free_packet(netcode_server_, packet);
            }

            smlt::thread::Lock<smlt::thread::Mutex> l(c.second->outbox_mutex_);
            while(!c.second->outbox_.empty()) {
                auto packet = c.second->outbox_.front();
                c.second->outbox_.pop();
                netcode_server_send_packet(netcode_server_, c.first, (const uint8_t*) &packet[0], packet.size());
            }
        }
    }

    smlt::thread::Lock<smlt::thread::Mutex> l(outbox_mutex_);
    while(!outbox_.empty()) {
        auto packet = outbox_.front();
        outbox_.pop();

        for(auto& client: clients_) {
            netcode_server_send_packet(netcode_server_, client.first, (const uint8_t*) &packet[0], packet.size());
        }
    }
}

void Server::connect_disconnect_callback(void *self, int client_id, int connected) {
    Server* _this = (Server*) self;
    assert(_this);

    smlt::thread::Lock<smlt::thread::RecursiveMutex> lock(_this->clients_mutex_);

    if(!connected) {
        assert(_this->clients_.count(client_id));

        uint8_t* user_data = (uint8_t*) netcode_server_client_user_data(_this->netcode_server_, client_id);

        auto idx = _this->client_index(client_id);

        /* Must be a disconnection */                
        _this->clients_.erase(client_id);
        _this->signal_client_disconnected_(client_id, idx, user_data, NETCODE_USER_DATA_BYTES);

        S_INFO("Client {0} was disconnected", client_id);
    } else {
        uint8_t* user_data = (uint8_t*) netcode_server_client_user_data(_this->netcode_server_, client_id);

        auto client = std::make_shared<RemoteClient>();
        auto data = std::string((const char*) user_data, 255);
        client->extra_data = std::string(data.c_str());

        _this->clients_.insert(std::make_pair(client_id, client));
        _this->signal_client_connected_(client_id, user_data, NETCODE_USER_DATA_BYTES);
        S_INFO("Client {0} was connected with user_data {1}", client_id, client->extra_data);
    }
}


}
}
