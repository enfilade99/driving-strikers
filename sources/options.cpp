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
#include <simulant/utils/kfs.h>
#include <simulant/utils/json.h>

#include "networking/http/utils.h"
#include "input.h"

#if defined(_WIN32)
#define NTDDI_VERSION 0x06000000
#include <windows.h>
#include <combaseapi.h>
#include <shlobj.h>
#endif

#include "options.h"

inline std::string generate_player_name() {
    S_DEBUG("Generating random name");
    smlt::RandomGenerator rgen;

    S_DEBUG("Random seeded");

    char suffix[4] = {
        (char) rgen.int_in_range(65, 90),
        (char) rgen.int_in_range(65, 90),
        (char) rgen.int_in_range(65, 90),
        '\0'
    };

    S_DEBUG("Using suffix {0}, {1}, {2}, {3}", suffix[0], suffix[1], suffix[2], suffix[3]);
    return std::string("Player") + std::string(suffix);
}

Options* get_options() {
    static Options opts;

    if(opts.player_name.empty()) {
        opts.player_name = generate_player_name();
    }

    return &opts;
}

smlt::optional<std::string> Options::save_file_path() const {
    std::string config_path;
#if defined(__DREAMCAST__)
    return (vmu_path.empty()) ? smlt::optional<std::string>() : vmu_path;
#elif defined(_WIN32)
    PWSTR path = NULL;
    SHGetKnownFolderPath(FOLDERID_SavedGames, KF_FLAG_CREATE, NULL, &path);
    if (path != NULL) {
        char str[128] = {'\0'};
        wcstombs(str, path, 128);
        config_path = std::string(str);
        CoTaskMemFree(path);
    } else {
        return smlt::optional<std::string>();
    }
#else
    const char* env = std::getenv("XDG_CONFIG_HOME");
    if(!env) {
        env = std::getenv("HOME");
        if(!env) {
            S_ERROR("Couldn't find config home");
            return smlt::optional<std::string>();
        } else {
            config_path = kfs::path::join(std::string(env), ".config");
        }
    } else {
        config_path = std::string(env);
    }
#endif

    return kfs::path::join(kfs::path::join(config_path, "driving-strikers"), "config.json");
}

/* Four different ones out of A B X Y L R */
bool Options::good_buttons(const std::string& b) {
    if(b.size() != 4) return false;
    for(std::size_t i = 0; i < 4; ++i) {
        if(std::string("ABXYLR").find(b[i]) == std::string::npos || b.find(b[i]) != i) return false;
    }
    return true;
}

