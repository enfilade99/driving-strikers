// DC99 match server: one process is one room.
//
// The normal game runs with no screen and no player of its own; everybody in the room is a client.
// The player in the first slot is the leader and picks the stadium, teams and when to start.
// The lobby program starts this, reads what it prints and asks it for connect tokens:
//   stdin   TOKEN <request> <address:port> <name in hex>
//   stdout  DC99 TOKEN <request> <token in hex>      DC99 ROOM <state> <players> <leader's name>
//           DC99 MATCH start      DC99 RESULT 2-1 <players>      DC99 READY <port>
#include "dc99_server.h"
#include <cstdio>
#include <mutex>

#ifndef __DREAMCAST__
/* Things the Dreamcast engine patches provide that don't exist here */
float dc99_ms[6] = {0};
float dc99_worst[7] = {0};
unsigned dc99_fast_tris = 0, dc99_bake_ms = 0;
int dc99_no_fast = 0;
#endif

void dc99_server_log(const std::string& line) {
#ifdef DC99_SERVER
    static std::mutex m;
    std::lock_guard<std::mutex> l(m);
    printf("DC99 %s\n", line.c_str());
    fflush(stdout);
#else
    (void) line;
#endif
}

#ifdef DC99_SERVER

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <thread>
#include <simulant/simulant.h>

#include "networking/netcode/netcode.h"
#include "networking/netcode/sodium.h"
#include "networking/network_manager.h"
#include "networking/client.h"
#include "networking/server.h"
#include "networking/utils.h"
#include "options.h"
#include "scenes/base/game_config_holder.h"
#include "scenes/clubs.h"
#include "scenes/config.h"
#include "scenes/game_lobby.h"
#include "scenes/messages.h"
#include "scenes/stadiums.h"

static uint8_t PRIVATE_KEY[NETCODE_KEY_BYTES];
static int PORT = 30100;

/* When the newest pass was handed out: somebody is on their way, so don't close the room on them */
static std::atomic<int64_t> LAST_PASS = {0};
static int64_t seconds_now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static std::string printable(std::string s) {
    for(auto& c: s) if((unsigned char) c < 32) c = ' ';
    return s;
}

static void token_thread() {
    std::string word, request, address, name_hex;
    while(std::cin >> word >> request >> address >> name_hex) {
        if(word != "TOKEN") continue;

        uint8_t user_data[NETCODE_USER_DATA_BYTES] = {0};
        for(size_t i = 0; i + 1 < name_hex.size() && i / 2 < 31; i += 2) {
            user_data[i / 2] = (uint8_t) strtol(name_hex.substr(i, 2).c_str(), nullptr, 16);
        }

        uint64_t client_id = 0;
        netcode_random_bytes((uint8_t*) &client_id, 8);
        uint8_t token[NETCODE_CONNECT_TOKEN_BYTES] = {0};
        const char* addr = address.c_str();
        std::string out = "TOKEN " + request + " ";
        if(netcode_generate_connect_token(1, &addr, &addr, 60, 15, client_id, ONLINE_PROTOCOL_ID,
                                          PRIVATE_KEY, user_data, token) == NETCODE_OK) {
            size_t n = sizeof(token);
            while(n > 1024 && token[n - 1] == 0) --n;
            static const char* H = "0123456789abcdef";
            for(size_t i = 0; i < n; ++i) { out += H[token[i] >> 4]; out += H[token[i] & 15]; }
        } else {
            out += "FAILED";
        }
        LAST_PASS = seconds_now();
        dc99_server_log(out);
    }
    /* The lobby program has gone: don't linger */
    std::_Exit(0);
}

class ServerLobbyScene : public smlt::Scene<ServerLobbyScene>, public GameConfigHolder {
public:
    ServerLobbyScene(smlt::Window* window): smlt::Scene<ServerLobbyScene>(window) {}

    void load() override {
        clubs_ = load_clubs();
        stadiums_ = load_stadiums(true, true);

        if(!has_config()) {
            set_config(GameConfig());
            config->type = GAME_TYPE_ONLINE_SERVER;
            config->dedicated = true;
            config->first_club = clubs_[1];
            config->second_club = clubs_[0];
            config->chosen_stadium = stadiums_[0];
            config->length_in_seconds = 3 * 60;
            config->network_manager = smlt::network::NetworkManager::create();
            register_net_messages(*config->network_manager);

            smlt::network::NetworkConfig net;
            net.server.max_clients = 4;
            net.server.port = PORT;
            net.protocol_id = ONLINE_PROTOCOL_ID;
            std::memcpy(net.private_key, PRIVATE_KEY, sizeof(PRIVATE_KEY));
            started_ = config->network_manager->start(
                smlt::network::NETWORK_MODE_SERVER, smlt::network::MATCHMAKER_MODE_ONLINE, net, &progress_);
        }
    }

