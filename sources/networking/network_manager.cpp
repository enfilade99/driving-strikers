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


#include <atomic>
#include <functional>
#include <memory>
#include <simulant/logging.h>
#include <simulant/application.h>

#if defined(__DREAMCAST__)
#include <ppp/ppp.h>
#include <kos/net.h>
#endif

#include "network_manager.h"
#include "netcode/netcode.h"
#include "netcode/sodium.h"
#include "server.h"
#include "client.h"

#include "http/client.h"
#include "../options.h"
#include "dc99_online.h"

namespace smlt {
namespace network {

static bool network_device_connected() {
#ifdef __DREAMCAST__
    return bool(net_default_dev);
#else
    return true;
#endif
}

bool internet_available() {
    /* DC99: ask our own server, that's the one that matters */
    return find_server();
}

#if defined(__DREAMCAST__)

static std::string sanitize_phone_number(const std::string& phone_number) {
    std::string result;
    for(auto& c: phone_number) {
        if(::isdigit(c)) {
            result += c;
        }
    }
    return result;
}

/* DC99: dialling and logging in block whoever calls them, the login without any time limit. On a thread
 * of their own the game keeps running, and a line that never answers can be given up on */
struct Aside {
    std::function<int ()> func;
    std::atomic<bool> done = {false};
    int result = -1;
};

static void* run_aside(void* arg) {
    std::unique_ptr<std::shared_ptr<Aside>> job((std::shared_ptr<Aside>*) arg);
    (*job)->result = (*job)->func();
    (*job)->done = true;
    return nullptr;
}

/* Returns what func returned, or -99 if it took too long (it is then left behind) */
static int aside(int seconds, std::function<int ()> func) {
    auto job = std::make_shared<Aside>();
    job->func = func;
    auto arg = new std::shared_ptr<Aside>(job);
    if(!thd_create(true, run_aside, arg)) {
        delete arg;
        return -98;
    }
    const auto give_up = smlt::TimeKeeper::now_in_us() + seconds * 1000000ull;
    while(!job->done) {
        if(smlt::TimeKeeper::now_in_us() > give_up) return -99;
        smlt::cr_yield();
        if(!smlt::cort::within_coroutine()) smlt::thread::sleep(5);
    }
    return job->result;
}

static bool connect_via_modem(ConnectionProgress* progress=nullptr) {
    flashrom_ispcfg_t cfg;

    std::string phone_number = "55555555";
    std::string username = "dream";
    std::string password = "cast";

    if(progress) {
        progress->message = _T("Reading connection settings");
        smlt::cr_yield_for(smlt::Seconds(0.1f));
    }

    /* First Dreampassport, then PlanetWeb */

    int ret = flashrom_get_ispcfg(&cfg);
    if(ret == 0) {
        if((!(cfg.valid_fields & FLASHROM_ISP_PHONE1)) || strlen(cfg.phone1) == 0) {
            S_WARN("Unable to load flashrom dialling settings. Using default number of: {0}", phone_number);
        } else {
            phone_number = cfg.phone1;
        }

        if((!(cfg.valid_fields & FLASHROM_ISP_PPP_USER)) || strlen(cfg.ppp_login) == 0) {
            S_WARN("Unable to load PPP user from flash settings. Using default of: 'dream'");
        } else {
            username = cfg.ppp_login;
        }

        if((!(cfg.valid_fields & FLASHROM_ISP_PPP_PASS)) || strlen(cfg.ppp_passwd) == 0) {
            S_WARN("Unable to load PPP password from flash settings. Using default of: 'cast'");
        } else {
            password = cfg.ppp_passwd;
        }
    } else {
        ret = flashrom_get_pw_ispcfg(&cfg);
        if(ret == 0) {
            if((!(cfg.valid_fields & FLASHROM_ISP_PHONE1)) || strlen(cfg.phone1) == 0) {
                S_WARN("Unable to load flashrom dialling settings. Using default number of: 555");
            } else {
                std::string phone1(cfg.phone1, 26);
                phone_number = phone1.c_str();
            }

            if((!(cfg.valid_fields & FLASHROM_ISP_PPP_USER)) || strlen(cfg.ppp_login) == 0) {
                S_WARN("Unable to load PPP user from flash settings. Using default of: 'dream'");
            } else {
                std::string ppp_login(cfg.ppp_login, 29);
                username = ppp_login.c_str();
            }

            if((!(cfg.valid_fields & FLASHROM_ISP_PPP_PASS)) || strlen(cfg.ppp_passwd) == 0) {
                S_WARN("Unable to load PPP password from flash settings. Using default of: 'cast'");
            } else {
                std::string ppp_passwd(cfg.ppp_passwd, 20);
                password = ppp_passwd.c_str();
            }
        } else {
            S_WARN("Falling back to default ISP settings");
        }
    }

    if(progress) {
        progress->message = _T("Initializing the PPP service");
        smlt::cr_yield_for(smlt::Seconds(0.1f));
    }

    if(phone_number.empty()) {
        phone_number = "111111111";
    }

    ppp_shutdown();   /* DC99: in case an earlier call was cut off */
    ppp_init();

    smlt::cr_yield();

    if(progress) {
        progress->message = _T("Dialling phone number: ") + phone_number;
        smlt::cr_yield_for(smlt::Seconds(0.1f));
    }

    phone_number = sanitize_phone_number(phone_number);
    auto speed = std::make_shared<int>(0);
    ret = aside(75, [=]() { return ppp_modem_init(phone_number.c_str(), 1, speed.get()); });
    if(ret != 0) {
        S_ERROR("Failed to initialize the modem");
        if(progress) {
            switch(ret) {
                case -2:
                    progress->message = _T("No dial tone found");
                break;
                case -3:
                    progress->message = _T("Error when dialling the number:") + _F("'{0}'").format(phone_number);
                break;
                case -4:
                    progress->message = _T("Modem failed to connect");
                break;
                default:
                    progress->message = _T("Unknown error while dialling");
            }
            smlt::cr_yield_for(smlt::Seconds(0.1f));
        }
        return false;
    }

    smlt::cr_yield();

    if(progress) {
        progress->message = _T("Logging in with user: ") + username;
        smlt::cr_yield_for(smlt::Seconds(0.1f));
    }

    if(ppp_set_login(username.c_str(), password.c_str()) < 0) {
        if(progress) {
            progress->message = _T("Failed to log in the user");
            smlt::cr_yield_for(smlt::Seconds(0.1f));
        }

        return false;
    }

    smlt::cr_yield();

    if(progress && *speed) {
        progress->message = _F("Connected at {0} bps, logging in").format(*speed);
    }

    if(aside(30, []() { return ppp_connect(); }) < 0) {
        S_ERROR("Failed to connect");
        modem_shutdown();   /* hang up, or the next try finds the line busy */
        if(progress) {
            progress->message = _T("The other side didn't answer the login");
            smlt::cr_yield_for(smlt::Seconds(0.1f));
        }
        return false;
    }

    /* DC99: with no BBA the network layer never started at power-on (current KallistiOS gives up
     * when it finds no adapter), so start it now that the modem has an address */
    if(aside(30, []() { return net_init(0); }) < 0) {
        S_ERROR("The network stack did not start on the modem link");
        return false;
    }

    return true;
}
#endif

bool establish_internet_connection(ConnectionProgress* progress) {
#if defined(__DREAMCAST__)
    /* FIXME:
     * - First check to see if a modem or BBA is connected
     * - If neither, return false-y
     * - If BBA.
     *   - Check for dcload. If dcload is active,and we don't have a gateway, then wipe out the
     *   IP of the default net interface.
     *   - Make a DHCP request
     * - If Modem
     *   - Load ISP data from the flash
     *   - Initiate PPP
     *   - Return true on success
     */

    S_INFO("Checking for networking device");

    if(net_default_dev && strcmp(net_default_dev->name, "ppp") != 0) {
        /* Assume it's a BBA and a connection is automatic (for now) */
        S_INFO("Assuming BBA");
        return true;
    } else if(modem_init() > 0) {
        /* We're in PPP land */
        S_INFO("Modem is connected, attempting PPP connection");
        if(progress) {
            progress->message = _T("Preparing to connect the modem");
            smlt::cr_yield_for(smlt::Seconds(0.1f));
        }
        return connect_via_modem(progress);
    }

    S_INFO("No suitable network device found?!");
    return false;
#else
    return true;
#endif

}

smlt::Promise<bool> NetworkManager::start(NetworkMode mode, MatchmakerMode match_mode, const NetworkConfig& config, ConnectionProgress *progress) {
    if(is_running_ || mode == NETWORK_MODE_INVALID) {
        return smlt::cr_async([]() -> bool { return false; });
    }

    /* Generate a random ID for this session */
    randombytes_buf(&uid_, sizeof(uid_));

    if(progress) progress->status = CONNECTION_STATUS_INITIALIZING;
    config_ = std::make_shared<NetworkConfig>(config);

    const uint8_t empty_key[32] = {0};
    if(std::memcmp(config_->private_key, empty_key, sizeof(empty_key)) == 0) {
        /* Generate a random key */
        randombytes_buf(config_->private_key, sizeof(config_->private_key));
    }

    if(netcode_init() != NETCODE_OK) {
        S_ERROR("Unable to initialize netcode");
        if(progress) progress->status = CONNECTION_STATUS_DISCONNECTED;
        return smlt::cr_async([]() -> bool { return false; });
    }

    auto level = smlt::get_app()->window->logging_level();
    if(level == LOG_LEVEL_ERROR) {
        netcode_log_level(NETCODE_LOG_LEVEL_ERROR);
    } else if(level == LOG_LEVEL_WARN) {
        netcode_log_level(NETCODE_LOG_LEVEL_ERROR); // There is no warn
    } else if(level == LOG_LEVEL_INFO) {
        netcode_log_level(NETCODE_LOG_LEVEL_INFO);
    } else if(level == LOG_LEVEL_DEBUG) {
        netcode_log_level(NETCODE_LOG_LEVEL_DEBUG);
    }

    netcode_set_printf_function(printf);

    auto connect_if_necessary = [=]() -> bool {
#ifdef DC99_SERVER
        return true;
#endif
        if(!network_device_connected()) {
            if(progress) progress->status = CONNECTION_STATUS_DISCONNECTED;
            return false;
        }

        smlt::cr_yield();

        if(internet_available()) {
            if(progress) progress->status = CONNECTION_STATUS_CONNECTED;
            return true;
        }

        smlt::cr_yield();
        auto ret = establish_internet_connection();

        smlt::cr_yield();
        if(ret && internet_available()) {
            if(progress) progress->status = CONNECTION_STATUS_CONNECTED;
            return true;
        } else {
            if(progress) progress->status = CONNECTION_STATUS_DISCONNECTED;
            return false;
        }
    };


    smlt::Promise<bool> ret;

    if(mode == NETWORK_MODE_SERVER || mode == NETWORK_MODE_CLIENT_SERVER) {
        ret = cr_async([=]() -> bool {
            return connect_if_necessary();
        }).then([=](bool ok) -> bool {
            if(ok) {
                auto maybe_addr = parse_address(_F("0.0.0.0:{0}").format(config.server.port));
                if(!maybe_addr) {
                    S_ERROR("Unable to parse server listening address");
                    if(progress) {
                        progress->status = CONNECTION_STATUS_DISCONNECTED;
                    }
                    return false;
                }

                server_ = Server::create(
                    this,
                    maybe_addr.value(),
                    config.server
                );
                if(server_->start()) {
                    if(progress) progress->status = CONNECTION_STATUS_READY;
                } else {
                    if(progress) progress->status = CONNECTION_STATUS_DISCONNECTED;
                }
            }

            return ok;
        });
    }

    if(mode == NETWORK_MODE_CLIENT || mode == NETWORK_MODE_CLIENT_SERVER) {
        if(match_mode == MATCHMAKER_MODE_DIRECT) {
            auto maybe_addr = parse_address(
                config_->client.direct_ip + ":" + smlt::to_string(config_->client.direct_port)
            );

            if(!maybe_addr) {
                S_ERROR("Unable to parse address: {0}", config_->client.direct_ip);
                if(progress) progress->status = CONNECTION_STATUS_DISCONNECTED;
                return smlt::cr_async([]() -> bool { return false; });
            }

            client_ = Client::create(this, maybe_addr.value());
        } else {
            /* Online version with connect token */
            client_ = Client::create(this, config_->client.connect_token);
        }

        /* We create a string from the buffer of maximum length - then truncate
         * it if it contains a \0 character. We can't assume a trailing null will
         * be there but if it is we use it */
        std::string tmp((const char*) config.client.extra_data, 255);
        std::string extra_data = tmp.substr(0, tmp.find_first_of('\0'));

        if(mode == NETWORK_MODE_CLIENT) {
            ret = cr_async([=]() -> bool {
                return connect_if_necessary();
            }).then([=](bool ok) -> bool {
                if(ok) {
                    if(client_->start(extra_data)) {
                        if(progress) progress->status = CONNECTION_STATUS_READY;
                    } else {
                        if(progress) progress->status = CONNECTION_STATUS_DISCONNECTED;
                    }
                }

                return ok;
            });

        } else {
            ret = ret.then([=](bool success) -> bool {
                if(!success) {
                    return false;
                }

                return client_->start(extra_data);
            });
        }
    }

    mode_ = mode;

    /* Start the update thread */
    thread_ = std::make_shared<smlt::thread::Thread>(&NetworkManager::run, this);

    return ret;
}

void NetworkManager::run() {
#ifdef DC99_SERVER
    const uint32_t UPDATE_RATE = 4;
#else
    const uint32_t UPDATE_RATE = 8;   /* DC99: was 16; packets sat waiting for up to a frame */
#endif
    is_running_ = true;

    start_time_ = smlt::get_app()->time_keeper->now_in_us();
    while(is_running_) {
        update();
        smlt::thread::sleep(UPDATE_RATE);
    }
}

void NetworkManager::update() {
    auto ntime = network_time();

    if(server_) {
        server_->update(ntime);
    }

    if(client_) {
        client_->update(ntime);
    }
}

void NetworkManager::stop() {
    if(!is_running_) {
        return;
    }

    is_running_ = false;
    thread_->join();

    mode_ = NETWORK_MODE_INVALID;
    client_.reset();
    server_.reset();

    netcode_term();
}

bool NetworkManager::has_server() const {
    return bool(server_);
}

Server *NetworkManager::server() const {
    return server_.get();
}

bool NetworkManager::has_client() const {
    return bool(client_);
}

Client *NetworkManager::client() const {
    return client_.get();
}

float NetworkManager::network_time() const {
    auto app = smlt::get_app();

    if(!start_time_ || !app) {
        return 0;
    }

    float diff = app->time_keeper->now_in_us() - start_time_;
    return diff * 0.000001f;
}

}
}