bool Options::save() {
    unsaved = false;
    auto path = save_file_path();
    if(!path) {
        return false;
    }

    S_INFO("Saving data to: {0}", path.value());

    std::string json = "{";
    json += _F("\"name\": \"{0}\", ").format(smlt::network::json_escape(player_name.encode()));
    json += _F("\"auth_token\": \"{0}\", ").format(smlt::network::json_escape(auth_token));
    json += _F("\"game_length\": {0}, ").format(game_length_in_seconds);
    json += _F("\"use_https\": {0}, ").format(use_https ? "true" : "false");
    json += _F("\"deadzone\": {0}, ").format(dead_zone);
    json += _F("\"difficulty\": {0}, ").format(difficulty);
    json += _F("\"widescreen\": {0}, ").format(widescreen ? "true" : "false");
    json += _F("\"fullscreen\": {0}, ").format(fullscreen ? "true" : "false");
    json += _F("\"resolution\": \"{0}\", ").format(smlt::network::json_escape(resolution));
    json += _F("\"special_stage_unlocked\": {0}, ").format(special_stage_unlocked ? "true" : "false");
    json += _F("\"rumble\": {0}, ").format(rumble_enabled ? "true" : "false");
    json += _F("\"sixty_hz\": {0}, ").format(sixty_hz ? "true" : "false");
    json += _F("\"upnp_enabled\": {0}, ").format(upnp_enabled ? "true" : "false");   /* DC99: a comma was missing before this one */
    json += _F("\"camera\": {0}, ").format(camera);
    json += _F("\"online_feel\": {0}, ").format(online_feel);
    json += _F("\"name_chosen\": {0}, ").format(name_chosen ? "true" : "false");
    json += _F("\"rc\": {0}, ").format(rc ? "true" : "false");
    json += _F("\"buttons\": \"{0}\", ").format(buttons);
    json += _F("\"language\": \"{0}\"").format(smlt::network::json_escape(language));
    json += "}";

#ifdef __DREAMCAST__
    auto icon_data = smlt::get_app()->shared_assets->find_binary("vmu-vicon");
    auto palette = smlt::get_app()->shared_assets->find_binary("vmu-vpal");

    std::vector<unsigned char> data(json.begin(), json.end());

    S_INFO("Data length is: {0}", data.size());
    S_INFO("Saving: {0}", json);

    vmu_pkg_t pkg;
    strcpy(pkg.desc_short, "Driving Strikers");
    strcpy(pkg.desc_long, "Driving Strikers Save File");
    strcpy(pkg.app_id, "DRIVINGSTRIKERS");
    pkg.icon_cnt = 1;
    pkg.icon_data = const_cast<uint8_t*>(icon_data->data());  // new KOS: non-const
    std::memcpy(pkg.icon_pal, palette->data(), 16 * sizeof(uint16_t));
    pkg.icon_anim_speed = 0;
    pkg.eyecatch_type = VMUPKG_EC_NONE;
    pkg.data_len = data.size();
    pkg.data = (const unsigned char*) &data[0];

    S_INFO("Building package...");

    uint8_t* pkg_out;
    int pkg_size;
    vmu_pkg_build(&pkg, &pkg_out, &pkg_size);

    S_INFO("Package built. Size is: {0}", pkg_size);

    std::string p = path.value();
    const char* cp = p.c_str();

    S_INFO("Writing {0} bytes to VMU at {1}", pkg_size, p);

    fs_unlink(cp);
    file_t f = fs_open(cp, O_WRONLY | O_META);
    if(f != FILEHND_INVALID) {   /* DC99: a failed open is -1, which counted as success */
        if(fs_write(f, (const char*) pkg_out, pkg_size) < 0) {
            S_ERROR("Couldn't write VMU file");
        } else {
            S_INFO("File written");
        }
        fs_close(f);
        free(pkg_out);
    } else {
        S_ERROR("Couldn't write to VMU at {0}", p);
    }
#else
    bool read_blocked = smlt::get_app()->vfs->read_blocking_enabled();
    if(read_blocked) {
        smlt::get_app()->vfs->disable_read_blocking();
    }

    kfs::make_dirs(kfs::path::dir_name(path.value()));

    std::ofstream fileout(path.value());
    if(fileout) {
        fileout.write(json.c_str(), json.size());
    }

    if(read_blocked) {
        smlt::get_app()->vfs->enable_read_blocking();
    }
#endif

    return true;
}

#ifdef __DREAMCAST__
static void apply_video_mode(Options* opts) {
    int region = flashrom_get_region();
    int cable = vid_check_cable();
    if(region == FLASHROM_REGION_EUROPE && cable != CT_VGA) {
        /* If we're PAL + !VGA and we're supposed to be at 60hz, then switch now */
        if(opts->sixty_hz && ((vid_mode->flags & VID_PAL) == VID_PAL)) {
            vid_set_mode(DM_640x480_NTSC_IL, PM_RGB565);
        } else if(!opts->sixty_hz && !(vid_mode->flags & VID_PAL)) {
            vid_set_mode(DM_640x480_PAL_IL, PM_RGB565);
        }
    }
}
#endif

