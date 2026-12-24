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

#ifdef __DREAMCAST__

#include <kos.h>
#include <arch/gdb.h>

/* DC99: no INIT_NET. That makes KOS look for a network before the game starts, up to a minute of black
 * screen without a cable. The network starts when somebody picks ONLINE: start_lan() in netconnect.cpp */
KOS_INIT_FLAGS(INIT_DEFAULT);

/* ---- DC99 sampling profiler -------------------------------------------
 * A high-priority thread wakes ~1000x a second and notes which function each
 * runnable thread was executing. The game scene shows the top functions on
 * screen; addresses are matched to names with funcs.txt from the build. */
namespace dc99prof {
static uint32_t* funcs = nullptr;     /* sorted function start addresses */
static uint32_t nfuncs = 0;
static uint32_t* counts = nullptr;
static bool bucketed = false;         /* no funcs.bin: 256-byte buckets */
static const uint32_t BASE = 0x8c010000, NBUCKETS = 32768;
struct Thr { char label[16]; uint32_t n; };
static Thr thr[12]; static int nthr = 0;
static volatile uint32_t total = 0, idle = 0;
static volatile bool reset_req = false;
static uint32_t ring[4096]; static uint32_t nring = 0;   /* recent exact addresses */
static kthread_t* self = nullptr;
static kthread_t* ready[8]; static int nready = 0; static bool other_ready = false;

static int index_of(uint32_t pc) {
    if(bucketed) {
        if(pc < BASE) return -1;
        uint32_t i = (pc - BASE) >> 8;
        return i < NBUCKETS ? (int) i : -1;
    }
    if(!nfuncs || pc < funcs[0]) return -1;
    uint32_t lo = 0, hi = nfuncs - 1;
    while(lo < hi) { uint32_t mid = (lo + hi + 1) / 2; if(funcs[mid] <= pc) lo = mid; else hi = mid - 1; }
    return (int) lo;
}

static int collect(kthread_t* t, void*) {
    if(t == self || nready >= 8) return 0;
    if(t->state != STATE_READY && t->state != STATE_RUNNING) return 0;
    if(strcmp(t->label, "[idle]") != 0) other_ready = true;
    ready[nready++] = t;
    return 0;
}

static void* run(void*) {
    while(true) {
        thd_sleep(1);
        if(reset_req) {
            memset(counts, 0, sizeof(uint32_t) * (bucketed ? NBUCKETS : nfuncs));
            for(int i = 0; i < nthr; ++i) thr[i].n = 0;
            total = idle = 0; nring = 0; reset_req = false;
        }
        nready = 0; other_ready = false;
        thd_each(&collect, nullptr);
        ++total;
        if(!other_ready) { ++idle; continue; }
        for(int r = 0; r < nready; ++r) {
            kthread_t* t = ready[r];
            if(strcmp(t->label, "[idle]") == 0) continue;
            int i = index_of(t->context.pc);
            if(i >= 0) ++counts[i];
            ring[nring++ & 4095] = t->context.pc;
            int k = 0;
            while(k < nthr && strncmp(thr[k].label, t->label, 15) != 0) ++k;
            if(k == nthr && nthr < 12) { strncpy(thr[k].label, t->label, 15); thr[k].label[15] = 0; thr[k].n = 0; ++nthr; }
            if(k < nthr) ++thr[k].n;
        }
    }
    return nullptr;
}
}

void dc99_prof_start() {
    using namespace dc99prof;
    if(self) return;
    FILE* f = fopen("/cd/assets/dc99/funcs.bin", "rb");
    if(f) {
        fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
        funcs = (uint32_t*) malloc(sz);
        nfuncs = funcs ? fread(funcs, 4, sz / 4, f) : 0;
        fclose(f);
    }
    bucketed = (nfuncs == 0);
    counts = (uint32_t*) calloc(bucketed ? NBUCKETS : nfuncs, sizeof(uint32_t));
    if(!counts) return;
    self = thd_create(0, run, nullptr);
    if(self) thd_set_prio(self, 1);
}

