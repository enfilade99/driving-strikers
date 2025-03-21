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

#include <cstdint>
#include <string>
#include <vector>
#include <simulant/simulant.h>
#include <simulant/utils/limited_string.h>

struct Stadium {
    unicode name;
    smlt::Colour font_colour = smlt::Colour::WHITE;
    uint8_t cdrom_track = 0;
    std::string ogg_track = "assets/audio/music/Menu - by George Ryan.ogg";
    smlt::LimitedString<3> code;

    bool operator==(const Stadium& s) const {
        return code == s.code;
    }
};

std::vector<Stadium> load_stadiums(bool force_include_xmas=false, bool include_bonus=false);
void activate_holiday_stadium();
