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

#include <queue>
#include <list>
#include <functional>
#include <simulant/generic/managed.h>
#include "common.h"
#include "utils.h"
#include "network_manager.h"

struct netcode_client_t;

namespace smlt {
namespace network {

class NetworkManager;

typedef sig::signal<void ()> DisconnectedSignal;
typedef sig::signal<void ()> ConnectedSignal;

enum ClientState {
    CLIENT_STATE_TOKEN_EXPIRED = -6,
    CLIENT_STATE_TOKEN_INVALID = -5,
    CLIENT_STATE_CONNECTION_TIMED_OUT = -4,
    CLIENT_STATE_CONNECTION_RESPONSE_TIMED_OUT = -3,
    CLIENT_STATE_CONNECTION_REQUEST_TIMED_OUT = -2,
    CLIENT_STATE_CONNECTION_DENIED = -1,
    CLIENT_STATE_DISCONNECTED = 0,
    CLIENT_STATE_SENDING_CONNECTION_REQUEST = 1,
    CLIENT_STATE_SENDING_CONNECTION_RESPONSE = 2,
    CLIENT_STATE_CONNECTED = 3
};

class Client:
    public RefCounted<Client> {

    DEFINE_SIGNAL(ConnectedSignal, signal_connected);
    DEFINE_SIGNAL(DisconnectedSignal, signal_disconnected);

public:
    Client(NetworkManager* manager, const std::string& connect_token);
    Client(NetworkManager* manager, const NetLoc& address);

    ~Client();
    /* Send data to the server. Returns true on success */
    bool send(MessageTypeID id, const NetworkStream& data);

    template<typename Message>
    bool send(MessageTypeID id, const Message& msg) {
        auto data = manager_->serialization->serialize(msg);
        if(data) {
            return send(id, data.value());
        } else {
            return false;
        }
    }

    /* Peek the next received message ID */
    smlt::optional<MessageTypeID> peek() const;

    /* Skip the next message */
    bool skip();

    /* Receive a message. Use peek() first to check that the deserialization will work */
    template<typename Message>
    smlt::optional<Message> receive(uint64_t* sequence=nullptr) {
        smlt::thread::Lock<smlt::thread::Mutex> lock(received_mutex_);

        if(received_packets_.empty()) {
            return smlt::optional<Message>();
        }

        auto p = received_packets_.front();
        received_packets_.pop();

        if(sequence) {
            *sequence = p.sequence;
        }

        return manager_->serialization->deserialize<Message>(p.data);
    }


    bool is_connected() const;

    bool start(const std::string &extra_data="");
    void stop();

    ClientState state() const;

    int32_t id() const;
private:
    NetworkManager* manager_ = nullptr;

    std::string connect_token_;
    std::string final_address_;

    mutable smlt::thread::Mutex received_mutex_;
    std::queue<ReceivedPacket> received_packets_;

    /* Packets queued to send to the server */
    mutable smlt::thread::Mutex outbox_mutex_;
    std::queue<NetworkStream> outbox_;

    friend class NetworkManager;

    void update(uint64_t network_time);

    struct ::netcode_client_t* netcode_client_ = nullptr;

    void do_state_change(int last_state, int new_state);
    void on_post_coroutines();

    static void state_change_callback(void* self, int last_state, int new_state);

    smlt::thread::Mutex post_coroutines_mutex_;
    smlt::sig::connection post_coroutines_connection_;
    std::list<std::function<void ()>> post_coroutines_queue_;
};

}
}