/* Fills up to max lines of text; resets the counts for the next window. */
int dc99_prof_report(char (*out)[64], int max) {
    using namespace dc99prof;
    if(!self || !total) return 0;
    uint32_t tot = total, n = bucketed ? NBUCKETS : nfuncs;
    int lines = 0;
    char* p = out[lines]; int left = 64;
    int w = snprintf(p, left, "cpu idle %d%%", (int) (100 * idle / tot));
    for(int k = 0; k < nthr && w < left; ++k) {
        if(thr[k].n * 100 / tot < 2) continue;
        w += snprintf(p + w, left - w, " %s %d%%", thr[k].label, (int) (100 * thr[k].n / tot));
    }
    ++lines;
    static uint32_t shown[16]; int ns = 0;
    while(lines < max && ns < 16) {
        uint32_t best = 0, bi = 0;
        for(uint32_t i = 0; i < n; ++i) {
            if(counts[i] <= best) continue;
            bool dup = false; for(int j = 0; j < ns; ++j) if(shown[j] == i) dup = true;
            if(!dup) { best = counts[i]; bi = i; }
        }
        if(!best) break;
        shown[ns++] = bi;
        uint32_t addr = bucketed ? BASE + (bi << 8) : funcs[bi];
        /* the single busiest instruction inside this function */
        uint32_t hot = 0, hot_n = 0, in_fn = 0, have = nring < 4096 ? nring : 4096;
        uint32_t end = bucketed ? addr + 256 : (bi + 1 < nfuncs ? funcs[bi + 1] : 0xffffffffu);
        for(uint32_t r = 0; r < have; ++r) {
            uint32_t pc = ring[r];
            if(pc < addr || pc >= end) continue;
            ++in_fn;
            if((in_fn & 7) != 1) continue;            /* every 8th sample is enough to find it */
            uint32_t c = 0;
            for(uint32_t q = 0; q < have; q += 2) c += (ring[q] == pc);
            if(c > hot_n) { hot_n = c; hot = pc; }
        }
        snprintf(out[lines++], 64, "%08lx %d%%  +%lx %d%%", (unsigned long) addr, (int) (100 * best / tot),
                 (unsigned long) (hot - addr), in_fn ? (int) (200 * hot_n / in_fn) : 0);
    }
    reset_req = true;
    return lines;
}
/* ---------------------------------------------------------------------- */

#elif defined(__PSP__)
#include <pspkernel.h>
#include <pspdebug.h>

#define VERS    1 // version
#define REVS    0 // revision

PSP_MODULE_INFO("Driving Strikers", 0x200, VERS, REVS);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER);
PSP_HEAP_THRESHOLD_SIZE_KB(1024);
#endif

#include "networking/http/client.h"
#include "networking/http/utils.h"
#include "version.h"

#include <simulant/simulant.h>
#include <queue>
#include <clocale>

#include "scenes/game.h"
#include "scenes/menu.h"
#include "scenes/new_game.h"
#include "scenes/title.h"
#include "scenes/logo_parade.h"
#include "scenes/credits.h"
#include "scenes/loading.h"
#include "scenes/team_select.h"
#include "scenes/stadium_select.h"
#include "scenes/league_table.h"
#include "scenes/auth.h"
#include "scenes/options.h"
#include "scenes/league_result.h"
#include "scenes/vmu_select.h"
#include "scenes/language_select.h"
#include "scenes/modem_dial.h"

#if !DISABLE_NETWORKING
#include "scenes/online.h"
#include "scenes/game_lobby.h"
#include "scenes/join_game.h"
#include "scenes/session_list.h"
#include "scenes/rankings.h"
#endif

#include "scenes/base/game_config_holder.h"

#ifdef DC99_SCREEN_LOG
/* DC99 "black box" debug build: keeps the last log lines in memory and shows
 * them on the TV if the game stops drawing frames for 6s, or when L+R
 * triggers are held for 2s. Normal play looks normal. */
