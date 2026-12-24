#ifndef __WIN32__
#include <poll.h>
#endif
#include <cerrno>
#include <simulant/simulant.h>
#include <simulant/utils/string.h>
#include <simulant/utils/json.h>
#include <simulant/generic/raii.h>
#include <simulant/time_keeper.h>
#include <cstdlib>
#include <unistd.h>

#include "certificates.h"
#include "bearssl/bearssl.h"
#include "../utils.h"
#include "client.h"
#include "../ntp.h"

#ifndef __WIN32__
#include <sys/socket.h>
#include <netinet/in.h>
#ifndef __DREAMCAST__
#include <netinet/tcp.h>
#endif
#endif

namespace smlt {
namespace http {

struct URIParts {
    std::string protocol;
    std::string host;
    std::string port;
    std::string path;
    std::string query;
};

static Headers global_headers;

static smlt::thread::Mutex SSL_TIME_INFO_MUTEX;
/* On the first SSL call we need to initialize the timestamp
 * on the SSL engine. It's most portable to do this over NTP, we can't
 * rely on consoles having correct times */
static struct {
    bool initialized = false;
    uint64_t ntp_time;  // The time we fetched when we initialized
    uint64_t machine_time; // The machine time when we received the NTP time

    /** Fetch the time from an NTP server and store it, from then on
     *  we can approximate the current time without making further NTP
     *  requests */
    bool initialize() {
        if(initialized) {
            return true;
        }

        auto t = network::fetch_current_time();
        if(t) {
            smlt::TimeKeeper* tk = smlt::get_app()->time_keeper.get();

            ntp_time = t.value();
            machine_time = tk->now_in_us() / 1000 / 1000;
            initialized = true;
        }

        return initialized;
    }

