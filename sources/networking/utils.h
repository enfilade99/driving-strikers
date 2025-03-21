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

#ifndef __WIN32__
#include <sys/socket.h>
#include <arpa/inet.h>
#else
#include <winsock2.h>
#include <ws2tcpip.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#endif

#include <cstdint>
#include <string>
#include <simulant/generic/optional.h>
#include <simulant/utils/limited_vector.h>

#ifndef __PSP__
#define _S_SUPPORTS_IPv6
#endif

#ifndef _S_SUPPORTS_IPv6

/* If the system has no support for ipv6, we still allow
 * some of the functionality (e.g. parsing addresses) by
 * implementing these functions, but attempting to use
 * ipv6 will result in failure */

struct in6_addr {
    unsigned char s6_addr[16];
};

struct sockaddr_in6 {
    sa_family_t sin6_family;   /* AF_INET6 */
    in_port_t sin6_port;       /* port number */
    uint32_t sin6_flowinfo;    /* IPv6 flow information */
    struct in6_addr sin6_addr; /* IPv6 address */
    uint32_t sin6_scope_id;    /* Scope ID */
};

struct sockaddr_storage {
    sa_family_t ss_family;
    sockaddr_in6 v6;
};

#endif

typedef sockaddr_storage socket_storage;

namespace smlt {
namespace network {

enum AddressType : uint8_t {
    ADDRESS_TYPE_IPV4 = 0x1,
    ADDRESS_TYPE_IPV6 = 0x2,
    ADDRESS_TYPE_ANY = 0x1 | 0x2
};

struct IPAddress {
    AddressType type;
    union { uint8_t ipv4[4]; uint16_t ipv6[8]; } data = {{0}};

    std::string to_string() const;

    static smlt::optional<IPAddress> from_string(const std::string& ip);
};

struct NetLoc {
    IPAddress ip;
    uint16_t port;
    std::string to_string() const;

    /** Converts the NetLoc into a bsd socket sockaddr_storage
     *  containing either the ipv4 or ipv6 address */
    socket_storage to_sockaddr() const;

    /* Returns the size of the addr returned in to_sockaddr */
    std::size_t sockaddr_size() const;
};

struct DNSResult {
    LimitedVector<IPAddress, 2> ipv4_addresses;
    LimitedVector<IPAddress, 2> ipv6_addresses;
    int err = 0;
};

DNSResult dns_lookup(
    const char* host_name,
    uint32_t address_type_mask = smlt::network::ADDRESS_TYPE_ANY,
    const char* service=NULL
);

smlt::optional<NetLoc> parse_address(const std::string& address);

inline uint16_t from_network(const uint16_t& value) {
    // Input should always be big-endian

    uint8_t* raw = (uint8_t*) &value;
    uint8_t bytes [] = {raw[0], raw[1]};

#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    std::swap(bytes[0], bytes[1]);
#endif

    return *((uint16_t*) bytes);
}

inline uint16_t to_network(const uint16_t& value) {
    // Input may be little endian, and if it is we swap
    uint8_t* raw = (uint8_t*) &value;
    uint8_t bytes [] = {raw[0], raw[1]};

#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    std::swap(bytes[0], bytes[1]);
#endif

    return *((uint16_t*) bytes);
}

void init_sockets();

void make_socket_not_blocking(int socket);

smlt::optional<IPAddress> get_local_ip_address();

}
}