#include <kos/dbgio.h>
#include <dc/maple.h>
#include <dc/maple/controller.h>
#include <stdio.h>
#include <atomic>
#include <malloc.h>
#include <exception>
#include <new>
extern volatile unsigned long dc99_frame_counter;
namespace dc99 {
static const int LINES = 34, WIDTH = 52;
static char ring[LINES][WIDTH + 1];
static std::atomic<int> next{0};
static void add_line(const std::string& text) {
    int i = next.fetch_add(1) % LINES;
    snprintf(ring[i], WIDTH + 1, "%s", text.c_str());
}
class RingHandler : public smlt::Handler {
    void do_write_message(smlt::Logger*, const smlt::DateTime&, const std::string& level,
                          const std::string& message) override {
        std::string m = message;
        auto esc = m.find("\033["); /* strip colour codes */
        while(esc != std::string::npos) {
            auto end = m.find('m', esc);
            m.erase(esc, (end == std::string::npos) ? std::string::npos : end - esc + 1);
            esc = m.find("\033[");
        }
        add_line(level.substr(0, 1) + " " + m);
    }
};
static void dump(const char* why) {
    dbgio_dev_select("fb");
    printf("\n\n=== DC99 BLACK BOX: %s ===\n", why);
    int n = next.load();
    for(int k = (n > LINES ? n - LINES : 0); k < n; ++k) printf("%s\n", ring[k % LINES]);
    printf("=== frame %lu ===\n", (unsigned long) dc99_frame_counter);
}
static void* watchdog(void*) {
    unsigned long last = 0; int still = 0, held = 0;
    for(;;) {
        thd_sleep(200);
        unsigned long f = dc99_frame_counter;
        still = (f == last && f > 0) ? still + 1 : 0; last = f;
        maple_device_t* c = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t* st = c ? (cont_state_t*) maple_dev_status(c) : nullptr;
        held = (st && st->ltrig > 200 && st->rtrig > 200) ? held + 1 : 0;
        if(still == 30) dump("no frames for 6s");
        if(held == 10) dump("L+R held");
    }
    return nullptr;
}
}  // namespace dc99
extern "C" void __real_abort(void);
extern "C" void __wrap_abort(void) {
    void* caller = __builtin_return_address(0);
    printf("DC99: abort() called from %p\n", caller);
    dc99::dump("abort");
    thd_sleep(30000);
    __real_abort();
}
namespace dc99 {
static void print_mem(const char* tag) {
    struct mallinfo mi = mallinfo();
    printf("DC99MEM %s: heap=%d used=%d free=%d\n", tag, mi.arena, mi.uordblks, mi.fordblks);
}
static void on_terminate() {
    printf("DC99: terminate called\n");
    if(auto e = std::current_exception()) {
        try { std::rethrow_exception(e); }
        catch(const std::exception& ex) { printf("DC99: uncaught exception: %s\n", ex.what()); }
        catch(...) { printf("DC99: uncaught non-std exception\n"); }
    }
    print_mem("at terminate");
    dump("terminate");
    thd_sleep(30000);
    abort();
}
static void on_out_of_memory() {
    printf("DC99: OUT OF MEMORY\n");
    print_mem("at OOM");
    dump("out of memory");
    thd_sleep(30000);
    abort();
}
static void start() {
    std::set_terminate(on_terminate);
    std::set_new_handler(on_out_of_memory);
    smlt::get_logger("/")->add_handler(std::make_shared<RingHandler>());
    thd_create(true, watchdog, nullptr);
}
}
#endif

#include "options.h"
#include "networking/dc99_online.h"
#include "dc99_debug.h"
#include <sstream>
#include "input.h"
#include "dc99_server.h"
#include "misc/ads.h"

#ifdef STEAM
#include "steam_api.h"
#endif

#if defined(_WIN32)
#include <windows.h>
#include <combaseapi.h>
#include <shlobj.h>
#endif

