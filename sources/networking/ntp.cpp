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

#include <simulant/simulant.h>
#include <simulant/generic/raii.h>
#include <cstdint>
#include <cstring>

#include <unistd.h>

#ifdef __WIN32__
#include <winsock2.h>
#include <ws2def.h>
#include <ws2tcpip.h>
#else
#include <sys/socket.h>
#include <sys/select.h>
#include <arpa/inet.h>
#endif

#include "utils.h"

#include "ntp.h"

namespace smlt {
namespace network {

const char* NTP_SERVERS [] = {
    "0.pool.ntp.org",
    "1.pool.ntp.org",
    "3.pool.ntp.org",
    "4.pool.ntp.org",
    "time1.google.com",
};

const int NTP_PORT = 123;
const int TIMEOUT_IN_MS = 3000;

#pragma pack(push, 1)
struct ntp_packet {
    uint8_t mode: 3;
    uint8_t version: 3;
    uint8_t leap: 2;

    uint8_t stratum;         // Eight bits. Stratum level of the local clock.
    uint8_t poll;            // Eight bits. Maximum interval between successive messages.
    uint8_t precision;       // Eight bits. Precision of the local clock.

    uint32_t rootDelay;      // 32 bits. Total round trip delay time.
    uint32_t rootDispersion; // 32 bits. Max error aloud from primary clock source.
    uint32_t refId;          // 32 bits. Reference clock identifier.

    uint32_t refTm_s;        // 32 bits. Reference time-stamp seconds.
    uint32_t refTm_f;        // 32 bits. Reference time-stamp fraction of a second.

    uint32_t origTm_s;       // 32 bits. Originate time-stamp seconds.
    uint32_t origTm_f;       // 32 bits. Originate time-stamp fraction of a second.

    uint32_t rxTm_s;         // 32 bits. Received time-stamp seconds.
    uint32_t rxTm_f;         // 32 bits. Received time-stamp fraction of a second.

    uint32_t txTm_s;         // 32 bits and the most important field the client cares about. Transmit time-stamp seconds.
    uint32_t txTm_f;         // 32 bits. Transmit time-stamp fraction of a second.
};
#pragma pack(pop)

// Extract the 32 bits that represent the time-stamp seconds (since NTP epoch) from when the packet left the server.
// Subtract 70 years worth of seconds from the seconds since 1900.
// This leaves the seconds since the UNIX epoch of 1970.
// (1900)------------------(1970)**************************************(Time Packet Left the Server)
const uint32_t NTP_TIMESTAMP_DELTA = 2208988800;

smlt::optional<uint64_t> fetch_current_time() {
    init_sockets();

    ntp_packet packet;
    std::memset(&packet, 0, sizeof(packet));
    packet.mode = 3;
    packet.leap = 0;
    packet.version = 4;
    packet.poll = 10;
    packet.precision = 32;

    for(auto& host_name: NTP_SERVERS) {
        auto results = dns_lookup(host_name, 0);

        if(results.err != 0 || (results.ipv4_addresses.empty() && results.ipv6_addresses.empty())) {
            S_WARN("Couldn't locate host: {0}", host_name);
            continue;
        }

        NetLoc location;
        location.ip = results.ipv4_addresses.empty() ? results.ipv6_addresses[0] : results.ipv4_addresses[0];
        location.port = 123;

        auto addr = location.to_sockaddr();

        auto sockfd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if(sockfd < 0) {
            S_ERROR("Failed to open socket for NTP");
            return smlt::optional<uint64_t>();
        }

        smlt::raii::Finally finally([&]() {
            close(sockfd);
        });

        if (connect(sockfd, (struct sockaddr*) &addr, location.sockaddr_size()) < 0) {
            S_WARN("Unable to connect to NTP server: {0}", host_name);
            continue;
        }

        smlt::network::make_socket_not_blocking(sockfd);

        int err = send(sockfd, (char*) &packet, sizeof(packet), 0);
        if(err < 0) {
            S_WARN("Error sending NTP packet ({0}/{1}). Trying next server...", err, errno);
            continue;
        } else {
            S_DEBUG("Sent {0} bytes to ntp server {1}", err, host_name);
        }

        auto now = smlt::get_app()->time_keeper->now_in_us();
        auto deadline = now + (TIMEOUT_IN_MS * 1000);

        int bytes_read = 0;
        ntp_packet received;

        while(true) {
            auto bytes = recv(
                sockfd,
                ((char*) &received) + bytes_read,
                48 - bytes_read, 0
            );

            if(bytes < 0) {
                if(errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
                    if(smlt::get_app()->time_keeper->now_in_us() >= deadline) {
                        break;
                    } else {
                        continue;
                    }
                }

                S_WARN("Error contacting NTP server: {0}", errno);
#ifdef __WIN32__
                S_WARN("{0}", WSAGetLastError());
#endif
                break;
            } else {
                bytes_read += bytes;
            }

            if(bytes_read >= 48) {
                break;
            }

        }

        if(bytes_read != 48) {
            S_WARN("Error reading NTP packet. Only got {0} bytes. Trying next server...", bytes_read);
            continue;
        }

        received.txTm_s = ntohl(received.txTm_s); // Time-stamp seconds.
        received.txTm_f = ntohl(received.txTm_f); // Time-stamp fraction of a second.

        S_DEBUG("Received {0}/{1} from NTP server", received.txTm_s, received.txTm_f);

        uint64_t txTm = (received.txTm_s - NTP_TIMESTAMP_DELTA);
        return txTm;
    }

    S_ERROR("Unable to locate time server");
    return smlt::optional<uint64_t>();
}

}
}
