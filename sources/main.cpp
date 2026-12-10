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

KOS_INIT_FLAGS(INIT_DEFAULT);

#ifdef DC99_SCREEN_LOG
/* DC99 debug: print all log output on the TV, before anything else runs */
#include <kos/dbgio.h>
#include <sys/stat.h>
#include <errno.h>
#include <stdio.h>
__attribute__((constructor(101))) static void dc99_screen_log() {
    dbgio_dev_select("fb");
    printf("DC99 screen log - static init starting\n");
}
#endif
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
#endif

#include "scenes/base/game_config_holder.h"

#include "options.h"
#include "input.h"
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
#endif

        S_DEBUG("Scenes registered");

        auto opts = get_options();
        if(!opts) {
            S_ERROR("Unable to get options!");
            return false;
        }

        S_DEBUG("Getting domain");

        opts->domain = args->arg_value<std::string>("mm-host").value_or("realityjump.co.uk");
        //opts->domain = "localhost:8000";

        S_DEBUG("Domain is: {0}", get_options()->domain);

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
    {
        printf("DC99: main() reached\n");
        const char* tests[] = {"/cd", "/cd/assets", "/cd/assets/fonts/Kanit/Kanit-Regular.ttf",
                               "/cd/ASSETS/FONTS/KANIT/KANIT-REGULAR.TTF", "/cd/1ST_READ.BIN"};
        for(auto t: tests) {
            struct stat st;
            int sr = stat(t, &st);
            int se = errno;
            file_t f = fs_open(t, O_RDONLY);
            printf("%s\n  stat=%d errno=%d size=%ld open=%s\n", t, sr, se,
                   sr == 0 ? (long) st.st_size : -1L, f >= 0 ? "OK" : "FAIL");
            if(f >= 0) fs_close(f);
        }
        file_t d = fs_open("/cd", O_RDONLY | O_DIR);
        printf("/cd listing:");
        if(d >= 0) {
            const dirent_t* e; int n = 0;
            while((e = fs_readdir(d)) && n < 8) { printf(" %s", e->name); n++; }
            fs_close(d);
        } else printf(" (open dir failed)");
        const char* f = "/cd/assets/fonts/Kanit/Kanit-Regular.ttf";
        printf("\nengine exists(font)=%d\n", (int) kfs::path::exists(f));
        printf("engine abs(/cd/assets)=%s\n", kfs::path::abs_path("/cd/assets").c_str());
        printf("engine join=%s\n", kfs::path::norm_path(kfs::path::join("/cd/assets", "fonts/Kanit/Kanit-Regular.ttf")).c_str());
        printf("DC99: holding 15s for photo\n");
        thd_sleep(15000);
        atexit([]() { printf("DC99: exited - holding 30s\n"); thd_sleep(30000); });
    }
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