bool Options::reload(bool force) {
    auto path = save_file_path();

    if(!path) {
        return false;
    }

#ifdef __DREAMCAST__
    /* DC99: reading a VMU takes a good part of a second and the game stands still
     * meanwhile. The menus did it every time they opened, for what is already in memory */
    static std::string loaded_from;
    if(!force && loaded_from == path.value()) {
        apply_video_mode(this);
        return true;
    }
    loaded_from.clear();
#endif


#ifdef __DREAMCAST__
    std::string json_data;
    /* DC99: newer KOS hides the VMU header unless asked not to (O_META). Without this, settings
     * were written but could never be read back */
    file_t f = fs_open(path->c_str(), O_RDONLY | O_META);
    if(f != FILEHND_INVALID) {
        int total = fs_total(f);
        if(total != -1) {
            std::vector<uint8_t> data(fs_total(f));
            fs_read(f, &data[0], total);

            vmu_pkg_t pkg;
            if(vmu_pkg_parse(&data[0], data.size(), &pkg) != 0) {
                S_ERROR("Error reading VMU");
                fs_close(f);
                return false;
            }

            json_data = std::string((const char*) pkg.data, pkg.data_len);
            S_INFO("Read JSON: {0}", json_data);
            fs_close(f);
        } else {
            S_INFO("VMU file total size returned -1");
            fs_close(f);
            return false;
        }
    } else {
        S_INFO("Couldn't open VMU file");
        return false;
    }
    auto json = smlt::json_parse(json_data);
#else
    auto app = smlt::get_app();

    bool read_blocked = app && app->vfs->read_blocking_enabled();
    if(read_blocked) {
       app->vfs->disable_read_blocking();
    }

    if(!app || !app->vfs->locate_file(path.value())) {
        S_INFO("Options file did not exist");
        return false;
    }

    auto data = smlt::get_app()->vfs->read_file(path.value());
    if(!data) {
        S_INFO("Options file couldn't be read");
        return false;
    }

    auto json = smlt::json_read(data);

    if(read_blocked) {
        smlt::get_app()->vfs->enable_read_blocking();
    }
#endif

    /* FIXME: Sanitize! People could change this and do weird things! */

    auto opts = get_options();
    if(json->has_key("name")) {
        opts->player_name = json["name"]->to_str().value_or(generate_player_name());
    }

    if(json->has_key("auth_token")) {
        S_INFO("Detected authentication token in save file");
        opts->auth_token = json["auth_token"]->to_str().value_or("");
    }

    if(json->has_key("game_length")) {
        opts->game_length_in_seconds = json["game_length"]->to_int().value_or(3 * 60);
    }

    if(json->has_key("use_https")) {
        opts->use_https = json["use_https"]->to_bool().value_or(true);
    }

    if(json->has_key("deadzone")) {
        opts->dead_zone = json["deadzone"]->to_float().value_or(0.3f);
        auto app = smlt::get_app();
        if(app && app->window.get()) {
            update_controller_deadzones(app->window->input, opts->dead_zone);
        }
    }

    if(json->has_key("widescreen")) {
        opts->widescreen = json["widescreen"]->to_bool().value_or(false);
    }

    if(json->has_key("fullscreen")) {
        opts->fullscreen = json["fullscreen"]->to_bool().value_or(true);
    }

    if(json->has_key("resolution")) {
        opts->resolution = json["resolution"]->to_str().value_or("auto");
    }

    if(json->has_key("special_stage_unlocked")) {
        opts->special_stage_unlocked = json["special_stage_unlocked"]->to_bool().value_or(false);
    }

    if(json->has_key("rumble")) {
        opts->rumble_enabled = json["rumble"]->to_bool().value_or(true);
    }

    if (json->has_key("upnp_enabled")) {
        opts->upnp_enabled = json["upnp_enabled"]->to_bool().value_or(true);
    }

    if (json->has_key("sixty_hz")) {
        opts->sixty_hz = json["sixty_hz"]->to_bool().value_or(false);
    }

    if(json->has_key("language")) {
        opts->language = json["language"]->to_str().value_or("");
    }

    if(json->has_key("online_feel")) {
        opts->online_feel = std::min(2, std::max(0, int(json["online_feel"]->to_int().value_or(1))));
    }

    if(json->has_key("rc")) {
        opts->rc = json["rc"]->to_bool().value_or(false);
    }

    if(json->has_key("buttons")) {
        opts->buttons = json["buttons"]->to_str().value_or("");
        if(!good_buttons(opts->buttons)) opts->buttons = DEFAULT_BUTTONS;
        auto app = smlt::get_app();
        if(app && app->window.get()) apply_button_map(app->window->input, opts->buttons);
    }

    if(json->has_key("name_chosen")) {
        opts->name_chosen = json["name_chosen"]->to_bool().value_or(false);
    }

    if(json->has_key("camera")) {
        opts->camera = std::max(0, int(json["camera"]->to_int().value_or(0)));
    }

    if(json->has_key("difficulty")) {
        opts->difficulty = smlt::clamp(json["difficulty"]->to_int().value_or(0), 0, 2);
    }

#ifdef __DREAMCAST__
    loaded_from = path.value();
    apply_video_mode(opts);
#endif

    return true;
}
