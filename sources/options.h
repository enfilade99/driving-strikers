/*
 * Copyright (C) 2025 Reality Jump and LD2K
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <string>
#include <simulant/simulant.h>

struct Options {
    unicode player_name;  /* Selected player name */    
    uint16_t game_length_in_seconds = 3 * 60;
    std::string control_mode = "ABSOLUTE";

    std::string auth_token;  /* Auth token for online play */
    bool use_https = true;
    bool rumble_enabled = true;
    bool special_stage_unlocked = false;
    bool upnp_enabled = true;

    /* Video mode */
    bool fullscreen = true;
    std::string resolution = "auto";
    bool widescreen = false;
    bool sixty_hz = false;

    /* Controllers */
#ifdef __DREAMCAST__
    /* Dreamcast controllers are notoriously good at not having drift due to their
     * magnetic design, so we can afford to go low by default (and with the DC limit precision we need it) */
    float dead_zone = 0.1f;
#else
    /* We play it safe here, it's not ideal though! */
    float dead_zone = 0.3f;
#endif

    /* Unpersisted */
    unicode username;  /* Username from the matchmaker */
    std::string domain;                /* DC99: address of the lobby server in use */
    std::vector<std::string> servers;  /* DC99: the ones to choose from, see networking/dc99_online.h */


    bool save();

    /* Reload the config file, returning false if it doesn't exist
     * or couldn't be loaded */
    bool reload(bool force=false);

#ifdef __DREAMCAST__
    std::string vmu_path;
#endif

    smlt::optional<std::string> save_file_path() const;

    std::string protocol() const {
        return "http";   /* DC99: the lobby is plain HTTP; nothing secret goes over it and it is much faster on a modem */
    }

    int difficulty = 0;

    /* DC99: how close the camera sits, as an index into the list in behaviours/camera.cpp.
     * Changed in the pause menu; written to the VMU later, so the match doesn't stop for it */
    int camera = 0;
    int online_guess = 0;       /* DC99 test, not saved. 0 guess everything, 1 only our own car, 2 nothing */
    int online_feel = 1;        /* 0 smooth, 1 normal, 2 direct: how fast corrections from the server are worked in */
    bool name_chosen = false;   /* so going online asks for a name only once */
    bool rc = false;            /* steering: false = the stick points where to go, true = like an RC car */
    static constexpr const char* DEFAULT_BUTTONS = "ABRL";
    std::string buttons = DEFAULT_BUTTONS;   /* for jump, boost, gas (second boost when not RC) and reverse */
    static bool good_buttons(const std::string& b);
    std::string language;   /* chosen on the flags screen; that screen is skipped once this is known */
    bool unsaved = false;
    void save_if_needed() { if(unsaved) save(); }
};


Options* get_options();

static inline std::string truncate_and_encode(const unicode& in, std::size_t bytes) {
    unicode tmp = in;
    while(tmp.encode().size() > bytes) {
        tmp.pop_back();
    }

    return tmp.encode();
}
