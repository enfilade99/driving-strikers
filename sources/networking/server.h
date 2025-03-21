/*
 * Copyright (C) 2025 Reality Jump and LD2K
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <simulant/generic/optional.h>
#include <simulant/generic/managed.h>
#include <simulant/coroutines/helpers.h>
#include <simulant/signals/signal.h>

#include <cstdint>
#include <string>
#include <memory>
#include <functional>
#include <map>
#include <list>
#include <queue>

#include "common.h"
#include "network_manager.h"
#include "utils.h"

struct netcode_server_t;

namespace smlt {
namespace network {

class NetworkManager;

typedef sig::signal<void (ClientID, const uint8_t*, uint32_t)> ClientConnectedSignal;
typedef sig::signal<void (ClientID, uint16_t, const uint8_t*, uint32_t)> ClientDisconnectedSignal;

typedef std::function<void (MessageTypeID type, const NetworkStream& data)> MessageHandler;

class Server:
    public RefCounted<Server> {

    DEFINE_SIGNAL(ClientConnectedSignal, signal_client_connected);
    DEFINE_SIGNAL(ClientDisconnectedSignal, signal_client_disconnected);

public:
    Server(NetworkManager* manager,
        const NetLoc& address,
        const ServerConfig& config=ServerConfig()
    );

    ~Server();

    bool start();
    void stop();

    /* Send data to all clients, or the specified client */
    bool send(MessageTypeID id, const NetworkStream& data, ClientID client = -1);

    template<typename Message>
    bool send(MessageTypeID id, const Message& msg, ClientID client = -1) {
        auto data = manager_->serialization->serialize(msg);
        if(data) {
            return send(id, data.value(), client);
        } else {
            return false;
        }
    }

    /* Return the ID of the next packet received from the client without
     * processing it. False-y if there are no packets */
    smlt::optional<MessageTypeID> peek(ClientID client) const;

    /* Skip the next message */
    bool skip(ClientID client);

    /* Receive a message. Use peek() first to check that the deserialization will work */
    template<typename Message>
    smlt::optional<Message> receive(ClientID client, uint64_t* sequence=nullptr) {
        smlt::thread::Lock<smlt::thread::RecursiveMutex> lock(clients_mutex_);

        if(client < 0 || !clients_.count(client)) {
            S_WARN("No such client when peeking packet");
            return smlt::optional<Message>();
        }

        auto& c = clients_.at(client);

        smlt::thread::Lock<smlt::thread::Mutex> l(c->received_mutex_);

        if(c->received_packets.empty()) {
            return smlt::optional<Message>();
        }

        auto p = c->received_packets.front();
        c->received_packets.pop();

        if(sequence) {
            *sequence = p.sequence;
        }

        return manager_->serialization->deserialize<Message>(p.data);
    }

    /* Find the number of connected clients */
    std::size_t client_count() const;

    /* Find a list of currently connected client IDs */
    std::vector<ClientID> client_ids() const;

    /* Find the index (0 - MAX) of the client ID in the client ID map
     * when the ClientIDs are sorted in order */
    int16_t client_index(ClientID cid) const;

    smlt::optional<std::string> client_extra_data(ClientID client) const;

    void register_message_handler(
        MessageTypeID type_id,
        MessageHandler handler
    );

    smlt::optional<IPAddress> local_address() const {
        return IPAddress::from_string(final_address_);
    }

private:
    NetworkManager* manager_ = nullptr;

    ServerConfig config_;
    std::string final_address_;
    int max_allowed_clients_ = 0;

    struct RemoteClient {
        std::string extra_data;
        std::queue<ReceivedPacket> received_packets;
        smlt::thread::Mutex received_mutex_;

        std::queue<NetworkStream> outbox_;
        smlt::thread::Mutex outbox_mutex_;
    };

    smlt::thread::Mutex outbox_mutex_;
    std::queue<NetworkStream> outbox_;

    mutable smlt::thread::RecursiveMutex clients_mutex_;
    std::map<ClientID, std::shared_ptr<RemoteClient>> clients_;
    std::map<MessageTypeID, MessageHandler> handlers_;

    friend class NetworkManager;

    void update(uint64_t network_time);

    struct ::netcode_server_t* netcode_server_ = nullptr;

    static void connect_disconnect_callback(void* self, int client_id, int);
};

}
}
