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

#include "config.h"
#include "../networking/network_manager.h"

static GameConfig config_;
static bool has_config_ = false;

bool two_car_mode_enabled = false;
bool short_matches_enabled = false;

GameConfig* get_config() {
    return &config_;
}

bool has_config() {
    return has_config_;
}

void set_config(const GameConfig& cfg) {
    has_config_ = true;
    config_ = cfg;
}

void reset_config() {
    has_config_ = false;
    config_ = GameConfig();
}


