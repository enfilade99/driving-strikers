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

#include <cstdint>
#include <vector>
#include <string>

namespace smlt {
namespace network {

typedef uint16_t NetworkPort;
typedef int16_t ClientID;
typedef std::vector<uint8_t> NetworkStream;
typedef uint16_t MessageTypeID;

struct ServerConfig {
    int16_t max_clients = 4;

    // Port to listen on
    int16_t port = 0;
};

struct ClientConfig {
    std::string connect_token;
    uint8_t extra_data[256] = {'\0'};

    std::string direct_ip;
    int direct_port;
};

struct NetworkConfig {
    uint32_t protocol_id = 0;
    uint8_t private_key[32] = {0};

    ServerConfig server;
    ClientConfig client;    
};

}
}