/* If true, then enable exiting to the menu when all buttons are pressed */
#define SEGA_POWERED_DEMO 0

using namespace smlt;


class BFontLoggingHandler : public smlt::Handler {
public:
    BFontLoggingHandler() {
#ifdef __DREAMCAST__
        bfont_set_encoding(BFONT_CODE_ISO8859_1);
#endif

        conn_ = smlt::get_app()->signal_frame_finished().connect([=]() {
            render();
        });
    }

    ~BFontLoggingHandler() {
        conn_.disconnect();
    }

private:
    void do_write_message(
        Logger* logger,
        const DateTime& time,
        const std::string& level,
        const std::string& message) override {

        lines_.push_back(message);
        while(lines_.size() > 5) {
            lines_.pop_front();
        }
    }

    std::list<std::string> lines_;
    smlt::sig::connection conn_;

    void render() {
        int i = 0;
        for(auto line: lines_) {

#ifdef __DREAMCAST__
            int offset = (((i * 32) * 640) + 32);
            bfont_draw_str(vram_s + offset, 640, 1, (char*) line.c_str());
#endif

            ++i;
        }
    }
};


class DrivingStrikers:
    public Application {

public:
    DrivingStrikers(const AppConfig& config, void* platform_state):
        Application(config, platform_state) {

        args->define_arg("--skip-splash", ARG_TYPE_BOOLEAN, "whether or not to skip the Simulant splash screen");
#if !IS_DEMO_MODE
        args->define_arg("--host-game", ARG_TYPE_BOOLEAN, "automatically start in host game mode");
        args->define_arg("--join-game", ARG_TYPE_BOOLEAN, "start in join game mode");
        args->define_arg("--mm-host", ARG_TYPE_STRING, "override the matchmaker host name");
        args->define_arg("--league-results", ARG_TYPE_BOOLEAN, "go straight to the league results screen");
#endif

#ifdef DC99_SERVER
        args->define_arg("--dc99-port", ARG_TYPE_STRING, "UDP port for this room");
        args->define_arg("--dc99-join", ARG_TYPE_STRING, "Testing: play in a room, using this connect token file");
#endif
        args->define_arg("--windowed", ARG_TYPE_BOOLEAN, "start in windowed mode");
        args->define_arg("--lang", ARG_TYPE_STRING, "activate a particular language code");
        args->define_arg("--touch-mode", ARG_TYPE_BOOLEAN, "simulate a touchscreen device");
        args->define_arg("--team-select", ARG_TYPE_BOOLEAN, "skip straight to quick match team select");
    }

    bool pre_init() override {
        if(touch_mode_override()) {
            config->show_cursor = true;
        }

        initialize_video_mode();
        return true;
    }

    void initialize_video_mode() {
#ifndef __DREAMCAST__
        /* Other platforms have a predictable options file
         * location, so we can access the options here and set
         * any chosen video mode */

        auto opts = get_options();
        opts->reload();

        if(args->arg_value<bool>("windowed").value_or(false)) {
            config->fullscreen = false;
            config->width = 640;
            config->height = 480;
        } else {
            config->fullscreen = opts->fullscreen;
        }

        /* If we're in windowed mode, what resolution did we choose? */
        if(!config->fullscreen && opts->resolution != "auto") {
            auto parts = smlt::split(opts->resolution, "x", 1);
            if(parts.size() == 2) {
                config->width = std::stoi(parts[0]);
                config->height = std::stoi(parts[1]);
            } else {
                S_ERROR("Invalid resolution: {0}", opts->resolution);
            }
        }

        if(config->fullscreen || opts->resolution == "auto") {
            auto res = smlt::get_platform()->native_resolution();
            config->width = res.width;
            config->height = res.height;
            config->width = 640;
            config->height = 480;
        }
#endif
    }

    bool init() override
    {
        smlt::network::init_sockets();

        window->set_escape_to_quit(false);

        // Register screens here
        scenes->register_scene<LogoParadeScene>("main");
        scenes->register_scene<TitleScene>("title");
        scenes->register_scene<MenuScene>("menu");
        scenes->register_scene<NewGameScene>("new_game");
        scenes->register_scene<GameScene>("app");
        scenes->register_scene<CreditsScene>("credits");
        scenes->register_scene<LoadingScene>("loading");
        scenes->register_scene<TeamSelect>("team_select");
        scenes->register_scene<StadiumSelect>("stadium_select");
        scenes->register_scene<OptionsScene>("options");
        scenes->register_scene<VMUSelect>("vmu_select");
        scenes->register_scene<LanguageSelectScene>("language_select");
        scenes->register_scene<ModemDialScene>("modem_dial");

#if !IS_DEMO_MODE
        scenes->register_scene<LeagueTable>("league_table");
        scenes->register_scene<LeagueResult>("league_result");
#endif

#if !DISABLE_NETWORKING
        scenes->register_scene<OnlineScene>("online");
        scenes->register_scene<AuthScene>("auth");
        scenes->register_scene<GameLobbyScene>("game_lobby");
        scenes->register_scene<JoinGameScene>("join_game");
        scenes->register_scene<SessionListScene>("session_list");
        scenes->register_scene<RankingsScene>("rankings");
#endif

        S_DEBUG("Scenes registered");

        auto opts = get_options();
        if(!opts) {
            S_ERROR("Unable to get options!");
            return false;
        }

        S_DEBUG("Getting domain");

        /* DC99: the server address is a text file on the disc, so it can change without a new build */
        opts->servers.clear();
        auto host_file = vfs->read_file("assets/dc99/server.txt");
        if(host_file) {
            std::stringstream contents;
            contents << host_file->rdbuf();
            opts->servers = read_server_list(contents.str());
        }
        auto forced = args->arg_value<std::string>("mm-host");
        if(forced) opts->servers = {forced.value()};
        if(opts->servers.empty()) opts->servers.push_back("webirc.dc99.net:8099");
        opts->domain = opts->servers[0];
        //opts->domain = "localhost:8000";

        S_DEBUG("Domain is: {0}", get_options()->domain);

#ifdef DC99_SERVER
        initialize_controller_axises(window->input.get());
        dc99_server_register(scenes.get(), args.get());
        scenes->activate(dc99_server_first_scene());
        return true;
#endif

        bool default_skip_splash = false;

        /* Skip the splash, and title if --skip-splash is passed */
        if(args->arg_value<bool>("skip-splash").value_or(std::move(default_skip_splash))) {
            scenes->activate("title");
        }
#if !DISABLE_NETWORKING
        else if(args->arg_value<bool>("host-game").value_or(false)) {
            scenes->activate("game_lobby", LOBBY_MODE_SERVER);
        } else if(args->arg_value<bool>("join-game").value_or(false)) {
            scenes->activate("join_game");
        } else if(args->arg_value<bool>("league-results").value_or(false)) {
            scenes->activate("league_result");
        } else if(args->arg_value<bool>("team-select").value_or(false)) {
            auto clubs = load_clubs();
            auto stadiums = load_stadiums(true, true);
            GameConfig config;
            config.type = GAME_TYPE_MATCH;
            config.chosen_stadium = stadiums[0];
            config.first_club = clubs[0];
            config.second_club = clubs[1];
            config.car_count = two_car_mode_enabled ? 2 : 4;
            config.car_configs[0].team = TEAM_A;
            config.car_configs[0].game_controller = GAME_CONTROLLER_PLAYER;
            config.car_configs[1].team = TEAM_B;
            config.car_configs[1].game_controller = GAME_CONTROLLER_AI;
            config.car_configs[2].team = TEAM_A;
            config.car_configs[2].game_controller = GAME_CONTROLLER_AI;
            config.car_configs[3].team = TEAM_B;
            config.car_configs[3].game_controller = GAME_CONTROLLER_AI;
            set_config(config);
            scenes->activate("new_game");
        }

        const char* l = std::setlocale(LC_CTYPE, "");
        if(l != NULL) {
            S_DEBUG("Locale was: {0}", l);

            std::string locale = l;
            auto parts = smlt::split(locale, ".", 1);
            if(parts.size() > 0) {
                locale = parts[0];
                S_INFO("Activating language {0}", locale);
                activate_language(locale);
            }
        } else {
            S_WARN("Unable to detect language");
        }

#ifdef STEAM
        if(SteamAPI_Init()) {
            const char* steam_lang = SteamApps()->GetCurrentGameLanguage();
            const std::map<std::string, std::string> codes = {
                {"english", "en"},
                {"german", "de"},
                {"brazilian", "pt-br"},
                {"portuguese", "pt"},
                {"italian", "it"},
                {"french", "fr"},
                {"spanish", "es"},
            };
            auto it = codes.find(steam_lang);
            if(it != codes.end()) {
                activate_language(it->second);
            }
        }

        /* Make sure we regularly run the steam callbacks */
        signal_update().connect([&](float) {
            SteamAPI_RunCallbacks();
        });
#endif

        std::string lang = args->arg_value<std::string>("lang").value_or("");
        if(!lang.empty()) {
            activate_language(lang);
        }
#endif

#if BENCHMARK_MODE
        S_INFO("Executing BENCHMARK MODE!");

        auto clubs = load_clubs();
        GameConfig config;
        config.first_club = clubs[0];
        config.second_club = clubs[1];
        config.length_in_seconds = 0;

        auto stadia = load_stadiums();
        config.chosen_stadium = *std::find_if(stadia.begin(), stadia.end(), [](const Stadium& entry) -> bool {
            return entry.name == "Moon Light City";
        });
        int i = 0;
        for(auto& conf: config.car_configs) {
            conf.game_controller = GAME_CONTROLLER_AI;
            if(i++ < 2) {
                conf.team = TEAM_A;
            } else {
                conf.team = TEAM_B;
            }
        }

        set_config(config);
        scenes->activate("app");
#endif

        /* Build up a set of controller axises globally */
        initialize_controller_axises(window->input.get());

        smlt::http::set_global_request_headers(
            {
                {"X-Reality-Jump-Version", get_game_version()},
                {"X-Reality-Jump-Game", "driving-strikers"},
                {"X-Reality-Jump-Platform", smlt::get_platform()->name()}
            }
        );

        return true;
    }
};

