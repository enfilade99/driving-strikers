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

struct Club {
    smlt::LimitedString<32> name = "";
    smlt::LimitedString<3> initials = "";

    uint16_t skill = 1;  // 1 - 10
    uint16_t points = 0;

    smlt::Colour primary_colour;
    smlt::Colour text_colour;
    smlt::Path shield_image;
    smlt::Path logo_image;

    std::string skin_suffix = "";

    Club& operator=(const Club& c) = default;

    bool operator==(const Club& rhs) const {
        return name == rhs.name;  // Meh, probably good enough
    }

    bool operator!=(const Club& rhs) const {
        return !(*this == rhs);
    }
};

std::vector<Club> load_clubs();