    void activate() override {
        empty_for_ = 0.0f;
        last_status_.clear();
    }

    void update(float dt) override {
        if(!is_active()) return;

        auto server = config->network_manager->server();
        if(!server || (progress_.status != smlt::network::CONNECTION_STATUS_READY && !ready_)) {
            if(progress_.status == smlt::network::CONNECTION_STATUS_DISCONNECTED) {
                dc99_server_log("FAILED to open the port");
                std::_Exit(1);
            }
            return;
        }
        if(!ready_) {
            ready_ = true;
            std::thread(token_thread).detach();
            dc99_server_log("READY " + std::to_string(PORT));
        }

        sync_players(*server);
        read_messages(*server);

        /* Nobody here: give a new room a minute, and an abandoned one a few seconds */
        empty_for_ = players_.empty() ? empty_for_ + dt : 0.0f;
        if(!players_.empty()) had_players_ = true;
        if(empty_for_ > (had_players_ ? 10.0f : 60.0f) && seconds_now() - LAST_PASS > 30) {
            dc99_server_log("CLOSED empty");
            std::_Exit(0);   /* a normal exit would wait for the thread that is reading stdin */
        }

        since_sync_ += dt;
        if(changed_ || since_sync_ > 1.0f) broadcast(*server, false);
    }

private:
    struct Player {
        std::string name;
        netmsg::Platform platform = netmsg::PLATFORM_UNKNOWN;
        Team team = TEAM_INVALID;
    };

    static std::map<int, Player> players_;   /* by slot; survives matches */
    static bool ready_, had_players_;

    std::vector<Club> clubs_;
    std::vector<Stadium> stadiums_;
    smlt::Promise<bool> started_;
    static smlt::network::ConnectionProgress progress_;

    float empty_for_ = 0.0f, since_sync_ = 0.0f;
    bool changed_ = true;
    std::string last_status_;

    void sync_players(smlt::network::Server& server) {
        auto ids = server.client_ids();
        for(auto it = players_.begin(); it != players_.end();) {
            if(std::find(ids.begin(), ids.end(), it->first) == ids.end()) {
                it = players_.erase(it);
                changed_ = true;
            } else ++it;
        }
        for(auto id: ids) {
            auto name = printable(server.client_extra_data(id).value_or("Player"));
            if(!players_.count(id) || players_[id].name != name) {
                players_[id] = Player();
                players_[id].name = name;
                changed_ = true;
                for(auto& msg: config->chat_messages_) server.send(netmsg::ChatMessage::MessageID, msg, id);
            }
        }
        if(players_.size() > 2) config->car_count = 4;
        limit_teams();
    }

    void limit_teams() {
        int count[2] = {0, 0};
        for(auto& p: players_) {
            auto& t = p.second.team;
            if(t != TEAM_INVALID && ++count[t] > config->car_count / 2) { t = TEAM_INVALID; changed_ = true; }
        }
    }

    void read_messages(smlt::network::Server& server) {
        bool start = false;
        for(auto cid: server.client_ids()) {
            if(!players_.count(cid)) continue;
            auto& player = players_[cid];
            smlt::optional<smlt::network::MessageTypeID> type;
            while((type = server.peek(cid))) {
                switch(type.value()) {
                case netmsg::ClientConfigMessage::MessageID: {
                    auto m = server.receive<netmsg::ClientConfigMessage>(cid);
                    if(m) { player.platform = m->platform; changed_ = true; }
                } break;
                case netmsg::ClientTeamChangeMessage::MessageID: {
                    auto m = server.receive<netmsg::ClientTeamChangeMessage>(cid);
                    if(m) {
                        Team t = m->selected_team == 1 ? TEAM_A : m->selected_team == 2 ? TEAM_B : TEAM_INVALID;
                        if(t != player.team) {
                            player.team = TEAM_INVALID;
                            int same = std::count_if(players_.begin(), players_.end(), [=](const std::pair<const int, Player>& p) { return p.second.team == t; });
                            if(t == TEAM_INVALID || same < config->car_count / 2) player.team = t;
                            changed_ = true;
                        }
                    }
                } break;
                case netmsg::ChatMessage::MessageID: {
                    auto m = server.receive<netmsg::ChatMessage>(cid);
                    if(m) relay_chat(server, m.value(), player.name);
                } break;
                case netmsg::LobbyCommandMessage::MessageID: {
                    auto m = server.receive<netmsg::LobbyCommandMessage>(cid);
                    if(m && cid == players_.begin()->first) {
                        apply(m.value());
                        start = start || m->start_game;
                    }
                } break;
                default:
                    server.skip(cid);
                }
            }
        }
        if(start) start_match(server);
    }