extern "C" {

#ifdef __DREAMCAST__

extern int net_dhcp_request(void);
extern void glDisable(unsigned int cap);

void dreamcast_exit() {
    auto app = smlt::get_app();
    if(app) {
        for(auto code: {
            smlt::JOYSTICK_BUTTON_A,
            smlt::JOYSTICK_BUTTON_B,
            smlt::JOYSTICK_BUTTON_X,
            smlt::JOYSTICK_BUTTON_Y,
            smlt::JOYSTICK_BUTTON_START}) {

            auto controller = app->window->input_state->game_controller(smlt::GameControllerIndex(0));

            if(!controller->button_state(code)) {
                return;
            }
        }

        app->stop_running();
    }
}

/* Custom assert handler thanks to mrneo! */
static void drawtext(int x, int y, const char *string) {
    printf("%s\n", string);
    int offset = ((y * 640) + x);
    bfont_draw_str(vram_s + offset, 640, 1, (char*) string);
}

static void assert_hnd(const char *file, int line, const char *expr, const char *msg, const char *func) {
    char strbuffer[1024];

    /* Reset video mode, clear screen */
    vid_set_mode(DM_640x480, PM_RGB565);
    vid_empty();

    /* Display the error message on screen */
    drawtext(32, 64, "FATAL ERROR");

    sprintf(strbuffer, " Location: %s, line %d (%s)", file, line, func);
    drawtext(32, 96, strbuffer);

    sprintf(strbuffer, "Assertion: %s", expr);
    drawtext(32, 128, strbuffer);

    sprintf(strbuffer, "  Message: %s", msg);
    drawtext(32, 160, strbuffer);
    arch_exit();
}

#endif

}

