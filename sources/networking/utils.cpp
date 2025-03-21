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
#include <simulant/simulant.h>
#include <simulant/generic/raii.h>

#if defined(_WIN32)
#else
#include <sys/types.h>
#include <netdb.h>
#include <fcntl.h>
#endif
#include <unistd.h>

#include "utils.h"
#include "netcode/netcode.h"
#include "simulant/utils/formatter.h"

namespace smlt {
namespace network {

#if defined(__WIN32__)
#include <winsock2.h>
#include <ws2ipdef.h>
#include <ws2tcpip.h>

struct WinSock {
    WinSock() {
        WSADATA wsaData;
        auto ret = WSAStartup(MAKEWORD(2,2), &wsaData);
        if(ret != 0) {
            S_ERROR("There was a problem initializing Winsock");
        }
    }

    ~WinSock() {
        if(WSACleanup() == SOCKET_ERROR) {
            S_ERROR("Error shutting down winsock: {0}", WSAGetLastError());
        }
    }
};

static std::shared_ptr<WinSock> winsock;

static void init_winsock() {
    if(winsock) {
        return;
    }

    winsock = std::make_shared<WinSock>();
    S_INFO("Winsock initialized");
}

void init_sockets() {
    init_winsock();
}

#else
#include <netdb.h>
#include <sys/socket.h>
#include <arpa/inet.h>
void init_sockets() {}
#endif

optional<NetLoc> parse_address(const std::string &address) {
    struct netcode_address_t addr;
    int ret = netcode_parse_address(address.c_str(), &addr);

    if(ret == NETCODE_OK) {
        NetLoc final_addr;
        std::memcpy(&final_addr.ip.data, &addr.data, sizeof(final_addr.ip.data));
        final_addr.port = addr.port;
        final_addr.ip.type = (AddressType) addr.type;
        return final_addr;
    }

    return optional<NetLoc>();
}

DNSResult dns_lookup(const char* host_name, uint32_t address_type_mask, const char* service) {
    init_sockets();

#ifdef __PSP__
    // https://github.com/pspdev/pspsdk/blob/d019dbc7ecc198102229d0cdfe02976b6bef4e4d/src/samples/net/resolver/main.c
    S_ERROR("Implement domain lookups on PSP");
    return DNSResult();
#else
    struct addrinfo hint;
    std::memset(&hint, 0, sizeof(hint));
    hint.ai_family = AF_UNSPEC;
    hint.ai_socktype = SOCK_STREAM;
    hint.ai_protocol = IPPROTO_TCP;
    hint.ai_flags = 0;

    if(address_type_mask == ADDRESS_TYPE_IPV4) {
        hint.ai_family = AF_INET;
    } else if(address_type_mask == ADDRESS_TYPE_IPV6) {
        hint.ai_family = AF_INET6;
    }

    DNSResult results;
    struct addrinfo* res = NULL;
    results.err = getaddrinfo(host_name, service, &hint, &res);

    smlt::raii::Finally finally([&]() {
        freeaddrinfo(res);
    });

    if(results.err != 0) {
        S_ERROR("DNS lookup error: {0} vs {1} for host {2}", results.err, errno, host_name);
        return results;
    }

    for(struct addrinfo* i = res; i; i = i->ai_next) {
        IPAddress entry;
        if (i->ai_addr->sa_family == AF_INET) {
            entry.type = ADDRESS_TYPE_IPV4;
            struct sockaddr_in* addr = (struct sockaddr_in*) i->ai_addr;
            std::memcpy(&entry.data, &addr->sin_addr, sizeof(entry.data.ipv4));

            if(!results.ipv4_addresses.push_back(entry)) {
                S_DEBUG("Ignored additional IPv4 address in DNS lookup: {0}", entry.to_string());
            }
        } else if (i->ai_addr->sa_family == AF_INET6) {
            entry.type = ADDRESS_TYPE_IPV6;
            struct sockaddr_in6* addr = (struct sockaddr_in6*) i->ai_addr;
            std::memcpy(&entry.data, &addr->sin6_addr, sizeof(entry.data.ipv6));

            if(!results.ipv6_addresses.push_back(entry)) {
                S_DEBUG("Ignored additional IPv6 address in DNS lookup: {0}", entry.to_string());
            }
        }
    }

    S_DEBUG("DNS lookup for {0} complete. {1} addresses found.", host_name, res->ai_addrlen);

    return results;
#endif
}

std::string IPAddress::to_string() const {
    if(type == ADDRESS_TYPE_IPV4) {
        return _F("{0}.{1}.{2}.{3}").format(
            (int) data.ipv4[0],
            (int) data.ipv4[1],
            (int) data.ipv4[2],
            (int) data.ipv4[3]
        );
    } else {
        return _F("[{0}:{1}:{2}:{3}:{4}:{5}:{6}:{7}]").format(
            (int) data.ipv6[0],
            (int) data.ipv6[1],
            (int) data.ipv6[2],
            (int) data.ipv6[3],
            (int) data.ipv6[4],
            (int) data.ipv6[5],
            (int) data.ipv6[6],
            (int) data.ipv6[7]
        );
    }
}

smlt::optional<IPAddress> IPAddress::from_string(const std::string& ip) {
    unsigned char buf[sizeof(in6_addr)];
    bool is_ipv4 = std::count(ip.begin(), ip.end(), '.') == 3;
    int type = (is_ipv4) ? AF_INET : AF_INET6;
    int err = inet_pton(type, ip.c_str(), buf);

    if(err <= 0) {
        return smlt::optional<IPAddress>();
    }

    IPAddress ret;
    ret.type = (is_ipv4) ? ADDRESS_TYPE_IPV4 : ADDRESS_TYPE_IPV6;
    if(is_ipv4) {
        const in_addr* addr = (const in_addr*) buf;
        memcpy(&ret.data.ipv4, &addr->s_addr, 4);
    } else {
        const in6_addr* addr = (const in6_addr*) buf;
        memcpy(&ret.data.ipv6, &addr->s6_addr, 16);
    }

    return ret;
}

std::string NetLoc::to_string() const {
    return _F("{0}:{1}").format(ip.to_string(), port);
}

socket_storage NetLoc::to_sockaddr() const {
    socket_storage ret;
    std::memset(&ret, 0, sizeof(socket_storage));

    if(ip.type == ADDRESS_TYPE_IPV4) {
        struct sockaddr_in result;
        result.sin_family = AF_INET;
        result.sin_port = htons(port);

        std::memcpy(&result.sin_addr.s_addr, &ip.data, sizeof(result.sin_addr.s_addr));
        std::memcpy(&ret, &result, sizeof(struct sockaddr_in));
    } else {
        struct sockaddr_in6 result;
        result.sin6_family = AF_INET6;
        result.sin6_port = htons(port);

        std::memcpy(&result.sin6_addr, &ip.data, sizeof(in6_addr));
        std::memcpy(&ret, &result, sizeof(struct sockaddr_in6));
    }

    return ret;
}

std::size_t NetLoc::sockaddr_size() const {
    return (ip.type == ADDRESS_TYPE_IPV4) ? sizeof(struct sockaddr_in) : sizeof(struct sockaddr_in6);
}

void make_socket_not_blocking(int socket) {
#if defined(__WIN32__)
    unsigned long on = 1;
    ioctlsocket(socket, FIONBIO, &on);
#else
    int non_blocking = 1;
    fcntl(socket, F_SETFL, O_NONBLOCK, non_blocking);
#endif
}

smlt::optional<IPAddress> get_local_ip_address() {
    /*
     * Connect to an external DNS server and ask the connected socket
     * what our local address is */

    auto fail = smlt::optional<IPAddress>();

    /* This can be any external IP address, here we're using
         * Google's DNS server but we should really have several fallbacks
         * and/or allow passing a different external target */
    const char* external_target = "8.8.8.8";
    const int dns_port = 53;

    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if(sock < 0) {
        S_ERROR("Unable to create outbound socket");
        return fail;
    }

    smlt::raii::Finally finally([&]() {
        close(sock);
    });

    struct sockaddr_in serv;
    memset(&serv, 0, sizeof(serv));
    serv.sin_family = AF_INET;
    serv.sin_addr.s_addr = inet_addr(external_target);
    serv.sin_port = htons(dns_port);

    int err = connect(sock, (const struct sockaddr*)&serv, sizeof(serv));
    if (err < 0) {
        S_ERROR("Unable to connect to external target");
        return fail;
    }

    struct sockaddr_in name;
    socklen_t namelen = sizeof(name);
    err = getsockname(sock, (struct sockaddr*)&name, &namelen);
    if(err < 0) {
        S_ERROR("Unable to get socket name");
        return fail;
    }

    char buffer[80];
    const char* p = inet_ntop(AF_INET, &name.sin_addr, buffer, 80);

    if(p) {
        return IPAddress::from_string(std::string(buffer));
    }

    return fail;
}

}
}

