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

#include "client.h"
#include "netcode/netcode.h"
#include "network_manager.h"
#include "simulant/logging.h"
#include "simulant/application.h"

#define MAX_QUEUED_PACKETS 64
#define CONNECT_TOKEN_EXPIRY 30
#define CONNECT_TOKEN_TIMEOUT 15

namespace smlt {
namespace network {

Client::Client(NetworkManager *manager, const std::string& connect_token):
    manager_(manager),
    connect_token_(connect_token) {


}

Client::Client(NetworkManager *manager, const NetLoc& addr):
    manager_(manager),
    final_address_(addr.to_string()) {

}

Client::~Client() {
    if(netcode_client_) {
        stop();
    }
}

bool Client::start(const std::string& extra_data) {
    if(extra_data.length() >= 256) {
        S_ERROR("extra_data must not exceed 256 bytes");
        return false;
    }

    S_INFO("Making connection with server ({0}) with data: '{1}'", final_address_, extra_data);

    struct netcode_client_config_t client_config;
    netcode_default_client_config( &client_config );

    client_config.state_change_callback = &Client::state_change_callback;
    client_config.callback_context = this;

    assert(!netcode_client_);

    netcode_client_ = netcode_client_create(
        "0.0.0.0",
        &client_config,
        manager_->network_time()
    );

    if(connect_token_.empty()) {
        uint64_t client_id = 0;
        netcode_random_bytes((uint8_t*) &client_id, 8);

        uint8_t connect_token[NETCODE_CONNECT_TOKEN_BYTES];

        const char* server_address = final_address_.c_str();

        uint8_t* user_data = (extra_data.empty()) ? (uint8_t*) "NULL" : (uint8_t*) extra_data.c_str();

        if (netcode_generate_connect_token(
            1, &server_address, &server_address,
            -1,  // never expire the connect token in direct connections
            CONNECT_TOKEN_TIMEOUT,
            client_id,
            manager_->config->protocol_id,
            manager_->config->private_key,
            user_data,
            connect_token
        ) != NETCODE_OK) {
            S_ERROR( "Failed to generate connect token");
            return false;
        }
        netcode_client_connect(netcode_client_, connect_token);
    } else {
        netcode_client_connect(netcode_client_, (uint8_t*) connect_token_.c_str());
    }

    post_coroutines_connection_ = smlt::get_app()->signal_post_coroutines().connect(std::bind(&Client::on_post_coroutines, this));

    return true;
}

void Client::stop() {
    post_coroutines_connection_.disconnect();

    netcode_client_disconnect(netcode_client_);
    netcode_client_destroy(netcode_client_);
    netcode_client_ = nullptr;
}

ClientState Client::state() const {
    if(!netcode_client_) {
        return CLIENT_STATE_DISCONNECTED;
    }

    return (ClientState) netcode_client_state(netcode_client_);
}

int32_t Client::id() const {
    return netcode_client_index(netcode_client_);
}

void Client::on_post_coroutines() {
    static bool running = false;

    /* Avoid nested calls to this if coroutines are being run from withni
     * a post-coroutine signal. Ewww... */
    if(running) {
        return;
    }

    smlt::thread::Lock<smlt::thread::Mutex> lock(post_coroutines_mutex_);

    running = true;
    while(!post_coroutines_queue_.empty()) {
        auto func = post_coroutines_queue_.front();
        post_coroutines_queue_.pop_front();
        func();
    }
    running = false;
}

void Client::do_state_change(int last_state, int new_state) {
    assert(last_state != new_state);

    if(new_state <= NETCODE_CLIENT_STATE_DISCONNECTED && last_state > NETCODE_CLIENT_STATE_DISCONNECTED) {
        signal_disconnected_();
    } else if(new_state == NETCODE_CLIENT_STATE_CONNECTED && last_state <= NETCODE_CLIENT_STATE_DISCONNECTED) {
        signal_connected_();
    }
}

void Client::state_change_callback(void* self, int last_state, int new_state) {
    Client* _this = (Client*) self;

    smlt::thread::Lock<smlt::thread::Mutex> lock(_this->post_coroutines_mutex_);
    _this->post_coroutines_queue_.push_back(std::bind(&Client::do_state_change, _this, last_state, new_state));
}

smlt::optional<MessageTypeID> Client::peek() const {
    smlt::thread::Lock<smlt::thread::Mutex> lock(received_mutex_);

    if(received_packets_.empty()) {
        return smlt::optional<MessageTypeID>();
    }

    return received_packets_.front().id;
}

bool Client::skip() {
    smlt::thread::Lock<smlt::thread::Mutex> lock(received_mutex_);

    if(!received_packets_.empty()) {
        received_packets_.pop();
        return true;
    }

    return false;
}

bool Client::send(MessageTypeID id, const NetworkStream& data) {
    if(data.size() >= NETCODE_MAX_PACKET_SIZE) {
        S_ERROR("Couldn't send packet as data size was >= {0} bytes", NETCODE_MAX_PACKET_SIZE);
        return false;
    }

    smlt::thread::Lock<smlt::thread::Mutex> lock(outbox_mutex_);

    if(outbox_.size() >= MAX_QUEUED_PACKETS) {
        S_ERROR("Couldn't send packet as outbox was full");
        return false;
    }

    MessageTypeID nbo = to_network(id);
    const uint8_t* ptr = (uint8_t*) &nbo;
    auto packet = NetworkStream(ptr, ptr + 2);
    packet.insert(packet.end(), data.begin(), data.end());
    S_INFO("Sending packet: {0}\n", id);
    outbox_.push(packet);
    return true;
}

void Client::update(uint64_t network_time) {
    if(!netcode_client_) {
        /* Client hasn't been started yet */
        return;
    }

    netcode_client_update(netcode_client_, network_time);
    auto state = netcode_client_state(netcode_client_);
    /* > DISCONNECTED is basically any connected status */
    if (state > NETCODE_CLIENT_STATE_DISCONNECTED) {
        while(1) {
            int packet_bytes = 0;
            uint64_t packet_sequence = 0;

            uint8_t* packet = netcode_client_receive_packet(netcode_client_, &packet_bytes, &packet_sequence );
            if (!packet) {
                break;
            }

            /* First two bytes of the packet will be the message ID */
            char mid [] = {
                ((char*) packet)[0],
                ((char*) packet)[1]
            };

            MessageTypeID id = *((MessageTypeID*) &mid);
            id = from_network(id);

            smlt::thread::Lock<smlt::thread::Mutex> lock(received_mutex_);

            if(received_packets_.size() < MAX_QUEUED_PACKETS) {
                ReceivedPacket p;
                p.id = id;
                p.data = (packet_bytes > 2) ? NetworkStream((uint8_t*) packet + 2, packet + packet_bytes) : NetworkStream();
                p.sequence = packet_sequence;
                received_packets_.push(p);
            } else {
                S_WARN("Dropping packet as MAX_QUEUED_PACKETS reached");
            }

            netcode_client_free_packet(netcode_client_, packet);
        }

        {
            smlt::thread::Lock<smlt::thread::Mutex> lock(outbox_mutex_);
            while(!outbox_.empty()) {
                auto packet = outbox_.front();
                outbox_.pop();
                netcode_client_send_packet(netcode_client_, (const uint8_t*) &packet[0], packet.size());
            }
        }
    } else {
        smlt::thread::Lock<smlt::thread::Mutex> lock(outbox_mutex_);
        if(!outbox_.empty()) {
            S_WARN("Flushing the outbox as connection has been lost");
            while(!outbox_.empty()) {
                outbox_.pop();
            }
        }
    }
}



}
}