extern "C" {

#ifdef __ANDROID__
void android_main(struct android_app* platform_state) {
    int argc = 0;
    char* argv[1];

#else
int main(int argc, char* argv[]) {
#ifdef __DREAMCAST__
    /* DC99: make sure the disc is mounted and readable before the engine
     * starts looking for files (up to ~5s, normally instant) */
    for(int i = 0; i < 50; ++i) {
        file_t probe = fs_open("/cd/assets/fonts/Kanit/Kanit-Regular.ttf", O_RDONLY);
        if(probe >= 0) { fs_close(probe); break; }
        thd_sleep(100);
    }
#endif
#ifdef DC99_SCREEN_LOG
    dc99::start();
#else
    dc99_debug_start();
#endif
    void* platform_state = nullptr;
#endif

    AppConfig config;
    config.title = "driving-strikers";
    config.search_paths.push_back("assets");

    //config.development.force_sound_driver = "null";
#ifndef __PSP__
    config.development.force_renderer = "gl1x";
#endif
    config.general.stage_node_pool_size = 256;

    // Dreamcast only
    config.search_paths.push_back("/cd/assets");
    config.search_paths.push_back("/pc/assets");

    // For Flatpak
    config.search_paths.push_back(kfs::exe_dirname() + "/assets");

#ifdef _WIN32
    /* Windows doesn't do anything useful with stdout - even now, in 2022.
     * So we log to file there */

// #ifdef STEAM
    auto appdata = kfs::exe_dirname();
    if(!appdata.empty()) {
// #else
//    PWSTR path = NULL;
//    SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, NULL, &path);
//    if (path != NULL) {
//        char str[128] = {'\0'};
//        wcstombs(str, path, 128);
//        std::string appdata = std::string(str);
//        CoTaskMemFree(path);
// #endif
        auto log_path = kfs::path::join(appdata, "driving-strikers.log");
        smlt::get_logger("/")->add_handler(std::make_shared<smlt::FileHandler>(log_path));

        S_WARN("Outputting to {0}", log_path);
    }

#endif

#ifdef __DREAMCAST__
    config.width = 640;
    config.height = 480;
#else
    for(int i = 0; i < argc; ++i) {
        if(argv[i] == std::string("--windowed")) {
            config.fullscreen = false;
        }
    }
#endif

    config.ui.font_family = "Kanit";
    config.ui.font_size = 20 * ((config.height == 0) ? 2 : ui_scale(config.height));
#ifndef NDEBUG
    config.log_level = smlt::LOG_LEVEL_VERBOSE;
#else
    config.development.additional_memory_logging = false;
    config.log_level = smlt::LOG_LEVEL_WARN;
#endif
#ifdef DC99_SCREEN_LOG
    config.log_level = smlt::LOG_LEVEL_DEBUG;
#endif

    config.enable_vsync = true;

#ifdef __DREAMCAST__
    assert_set_handler(assert_hnd);

#ifndef NDEBUG
    /* If we're debugging, put /cd at the beginning of the search path */
    config.search_paths.insert(config.search_paths.begin(), "/cd");
#endif

#endif

    DrivingStrikers app(config, platform_state);
    auto ret = app.run(argc, argv);

#ifdef __DREAMCAST__
    /* If we're on the SEGA POWERED demo disc, then
     * return to that on shutdown */
#if SEGA_POWERED_DEMO
    void *subelf;
    int length = fs_load("/cd/plugins/dcmc.pl", &subelf);
    arch_exec(subelf, length);
#else
    arch_reboot();
#endif
#endif

#ifdef __PSP__
    sceKernelExitGame();
#endif

#ifdef STEAM
    SteamAPI_Shutdown();
#endif

#ifdef __ANDROID__
    _S_UNUSED(ret);
#else
    return ret;
#endif
}

}