    void relay_chat(smlt::network::Server& server, netmsg::ChatMessage msg, const std::string& name) {
        for(auto& old: config->chat_messages_) if(old.id == msg.id) return;
        msg.timestamp = smlt::get_app()->time_keeper->now_in_us();
        std::memset(msg.user, 0, sizeof(msg.user));
        std::strncpy(msg.user, name.c_str(), sizeof(msg.user) - 1);   /* you can't talk as somebody else */
        msg.message[sizeof(msg.message) - 1] = 0;
        config->chat_messages_.push_back(msg);
        if(config->chat_messages_.size() > MAX_CHAT_MESSAGES) config->chat_messages_.erase(config->chat_messages_.begin());
        for(int i = 0; i < 3; ++i) server.send(netmsg::ChatMessage::MessageID, msg);
    }

    void apply(const netmsg::LobbyCommandMessage& m) {
        auto stadium_name = std::string((const char*) m.stadium_name, strnlen((const char*) m.stadium_name, 32));
        for(auto& s: stadiums_) if(s.name.encode() == stadium_name) config->chosen_stadium = s;
        for(auto& c: clubs_) {
            std::string i = c.initials.str();
            if(i == std::string((const char*) m.home_team, strnlen((const char*) m.home_team, 3))) config->first_club = c;
            if(i == std::string((const char*) m.away_team, strnlen((const char*) m.away_team, 3))) config->second_club = c;
        }
        const int minutes = m.car_count >> 4;
        config->length_in_seconds = 60 * (minutes ? minutes : 3);
        config->car_count = ((m.car_count & 15) == 2 && players_.size() <= 2) ? 2 : 4;
        limit_teams();
        changed_ = true;
    }

    void start_match(smlt::network::Server& server) {
        if(config->first_club.initials.str() == config->second_club.initials.str()) return;

        /* Everyone without a side gets one, then computer players fill the rest */
        int left[2] = {config->car_count / 2, config->car_count / 2};
        for(auto& p: players_) if(p.second.team != TEAM_INVALID) --left[p.second.team];
        auto next_side = [&]() { Team t = left[TEAM_A] >= left[TEAM_B] ? TEAM_A : TEAM_B; --left[t]; return t; };

        int i = 0;
        for(auto& p: players_) {
            if(p.second.team == TEAM_INVALID) p.second.team = next_side();
            auto& c = config->car_configs[i++];
            c.team = p.second.team;
            c.client_id = p.first;
            c.name = unicode(p.second.name, "utf-8");
            c.game_controller = GAME_CONTROLLER_NETWORK;
        }
        for(; i < 4; ++i) {
            auto& c = config->car_configs[i];
            c.team = i < config->car_count ? next_side() : TEAM_INVALID;
            c.client_id = -1;
            c.name = unicode();
            c.game_controller = GAME_CONTROLLER_AI;
        }
        broadcast(server, true);
        status("MATCH");
        scenes->activate("app");
    }

    void broadcast(smlt::network::Server& server, bool start) {
        netmsg::GameConfigMessage msg;
        auto put = [](uint8_t* to, const std::string& from, size_t max) { std::memcpy(to, from.data(), std::min(from.size(), max)); };

        put(msg.stadium_name, config->chosen_stadium->name.encode(), 31);
        put(msg.home_team, config->first_club.initials.str(), 3);
        put(msg.away_team, config->second_club.initials.str(), 3);
        msg.public_game = 1;
        msg.dedicated = 1;
        msg.game_time_in_seconds = config->length_in_seconds;
        msg.car_count = config->car_count;
        msg.start_game = start;
        config->human_player_count = msg.player_count = players_.size();
        std::memset(msg.player_client_ids, -1, sizeof(msg.player_client_ids));

        uint8_t* names[] = {msg.player_name0, msg.player_name1, msg.player_name2, msg.player_name3};
        auto side = [](Team t) -> uint8_t { return t == TEAM_A ? 1 : t == TEAM_B ? 2 : 0; };
        int i = 0;
        for(auto& p: players_) {
            msg.player_client_ids[i] = p.first;
            put(names[i], p.second.name, 31);
            (&msg.player_platform0)[i] = p.second.platform;
            (&msg.player_team0)[i] = side(p.second.team);
            ++i;
        }
        if(start) for(; i < 4; ++i) (&msg.player_team0)[i] = side(config->car_configs[i].team);

        for(int n = 0; n < (start ? 3 : 1); ++n) server.send(netmsg::GameConfigMessage::MessageID, msg);
        config->start_message = msg;

        since_sync_ = 0.0f;
        changed_ = false;
        if(!start) status("LOBBY");
    }