    uint64_t approx_current_time() const {
        if(!initialized) {
            S_ERROR("Attempted to get the current time without initializing");
            return 0;
        }

        smlt::TimeKeeper* tk = smlt::get_app()->time_keeper.get();
        uint64_t now = tk->now_in_us() / 1000 / 1000;
        uint64_t diff = now - machine_time;
        return ntp_time + diff;
    }
} SSL_TIME_INFO;

void set_global_request_headers(const Headers& headers) {
    global_headers = headers;
}

static smlt::optional<URIParts> parse_url(const std::string& uri) {
    URIParts ret;

    auto slashes = uri.find("//");
    if(slashes == std::string::npos || slashes == 0) {
        return smlt::optional<URIParts>();
    }

    ret.protocol = uri.substr(0, slashes - 1);

    auto remainder = uri.substr(slashes + 2);
    auto next_slash = remainder.find_first_of('/');
    auto next_colon = remainder.find_first_of(':');
    if(next_colon < next_slash) {
        /* We have a port */
        auto end = (next_slash == std::string::npos) ? remainder.length() : next_slash;
        ret.port = remainder.substr(next_colon + 1, end - (next_colon + 1));
    } else {
        /* Default to port 80 for http, or 443 for https*/
        ret.port = (ret.protocol == "http") ? "80" : "443";
    }

    ret.host = remainder.substr(0, std::min(next_colon, next_slash));

    if(next_slash == std::string::npos || next_slash == remainder.length() - 1) {
        /* No path or query */
        ret.path = "/";
        return ret;
    }

    remainder = remainder.substr(next_slash);

    auto next_question = remainder.find_first_of('?');
    ret.path = remainder.substr(0, next_question);

    if(next_question == std::string::npos || next_question == remainder.length() - 1) {
        /* No question mark, then no querystring */
        return ret;
    }

    ret.query = remainder.substr(next_question + 1);
    return ret;
}

std::string urlencode(const Data& data) {
    if(data.empty()) {
        return "";
    }

    std::string ret = "";
    for(auto& p: data) {
        if(!ret.empty()) {
            ret += "&";
        }

        /* FIXME! Properly encode! */
        ret += _F("{0}={1}").format(p.first, p.second);
    }

    return ret;
}

static std::string generate_request(const std::string& method, const URIParts& parts, const DataOrBody& data, const Headers& headers) {
    std::string final_path = parts.path;
    if(!parts.query.empty()) {
        final_path += "?" + parts.query;
    }

    std::string host = parts.host;
    if(parts.port != "80") {
        host += ":" + parts.port;
    }

    auto h = headers;
    h.insert(global_headers.begin(), global_headers.end());
    h.emplace("Host", host);
    h.emplace("Accept", "*/*");
    h.emplace("User-Agent", "simulant/http");
    h.emplace("Accept-Language", get_app()->active_language());

    std::string first_line = _F("{0} {1} HTTP/1.0\r\n").format(method, final_path);
    std::string content_type = (h.count("Content-Type") ? h.at("Content-Type") : "application/x-www-form-urlencoded");

    auto encoded_data = data.body(content_type);
    std::string data_line = encoded_data.value_or("");

    if(!data_line.empty()) {
        h.emplace("Content-Type", content_type);
        h.emplace("Content-Length", _F("{0}").format(data_line.length()));
    }

    std::string req;
    req += first_line;

    for(auto& header: h) {
        req += _F("{0}: {1}\r\n").format(header.first, header.second);
    }

    if(!data_line.empty()) {
        return req + "\r\n" + data_line + "\r\n";
    } else {
        return req + "\r\n";
    }
}

static smlt::optional<Response> parse_response(const std::string& content) {
    if(content.empty()) {
        S_ERROR("Received no content from request");
        return smlt::optional<Response>();
    }

    auto double_newline = content.find("\n\n");
    auto double_feed = content.find("\r\n\r\n");

    auto length = (double_newline < double_feed) ? 2 : 4;
    auto body = content.substr(std::min(double_newline, double_feed) + length);

    auto headers = content.substr(0, std::min(double_newline, double_feed));

    auto line = headers.substr(0, headers.find("\n"));
    headers = headers.substr(headers.find("\n") + 1);

    /* First line should be the status etc */
    auto first_space = line.find(" ");
    auto first_part = line.substr(0, first_space);

    /* Some terrible HTTP servers return 'HTTP1.1' instead of HTTP/1.1
       so we handle both there :/ */
    first_part = replace_all(first_part, "/", "");

    if(first_part != "HTTP1.0" && first_part != "HTTP1.1") {
        return smlt::optional<Response>();
    }

    auto second_space = line.find(" ", first_space + 1);
    auto second_part = line.substr(first_space, second_space - first_space);

    auto status = std::atoi(second_part.c_str());

    auto ret = Response(body, (Status) status);

    line = headers.substr(0, headers.find("\n"));
    headers = headers.substr(headers.find("\n") + 1);

    while(!line.empty()) {

        auto key_end = line.find(":");
        if(key_end != std::string::npos) {
            auto key = line.substr(0, key_end);
            auto value = line.substr(key_end + 1);

            if(value.back() == '\r') {
                value = value.substr(0, value.length() - 1);
            }

            ret.headers.insert(std::make_pair(key, value));
        }

        auto newline = headers.find("\n");
        line = headers.substr(0, newline);
        if(newline == std::string::npos) {
            headers = "";
        } else {
            headers = headers.substr(newline + 1);
        }
    }

    return ret;
}

using socket_t = decltype(socket(0, 0, 0));

template<bool BreakOnZero>
static int sock_read(void *ctx, unsigned char *buf, size_t len) {
    socket_t s = *((socket_t*) ctx);

    for (;;) {

        auto rlen = recv(s, (char*) buf, len, 0);
        if (rlen <= 0) {
            if(BreakOnZero && rlen == 0) {
                return 0;
            }

            auto err = errno;
            bool temp_error = (err == EINTR || err == EAGAIN || err == EWOULDBLOCK);
#ifdef __WIN32__
            err = WSAGetLastError();
            temp_error = (err == WSAEWOULDBLOCK);
#endif
            if(rlen < 0) {
                if (temp_error) {
                    continue;
                }
                S_ERROR("Recv returned -1, errno was {0}, socket was {1}", err, s);
            }

            return -1;
        }

        S_DEBUG("Read {0} bytes", rlen);
        return (int) rlen;
    }
}

static int sock_write(void *ctx, const unsigned char *buf, size_t len) {
    socket_t s = *((socket_t*) ctx);

    S_DEBUG("About to send {0} bytes on socket {1}", len, s);

    for (;;) {
        auto wlen = send(s, (const char*) buf, len, 0);
        //ssize_t wlen = write(*(int *)ctx, buf, len);
        if (wlen <= 0) {
            auto err = errno;
            bool temp_error = (err == EINTR || err == EAGAIN || err == EWOULDBLOCK);
#ifdef __WIN32__
            err = WSAGetLastError();
            temp_error = (err == WSAEWOULDBLOCK);
#endif
            if (wlen < 0 && temp_error) {
                continue;
            }
            S_ERROR("Send returned {0}, send was {1} socket was {2}", wlen, err, s);
            return -1;
        }
        S_DEBUG("Sent {0} bytes", wlen);
        return (int) wlen;
    }
}

static std::pair<Response, HttpError> initialize_ssl(
    const char* host,
    socket_t* socket,
    br_ssl_client_context& sc,
    br_x509_minimal_context& xc,
    br_sslio_context& ioc,
    unsigned char* iobuf) {

    uint64_t approx_time = std::time(nullptr);

    /** Dreamcast needs to use NTP to get an accurate time */
#ifdef __DREAMCAST__
    {
        smlt::thread::Lock<smlt::thread::Mutex> lg(SSL_TIME_INFO_MUTEX);

        if(!SSL_TIME_INFO.initialize()) {
            S_ERROR("Unable to initialize the clock over NTP");
            return std::make_pair(Response(), HTTP_SEND_FAILED);
        }

        approx_time = SSL_TIME_INFO.approx_current_time();
    }
#endif

    br_ssl_client_init_full(&sc, &xc, TAs, TAs_NUM);
    br_ssl_engine_set_buffer(&sc.eng, iobuf, BR_SSL_BUFSIZE_BIDI, 1);
    br_ssl_client_reset(&sc, host, 0);

    if(!br_ssl_client_reset(&sc, host, 0)) {
        S_ERROR("Error resetting client. Err: {0}", sc.eng.err);
        return std::make_pair(Response(), HTTP_SEND_FAILED);
    }

    br_sslio_init(&ioc, &sc.eng, sock_read<false>, socket, sock_write, socket);
    auto seconds = approx_time % uint64_t(86400);
    auto days = (approx_time / uint64_t(86400)) + 719528;

    br_x509_minimal_set_time(&xc, days, seconds);
    br_sslio_flush(&ioc);

    if(br_ssl_engine_current_state(ioc.engine) == BR_SSL_CLOSED) {
        S_ERROR("SSL engine unexpectedly closed. Err: {0}", sc.eng.err);
        return std::make_pair(Response(), HTTP_SEND_FAILED);
    }

    return std::make_pair(Response(), HTTP_NO_ERROR);
}

std::pair<Response, HttpError> request(const std::string &method, const std::string& url, const QueryParams& params, const DataOrBody& data, const Headers& headers, const RequestSettings& settings) {
    auto parts = parse_url(url);
    if(!parts) {
        return std::make_pair(Response(), HTTP_INVALID_URL);
    }

    network::NetLoc location;
    location.port = std::atoi(parts->port.c_str());

    auto maybe_ip = network::IPAddress::from_string(parts->host.c_str());

    /* If this is an IP address and not a domain name, then use that directly */
    if(maybe_ip) {
        location.ip = maybe_ip.value();
    } else {
        /* otherwise, perform a DNS lookup */
        auto dns_result = network::dns_lookup(
            parts->host.c_str(),
            smlt::network::ADDRESS_TYPE_ANY,
            parts->port.c_str()  // Service should be "80" or "443"
        );

        smlt::cr_yield();

        if(dns_result.ipv4_addresses.empty()) {
            S_WARN("Unable to locate host: {0}", parts->host);
            S_WARN("Error code: {0}", dns_result.err);
            return std::make_pair(Response(), HTTP_INVALID_HOST);
        }

        location.ip = dns_result.ipv4_addresses[0];
    }

    S_DEBUG("IP: {0}.{1}.{2}.{3}, port: {4}", +location.ip.data.ipv4[0], +location.ip.data.ipv4[1], +location.ip.data.ipv4[2], +location.ip.data.ipv4[3], location.port);

    std::string req = generate_request(method, parts.value(), data, headers);

    auto addr = location.to_sockaddr();

    br_ssl_client_context sc;
    br_x509_minimal_context xc;
    br_sslio_context ioc;
    unsigned char iobuf[BR_SSL_BUFSIZE_BIDI] = {0};

    std::string protocol = parts->protocol;
    bool is_secure = protocol == "https";

    auto s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if(s == -1) {
        S_ERROR("Failed to create socket. errno: {0}", errno);
        return std::make_pair(Response(), HTTP_CONNECTION_FAILED);
    }

    S_DEBUG("Created socket {0}", s);

    /* RAII to close socket on exit */
    smlt::raii::Finally finally([&]() {
        if(is_secure) {
            br_sslio_close(&ioc);
        }

        S_DEBUG("Closing socket {0}", s);
#ifdef __WIN32__
        closesocket(s);
#else
        close(s);
#endif
    });

    /* DC99: this used to wait inside connect(), which froze the whole game for up to 30 seconds if
     * the server didn't answer. Now everything keeps moving and we give up after settings.connect_timeout */
    smlt::network::make_socket_not_blocking(s);
    auto conn = connect(s, (struct sockaddr*) &addr, location.sockaddr_size());
#ifdef __WIN32__
    const bool in_progress = conn != 0 && WSAGetLastError() == WSAEWOULDBLOCK;
#else
    const bool in_progress = conn != 0 && errno == EINPROGRESS;
#endif
    if(in_progress) {
        const auto give_up = smlt::TimeKeeper::now_in_us() + uint64_t(settings.connect_timeout * 1000000);
        while(true) {
            smlt::cr_yield();
            smlt::thread::yield();
#ifdef __WIN32__
            WSAPOLLFD pfd = {s, POLLOUT, 0};
            WSAPoll(&pfd, 1, 0);
#else
            struct pollfd pfd = {s, POLLOUT, 0};
            poll(&pfd, 1, 0);
#endif
            if(pfd.revents & (POLLHUP | POLLERR)) break;
            if(pfd.revents & POLLOUT) { conn = 0; break; }
            if(smlt::TimeKeeper::now_in_us() > give_up) break;
        }
    }
    if(conn != 0) {
        S_ERROR("Failed to connect to host: {0}. errno: {1}", parts->host, errno);
        return std::make_pair(Response(), HTTP_CONNECTION_FAILED);
    }

    smlt::cr_yield();

    if(is_secure) {
        S_DEBUG("Connection is secure, initializing SSL");
        auto ret = initialize_ssl(parts->host.c_str(), &s, sc, xc, ioc, iobuf);
        if(ret.second != HTTP_NO_ERROR) {
            return ret;
        }
    }

    if(is_secure) {
        /* Write request and flush data over SSL */
        if(br_sslio_write_all(&ioc, req.c_str(), req.size()) < 0) {
            S_ERROR("Something went wrong sending data, errno: {0}. Engine: {1}", errno, sc.eng.err);
            return std::make_pair(Response(), HTTP_SEND_FAILED);
        }

        if(br_sslio_flush(&ioc) < 0) {
            S_ERROR("Something went wrong sending data (flushing), errno: {0}", errno);
            return std::make_pair(Response(), HTTP_SEND_FAILED);
        }
    } else {
        if(sock_write(&s, (const unsigned char*) req.c_str(), req.size()) == -1) {
            return std::make_pair(Response(), HTTP_SEND_FAILED);
        }
    }

    char buffer[2048] = {0};

    auto now = smlt::TimeKeeper::now_in_us();
    auto deadline = now + (settings.timeout * 1000000);

    bool reading_header = true;
    std::string response;
    int bytes_received = 0;
    int byte_limit = -1;

    S_DEBUG("Entering recv loop");

    while(1) {
        smlt::cr_yield(); // If this is a coroutine
        smlt::thread::yield(); // If this is a background thread

        int bytes = 0;
        if(is_secure) {
            bytes = br_sslio_read(&ioc, buffer, sizeof(buffer));
            int err = br_ssl_engine_last_error(&sc.eng);

            /* Weirdly BR_ERR_IO is sometimes set when we return
             * -1 from recv... which seems normal? so we ignore that
             * until we understand what's actually happening FIXME!
             */
            if (err != 0 && err != BR_ERR_IO) {
                S_ERROR("SSL Error: {0}", err);
                return std::make_pair(Response(), HTTP_RECEIVE_FAILED);
            }

            if (bytes < 0) {
                break;
            }
        } else {
            bytes = sock_read<true>(&s, (unsigned char*) buffer, sizeof(buffer));
        }

        now = smlt::TimeKeeper::now_in_us();

        if(bytes > 0) {
            bytes_received += bytes;
            response += std::string(buffer, bytes);

            if(reading_header) {
                auto blank_line = response.rfind("\r\n\r\n");
                if(blank_line != std::string::npos) {
                    reading_header = false;
                    /* Find the content length */
                    auto cheader = std::string("Content-Length:");
                    auto cheader_pos = response.rfind(cheader);
                    if(cheader_pos == std::string::npos) {
                        if(method != "HEAD") {
                            /* Only an issue if it's not a HEAD request */
                            S_WARN("Found end of headers, but not Content-Length header. Assuming no body");
                        }
                        // break;
                    } else {
                        /* We found a content length header. Let's read what it is! */
                        auto cheader_end = cheader_pos + cheader.size();
                        auto length_str = response.substr(cheader_end, response.find("\r\n", cheader_end) - cheader_end);
                        length_str = smlt::strip(length_str);
                        byte_limit = blank_line + smlt::stoi(length_str) + strlen("\r\n\r\n");

                        if(bytes_received >= byte_limit) {
                            break;
                        }
                    }
                }
            }

            S_DEBUG("Received {0} bytes", bytes);
        } else if(bytes == 0 || (byte_limit > -1 && bytes_received >= byte_limit)) {
            /* We received all the data */
            response = response.substr(0, byte_limit);
            break;
        } else if(now > deadline){
            S_INFO("Request timeout reached");
            return std::make_pair(Response(), HTTP_RESPONSE_TIMEOUT);
        }
    }

    auto resp = parse_response(response);
    if(!resp) {
        return std::make_pair(Response(), HTTP_INVALID_RESPONSE);
    }

    return std::make_pair(resp.value(), HTTP_NO_ERROR);
}

std::pair<Response, HttpError> get(const std::string& url, const QueryParams& params, const DataOrBody& data, const Headers& headers, const RequestSettings& settings) {
    return request("GET", url, params, data, headers, settings);
}

std::pair<Response, HttpError> post(const std::string& url, const QueryParams& params, const DataOrBody &data, const Headers& headers, const RequestSettings& settings) {
    return request("POST", url, params, data, headers, settings);
}

smlt::optional<std::string> DataOrBody::body(const std::string &content_type) const {
    if(!body_.empty()) {
        return body_;
    } else {
        if(content_type == "application/x-www-form-urlencoded") {
            return urlencode(data_);
        } else if(content_type == "application/json") {
            std::string json_output;
            for(auto& p: data_) {
                json_output += _F("\"{0}\": \"{1}\",").format(p.first, p.second);
            }
            json_output.pop_back(); // Remove trailing comma
            return "{" + json_output + "}";
        } else {
            S_ERROR("Unsupported content type: {0}", content_type);
            return smlt::optional<std::string>();
        }
    }
}


}
}
