// Pretend player for testing the lobby and match server.
// usage: test_bot HOST HTTP_PORT NAME host|join SECONDS [start_after] [lag_ms] [loss_percent]
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#include <chrono>
#include <cmath>
#include <deque>
#include <string>
#include "scenes/messages.h"
#include "networking/netcode/netcode.h"

static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

static std::string http(const char* host, int port, const std::string& req) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(port); inet_pton(AF_INET, host, &a.sin_addr);
    if(connect(s, (sockaddr*) &a, sizeof a)) { perror("connect"); exit(1); }
    (void) !write(s, req.data(), req.size());
    std::string out; char b[4096]; ssize_t n;
    while((n = read(s, b, sizeof b)) > 0) out.append(b, n);
    close(s);
    return out;
}
static std::string post(const char* h, int p, std::string path, std::string tok, std::string body) {
    auto r = http(h, p, "POST " + path + " HTTP/1.0\r\nX-Reality-Jump-Token: " + tok + "\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
    auto i = r.find("\r\n\r\n");
    return i == std::string::npos ? "" : r.substr(i + 4);
}
static std::string field(const std::string& j, std::string k) {
    auto i = j.find("\"" + k + "\": "); if(i == std::string::npos) return "";
    i += k.size() + 4; if(j[i] == '"') { ++i; return j.substr(i, j.find('"', i) - i); }
    return j.substr(i, j.find_first_of(",}", i) - i);
}

int main(int argc, char** argv) {
    const char* host = argv[1]; int port = atoi(argv[2]); std::string name = argv[3];
    bool make = std::string(argv[4]) == "host"; double secs = atof(argv[5]);
    double start_after = argc > 6 ? atof(argv[6]) : 0;
    float lag = argc > 7 ? atof(argv[7]) : 0, loss = argc > 8 ? atof(argv[8]) : 0;

    auto tok = field(post(host, port, "/ds/login", "", "{\"name\": \"" + name + "\", \"v\": 3}"), "token");
    std::string id;
    if(make) id = field(post(host, port, "/ds/rooms", tok, "{}"), "id");
    else id = field(http(host, port, "GET /ds/rooms?page=1 HTTP/1.0\r\n\r\n"), "id");
    printf("%s: room %s\n", name.c_str(), id.c_str());
    auto t = post(host, port, "/ds/rooms/" + id + "/join", tok, "{}");
    if(t.size() < 1024) { printf("%s: no token\n", name.c_str()); return 1; }
    t.resize(NETCODE_CONNECT_TOKEN_BYTES, 0);

    netcode_init();
    netcode_client_config_t cfg; netcode_default_client_config(&cfg);
    double t0 = now();
    auto c = netcode_client_create("0.0.0.0", &cfg, 0);
    netcode_client_connect(c, (uint8_t*) t.data());

    auto send = [&](int mid, smlt::network::NetworkStream d) {
        if(rand() % 1000 < loss * 10) return;
        uint8_t p[1200] = {0, (uint8_t) mid};
        memcpy(p + 2, d.data(), d.size());
        netcode_client_send_packet(c, p, d.size() + 2);
    };

    bool in_game = false, told = false, over = false, wrote_cfg = false; int snaps = 0, last = -1, gap = 0, goals = -1;
    double last_in = 0, last_ready = 0, last_snap = 0, worst = 0, ping = 0; int pings = 0, matches = 0;
    double sent[256] = {0}; uint16_t seq = 0; uint8_t jumps = 0;
    netmsg::SnapshotMessage S; int8_t ids[4]; int me = -1; double finished_at = 0;
    while(now() - t0 < secs) {
        double T = now() - t0;
        netcode_client_update(c, T);
        int st = netcode_client_state(c);
        if(st < 0) { printf("%s: connection failed %d\n", name.c_str(), st); return 1; }
        int n; uint64_t sq;
        while(auto p = netcode_client_receive_packet(c, &n, &sq)) {
            if(rand() % 1000 < loss * 10) { netcode_client_free_packet(c, p); continue; }
            smlt::network::NetworkStream d(p + 2, p + n); int mid = p[1];
            netcode_client_free_packet(c, p);
            if(mid == netmsg::GAME_CONFIG_MESSAGE_ID) {
                auto m = netmsg::GameConfigMessage::deserialize(d);
                memcpy(ids, m.player_client_ids, 4);
                me = -1; for(int i = 0; i < 4; ++i) if(ids[i] == netcode_client_index(c)) me = i;
                if(!wrote_cfg) { wrote_cfg = true; netmsg::ClientConfigMessage cc; cc.platform = netmsg::PLATFORM_DREAMCAST; send(netmsg::CLIENT_CONFIG_MESSAGE_ID, netmsg::ClientConfigMessage::serialize(cc)); }
                if(m.start_game && !in_game && T > finished_at + 2) { in_game = true; over = false; snaps = 0; last = -1; seq = 0; printf("%s: %.1fs match starting, I'm slot %d, %d players, %s, %.3s v %.3s\n", name.c_str(), T, me, m.player_count, m.stadium_name, m.home_team, m.away_team); }
                if(!told && !m.start_game) { told = true; printf("%s: %.1fs in the lobby, slot %d of %d, leader %d\n", name.c_str(), T, me, m.player_count, ids[0]); }
            } else if(mid == netmsg::SNAPSHOT_MESSAGE_ID) {
                S = netmsg::SnapshotMessage::deserialize(d);
                if(last >= 0 && S.snapshot > last + 1) gap += S.snapshot - last - 1;
                last = S.snapshot; ++snaps;
                if(last_snap) worst = std::max(worst, T - last_snap);
                last_snap = T;
                if(S.input_ack) { ping += T - sent[S.input_ack & 255]; ++pings; }
                int g = S.goals[0] * 100 + S.goals[1];
                if(g != goals) { goals = g; printf("%s: %.1fs score %d-%d, %ds left\n", name.c_str(), T, S.goals[0], S.goals[1], S.seconds_left); }
            } else if(mid == netmsg::GAME_FINISHED_MESSAGE_ID && in_game) {
                auto m = netmsg::GameFinishedMessage::deserialize(d);
                in_game = false; finished_at = T; ++matches; last_snap = 0;
                printf("%s: %.1fs finished %d-%d (quit=%d) snaps %d lost %d worst gap %.0f ms ping %.1f ms\n", name.c_str(), T, m.team_a_goals, m.team_b_goals, m.force_quit, snaps, gap, worst * 1000, pings ? ping / pings * 1000 : 0);
            }
        }
        if(st == NETCODE_CLIENT_STATE_CONNECTED) {
            if(in_game && T - last_ready > 1 && !snaps) { last_ready = T; send(netmsg::CLIENT_READY_MESSAGE_ID, {'O', 'K'}); }
            if(!in_game && start_after && T > start_after && T - last_ready > 1 && me == 0 && !matches) {
                last_ready = T; netmsg::LobbyCommandMessage m;
                strcpy((char*) m.stadium_name, "Cobblestone Castle"); memcpy(m.home_team, "SKA", 3); memcpy(m.away_team, "LVX", 3); m.start_game = 1;
                send(netmsg::LOBBY_COMMAND_MESSAGE_ID, netmsg::LobbyCommandMessage::serialize(m));
            }
            if(in_game && snaps && T - last_in > 1 / 30.0) {
                last_in = T; netmsg::ClientInputMessage m; m.sequence = ++seq; sent[seq & 255] = T;
                if(rand() % 60 == 0) ++jumps;
                m.jump = jumps; m.rtrigger = 127;
                if(me >= 0) { auto d = S.ball.position - S.cars[me].position; float l = std::max(1.0f, std::sqrt(d.x * d.x + d.z * d.z)); m.x = 127 * d.x / l; m.y = -127 * d.z / l; }
                send(netmsg::CLIENT_INPUT_MESSAGE_ID, netmsg::ClientInputMessage::serialize(m));
            }
        }
        usleep(3000);
    }
    netcode_client_disconnect(c);
    printf("%s: leaving; snaps %d lost %d worst gap %.0f ms ping %.1f ms\n", name.c_str(), snaps, gap, worst * 1000, pings ? ping / pings * 1000 : 0);
    netcode_client_destroy(c); netcode_term();
}
