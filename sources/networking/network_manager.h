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
#include <simulant/generic/any/any.h>
#include <simulant/signals/signal.h>

#include <cstdint>
#include <string>
#include <memory>
#include <functional>
#include <map>
#include <list>

#include "simulant/generic/property.h"
#include "common.h"
#include "utils.h"

namespace smlt {
namespace network{

struct Address;

enum NetworkMode {
    NETWORK_MODE_CLIENT,
    NETWORK_MODE_SERVER,
    NETWORK_MODE_CLIENT_SERVER,
    NETWORK_MODE_INVALID
};

enum MatchmakerMode {
    MATCHMAKER_MODE_DIRECT,
    MATCHMAKER_MODE_ONLINE
};

struct ReceivedPacket {
    MessageTypeID id;
    NetworkStream data;
    uint64_t sequence;
};

class Client;
class Server;

class SerializationManager {
private:
    template<typename Message>
    struct SerializationPair {
        std::function<NetworkStream (const Message&) > serialize;
        std::function<Message (const NetworkStream&)> deserialize;
    };

public:
    /* Register a message serializer, will return true on success
     * or false if the serializer already exists */
    template<typename Message, typename Serializer, typename Deserializer>
    bool register_serializer(Serializer&& serializer, Deserializer&& deserializer) {
        auto it = serializers_.find(typeid(Message).hash_code());
        if(it != serializers_.end()) {
            return false;
        }

        SerializationPair<Message> pair;
        pair.serialize = serializer;
        pair.deserialize = deserializer;

        serializers_[typeid(Message).hash_code()] = pair;
        return true;
    }

    template<typename Message>
    smlt::optional<NetworkStream> serialize(const Message& msg) {
        auto it = serializers_.find(typeid(Message).hash_code());
        if(it == serializers_.end()) {
            return smlt::optional<NetworkStream>();
        }

        auto pair = smlt::any_cast<SerializationPair<Message>>(it->second);
        return pair.serialize(msg);
    }

    template<typename Message>
    smlt::optional<Message> deserialize(const NetworkStream& stream) {
        auto it = serializers_.find(typeid(Message).hash_code());
        if(it == serializers_.end()) {
            return smlt::optional<Message>();
        }

        auto pair = smlt::any_cast<SerializationPair<Message>>(it->second);
        return pair.deserialize(stream);
    }

private:
    std::map<std::size_t, smlt::any> serializers_;
};


enum ConnectionStatus {
    CONNECTION_STATUS_DISCONNECTED,
    CONNECTION_STATUS_INITIALIZING,
    CONNECTION_STATUS_CONNECTING,
    CONNECTION_STATUS_CONNECTED,
    CONNECTION_STATUS_READY
};

struct ConnectionProgress {
    smlt::thread::Atomic<ConnectionStatus> status;
    unicode message;

    ConnectionProgress():
        status(CONNECTION_STATUS_INITIALIZING) {}
};

class NetworkManager:
    public RefCounted<NetworkManager> {

public:
    void clean_up() override {
        stop();
    }

    ~NetworkManager() {
        /* Make definitely sure that we stopped */
        stop();
        S_INFO("Network manager shutdown complete");
    }

    /* Start up the network manager in the specified mode.
     *
     * If this is a server, or client/server, this will start listening
     * on the specified port for incoming connections. In client/server mode
     * the client's network connection will be simulated (i.e. not actually transmit
     * over the network).
     *
     * If this is a client, this will attempt to connect using the connect_token specified
     * in the NetworkConfig.
     *
     * The connection may take some time (e.g. if using a dial up modem on the Dreamcast)
     * and so this function returns a promise which will become ready when the connection
     * succeeds or fails
     *
     * If match_mode is MATCHMAKER_MODE_DIRECT then no connect token is necessary for the
     * client, but you must specify a ip and port to connect to. For both client
     * and server DIRECTMODE will generate a connect token specifically for that purpose.
    */
    smlt::Promise<bool> start(
        NetworkMode mode,
        MatchmakerMode match_mode,
        const NetworkConfig& config,
        ConnectionProgress* progress=nullptr
    );

    void stop();

    NetworkMode mode() const {
        return mode_;
    }

    bool has_server() const;
    Server* server() const;

    bool has_client() const;
    Client* client() const;

    /* Random big integer created specifically for this
     * network manager instance */
    uint32_t uid() const {
        return uid_;
    }

    float network_time() const;

private:
    uint64_t start_time_ = 0;
    smlt::thread::Atomic<bool> is_running_ = {false};

    std::shared_ptr<smlt::thread::Thread> thread_;

    void run();
    void update();

    NetworkMode mode_;
    std::shared_ptr<Server> server_;
    std::shared_ptr<Client> client_;

    std::shared_ptr<NetworkConfig> config_;
    std::shared_ptr<SerializationManager> serialization_manager_ = std::make_shared<SerializationManager>();

    smlt::sig::Connection update_connection_;
    uint32_t uid_ = 0;
public:
    S_DEFINE_PROPERTY(config, &NetworkManager::config_);
    S_DEFINE_PROPERTY(serialization, &NetworkManager::serialization_manager_);
};


bool establish_internet_connection(ConnectionProgress *progress=nullptr);
bool internet_available();

}
}
