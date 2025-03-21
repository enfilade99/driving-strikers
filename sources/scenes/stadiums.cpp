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

#include <ctime>

#include "cd_tracks.h"
#include "stadiums.h"
#include "../constants.h"

#define with(T, ...)\
    ([&]{ T ${}; __VA_ARGS__; return $; }())


#if IS_HOLIDAY_MODE
static bool enable_holiday_stadium = true;
#else
static bool enable_holiday_stadium = false;
#endif

void activate_holiday_stadium() {
    enable_holiday_stadium = true;
}

bool holiday_stadium_enabled() {
    return enable_holiday_stadium;
}

std::vector<Stadium> load_stadiums(bool force_include_xmas, bool include_bonus) {
    std::vector<Stadium> stadiums;

#if !IS_DEMO_MODE
    time_t s;
    struct tm* current_time;
    s = time(NULL);
    current_time = localtime(&s);

    /* If it's not demo mode, we push back the holiday
     * stadium only if it's currently December */
    if(current_time->tm_mon == 11) {
        enable_holiday_stadium = true;
    }
#endif

#if !IS_HOLIDAY_MODE
    stadiums.push_back(
        with(Stadium,
            $.name = "Blue Sky Beach",
            //$.font_colour = smlt::Colour::from_bytes(75, 123, 255, 255);
            $.cdrom_track = CD_BEACH,
            $.ogg_track = "assets/audio/music/3.beach.ogg",
            $.code = "BSB"
        )
    );
#endif

    /* Only push back other stadiums in the full version */
#if !IS_DEMO_MODE
    stadiums.push_back(
        with(Stadium,
            $.name = "Red Hot Rocks",
            $.cdrom_track = CD_LAVA,
            $.ogg_track = "assets/audio/music/4.lava.ogg",
            $.code = "RHR"
        )
    );

    stadiums.push_back(
        with(Stadium,
            $.name = "Cobblestone Castle",
            $.cdrom_track = CD_CASTLE,
            $.ogg_track = "assets/audio/music/2.castle.ogg",
            $.code = "CSC"
        )
    );

    stadiums.push_back(
        with(Stadium,
            $.name = "Moon Light City",
            $.cdrom_track = CD_URBAN,
            $.ogg_track = "assets/audio/music/5.urban.ogg",
            $.code = "MLC"
        )
    );

    if(include_bonus) {
        stadiums.push_back(
            with(Stadium,
                 $.name = "Sky High Hoops",
                 $.cdrom_track = CD_THEME,
                 $.ogg_track = "assets/audio/music/7.theme.ogg",
                 $.code = "SHH"
            )
        );
    }
#endif

    /* Finally add the Xmas stadium conditionally */
    if(enable_holiday_stadium || force_include_xmas) {
        stadiums.push_back(
            with(Stadium,
                $.name = "Lapland Village",
                $.cdrom_track = CD_HOLIDAY,
                $.ogg_track = "assets/audio/music/8.holiday.ogg",
                $.code = "LLV"
            )
        );
    }

    return stadiums;
}
