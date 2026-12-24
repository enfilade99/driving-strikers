#include <simulant/simulant.h>
#include <simulant/utils/json.h>
#include <sstream>

#include "../options.h"
#include "../scenes/base/netconnect.h"
#include "dc99_online.h"
#include "http/client.h"

#ifdef __DREAMCAST__
#include <kos/thread.h>
#include <kos/net.h>
#include <atomic>
#endif

static OnlineInfo INFO;

#ifdef __DREAMCAST__
static std::atomic<bool> NETWORK_UP = {false};

static void* bring_up(void*) {
    net_init(0);
    NETWORK_UP = true;
    return nullptr;
}

bool network_started() {
    return NETWORK_UP;
}

void start_network() {
    static bool started = false;
    if(started) return;
    started = true;
    thd_create(true, bring_up, nullptr);

    smlt::cr_async([]() {
        while(!network_started()) smlt::cr_yield();
        if(net_default_dev && net_default_dev->ip_addr[0]) find_server();   /* never dials the modem */
    });
}
#else
bool network_started() { return true; }
void start_network() {}
#endif


const OnlineInfo& online_info() {
    return INFO;
}

std::vector<std::string> read_server_list(const std::string& file_contents) {
    std::vector<std::string> ret;
    std::istringstream lines(file_contents);
    std::string word;
    while(lines >> word) {
        if(word[0] == '#') {
            std::string rest;
            std::getline(lines, rest);
        } else {
            ret.push_back(word);
        }
    }
    return ret;
}

bool find_server() {
    auto opts = get_options();

    /* The one that worked last time goes first */
    std::vector<std::string> hosts = {opts->domain};
    for(auto& h: opts->servers) {
        if(h != opts->domain) hosts.push_back(h);
    }

    smlt::http::RequestSettings settings;
    settings.timeout = 10;
    settings.connect_timeout = network_device_needs_connection_to_work() ? 10 : 4;

    for(auto& host: hosts) {
        auto resp = smlt::http::get("http://" + host + "/ds/ping", smlt::http::QueryParams(), smlt::http::Data(), smlt::http::Headers(), settings);
        if(resp.second == smlt::http::HTTP_NO_ERROR && resp.first.status_code == 200) {
            auto json = smlt::json_parse(resp.first.content);
            INFO.asked = INFO.reachable = true;
            INFO.players = json->has_key("players") ? json["players"]->to_int().value_or(0) : 0;
            INFO.rooms = json->has_key("rooms") ? json["rooms"]->to_int().value_or(0) : 0;
            opts->domain = host;
            return true;
        }
        S_WARN("No answer from {0}", host);
    }

    INFO = OnlineInfo();
    INFO.asked = true;
    return false;
}
