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

#include "clubs.h"

#define with(T, ...)\
    ([&]{ T ${}; __VA_ARGS__; return $; }())

static inline smlt::Colour contrast(const smlt::Colour& c) {
    auto light = (0.299f * c.r + 0.587f * c.g + 0.114f * c.b) > 0.72f;

    // Return black for bright colors, white for dark colors
    return light ? smlt::Colour::BLACK : smlt::Colour::WHITE;
}

std::vector<Club> load_clubs() {
    std::vector<Club> clubs;

    auto GREEN = smlt::Colour::from_bytes(122, 200, 122, 255);
    auto PINK = smlt::Colour::from_bytes(255, 195, 255, 255);
    auto YELLOW = smlt::Colour::from_bytes(255, 218, 44, 255);
    auto ORANGE = smlt::Colour(1.0f, 0.5f, 0.0f, 1.0f);

#if defined(__DREAMCAST__) || defined(DC99_SERVER)
    std::string ext = ".dtex";
#else
    std::string ext = ".png";
#endif

    clubs.push_back(
        with(Club,
            $.name = "Frozen Thunder",
            $.skill = 5,
            $.initials = "FZT",
            $.primary_colour = smlt::Colour::WHITE,
            $.text_colour = contrast(smlt::Colour::WHITE),
            $.shield_image = _F("assets/ui/frozen_thunder_shield{0}").format(ext),
            $.logo_image = _F("assets/ui/logo_frozen_thunder_512{0}").format(ext),
            $.skin_suffix = ""
        )
    );

    clubs.push_back(
        with(Club,
            $.name = "Flaming Wheels",
            $.skill = 3,
            $.initials = "FLW",
            $.primary_colour = smlt::Colour::RED,
            $.text_colour = contrast(smlt::Colour::RED),
            $.shield_image = _F("assets/ui/flaming_wheels_shield{0}").format(ext),
            $.logo_image = _F("assets/ui/logo_flaming_wheels_512{0}").format(ext),
            $.skin_suffix = "-red"
        )
    );

#if !IS_DEMO_MODE
    clubs.push_back(
        with(Club,
            $.name = "Steel Rebels",
            $.skill = 3,
            $.initials = "STR",
            $.primary_colour = smlt::Colour::GREY,
            $.text_colour = contrast(smlt::Colour::GREY),
            $.shield_image = _F("assets/ui/steel_rebels_shield{0}").format(ext),
            $.logo_image = _F("assets/ui/logo_steel_rebels_512{0}").format(ext),
            $.skin_suffix = "-grey"
        )
    );

    clubs.push_back(
        with(Club,
            $.name = "Lucky Vixens",
            $.skill = 6,
            $.initials = "LVX",
            $.primary_colour = PINK,
            $.text_colour = contrast(PINK),
            $.shield_image = _F("assets/ui/lucky_vixens_shield{0}").format(ext),
            $.logo_image = _F("assets/ui/logo_vixens_512{0}").format(ext),
            $.skin_suffix = "-pink"
        )
    );

    clubs.push_back(
        with(Club,
            $.name = "Electric Squad",
            $.skill = 8,
            $.initials = "ESQ",
            $.primary_colour = YELLOW,
            $.text_colour = contrast(YELLOW),
            $.shield_image = _F("assets/ui/electric_squad_shield{0}").format(ext),
            $.logo_image = _F("assets/ui/logo_electric_squad_512{0}").format(ext),
            $.skin_suffix = "-yellow"
        )
    );

    clubs.push_back(
        with(Club,
            $.name = "Cruel Fuel",
            $.skill = 9,
            $.initials = "CRF",
            $.primary_colour = smlt::Colour::BLACK,
            $.text_colour = contrast(smlt::Colour::BLACK),
            $.shield_image = _F("assets/ui/cruel_fuel_shield{0}").format(ext),
            $.logo_image = _F("assets/ui/logo_cruel_fuel_512{0}").format(ext),
            $.skin_suffix = "-black"
        )
    );

    clubs.push_back(
        with(Club,
            $.name = "Venomous Rhinos",
            $.skill = 7,
            $.initials = "VNR",
            $.primary_colour = GREEN,
            $.text_colour = contrast(GREEN),
            $.shield_image = _F("assets/ui/venomous_rhinos_shield{0}").format(ext),
            $.logo_image = _F("assets/ui/logo_rhinos_512{0}").format(ext),
            $.skin_suffix = "-green"
        )
    );

    clubs.push_back(
        with(Club,
            $.name = "Skilled Allstars",
            $.skill = 10,
            $.initials = "SKA",
            $.primary_colour = ORANGE,
            $.text_colour = contrast(ORANGE),
            $.shield_image = _F("assets/ui/skilled_allstars_shield{0}").format(ext),
            $.logo_image = _F("assets/ui/logo_allstars_512{0}").format(ext),
            $.skin_suffix = "-orange"
        )
    );
#endif

    return clubs;
}