    void status(const char* state) {
        std::string line = std::string("ROOM ") + state + " " + std::to_string(players_.size()) + " " +
                           (players_.empty() ? "" : players_.begin()->second.name);
        if(line != last_status_) dc99_server_log(line);
        last_status_ = line;
    }
};

std::map<int, ServerLobbyScene::Player> ServerLobbyScene::players_;
bool ServerLobbyScene::ready_ = false;
bool ServerLobbyScene::had_players_ = false;
smlt::network::ConnectionProgress ServerLobbyScene::progress_;

/* Testing: a player with no screen, running the same client code as the Dreamcast */
static std::string JOIN;

class TestPlayerScene : public smlt::Scene<TestPlayerScene>, public GameConfigHolder {
public:
    TestPlayerScene(smlt::Window* window): smlt::Scene<TestPlayerScene>(window) {}

    void load() override {
        if(has_config()) std::_Exit(0);   /* back from a match: done */

        FILE* f = fopen(JOIN.c_str(), "rb");
        std::string token(NETCODE_CONNECT_TOKEN_BYTES, '\0');
        if(!f || !fread(&token[0], 1, token.size(), f)) std::_Exit(2);
        fclose(f);

        set_config(GameConfig());
        config->type = GAME_TYPE_ONLINE_CLIENT;
        config->network_manager = smlt::network::NetworkManager::create();
        register_net_messages(*config->network_manager);
        smlt::network::NetworkConfig net;
        net.protocol_id = ONLINE_PROTOCOL_ID;
        net.client.connect_token = token;
        started_ = config->network_manager->start(
            smlt::network::NETWORK_MODE_CLIENT, smlt::network::MATCHMAKER_MODE_ONLINE, net, &progress_);
    }

    void update(float dt) override {
        auto client = config->network_manager->client();
        if(!client || client->state() != smlt::network::CLIENT_STATE_CONNECTED) return;
        smlt::optional<smlt::network::MessageTypeID> type;
        while((type = client->peek())) {
            if(type.value() != netmsg::GameConfigMessage::MessageID) { client->skip(); continue; }
            auto got = client->receive<netmsg::GameConfigMessage>(nullptr);
            if(got && got->start_game) { join(got.value()); return; }
        }
        if((since_ask_ += dt) > 1.0f) {
            since_ask_ = 0.0f;
            netmsg::LobbyCommandMessage msg;
            std::strcpy((char*) msg.stadium_name, "Cobblestone Castle");
            std::memcpy(msg.home_team, "SKA", 3);
            std::memcpy(msg.away_team, "LVX", 3);
            msg.start_game = 1;
            client->send(netmsg::LobbyCommandMessage::MessageID, msg);
        }
    }

private:
    float since_ask_ = 0.0f;
    smlt::Promise<bool> started_;
    smlt::network::ConnectionProgress progress_;

    void join(const netmsg::GameConfigMessage& m) {
        config->dedicated = true;
        config->human_player_count = m.player_count;
        config->length_in_seconds = m.game_time_in_seconds;
        config->car_count = m.car_count;
        for(int i = 0; i < 4; ++i) {
            auto& c = config->car_configs[i];
            c.client_id = m.player_client_ids[i];
            c.team = (&m.player_team0)[i] == 1 ? TEAM_A : (&m.player_team0)[i] == 2 ? TEAM_B : TEAM_INVALID;
            c.game_controller = GAME_CONTROLLER_NULL;
        }
        auto clubs = load_clubs();
        config->first_club = clubs[1];
        config->second_club = clubs[0];
        for(auto& s: load_stadiums(true, true)) {
            if(s.name.encode() == (const char*) m.stadium_name) config->chosen_stadium = s;
        }
        scenes->activate("app");
    }
};

std::string dc99_server_first_scene() { return JOIN.empty() ? "server_lobby" : "test_player"; }

void dc99_server_register(smlt::SceneManager* scenes, smlt::ArgParser* args) {
    JOIN = args->arg_value<std::string>("dc99-join").value_or("");
    scenes->register_scene<TestPlayerScene>("test_player");
    PORT = std::atoi(args->arg_value<std::string>("dc99-port").value_or("30100").c_str());
    randombytes_buf(PRIVATE_KEY, sizeof(PRIVATE_KEY));
    scenes->register_scene<ServerLobbyScene>("server_lobby");
}

#endif
