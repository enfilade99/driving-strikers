#pragma once
#include <string>
#include <vector>

/* DC99 Online: which lobby server to use and how busy it is.
 * assets/dc99/server.txt lists one address per line; the first that answers is used. */
struct OnlineInfo {
    bool asked = false;         /* a check has finished */
    bool reachable = false;
    int players = 0;
    int rooms = 0;
};

std::vector<std::string> read_server_list(const std::string& file_contents);

/* Looks for a server and sets get_options()->domain to it. Yields, so call it from a coroutine */
bool find_server();

const OnlineInfo& online_info();

/* Dreamcast: starts the network hardware on its own thread while the logos are up (with a BBA,
 * getting an address can take seconds), then looks for the server */
void start_network();
bool network_started();
