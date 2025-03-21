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

#include <simulant/simulant.h>

#include "base/menu.h"
#include "base/game_config_holder.h"

class GameConfig;

class LeagueResult:
    public smlt::Scene<LeagueResult>,
    public Menu<LeagueResult>,
    public GameConfigHolder {

public:
    friend class Menu<LeagueResult>;

    LeagueResult(smlt::Window* window):
        smlt::Scene<LeagueResult>(window),
        Menu<LeagueResult>(this) {}

    void load() override;
    void update(float dt) override;
    void unload() override;

private:
    void build_widgets();

    int result_ = 0;
    smlt::ui::Label* title_ = nullptr;
    smlt::ui::Label* subtitle_ = nullptr;

    struct Firework {
        float time_till_next = 0.0f;
        smlt::ParticleSystemPtr ps;
    };

    std::vector<Firework> ps_;

    smlt::CameraPtr persp_camera_;
    smlt::StagePtr persp_stage_;
    smlt::PipelinePtr persp_pipeline_;
    smlt::ParticleScriptPtr scr_[3];
    smlt::RandomGenerator rgen_;

    int calculate_position(GameConfig* config);
};
