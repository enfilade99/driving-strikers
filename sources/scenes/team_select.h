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

#include <vector>
#include <simulant/simulant.h>
#include "../behaviours/car.h"
#include "base/game_config_holder.h"
#include "base/menu.h"

class TeamSelect:
    public smlt::Scene<TeamSelect>,
    public GameConfigHolder,
    public Menu<TeamSelect> {
public:
    TeamSelect(smlt::Window* window):
        smlt::Scene<TeamSelect>(window),
        Menu(this) {}

    void load() override;
    void unload() override;

    void update(float dt) override;

private:
    void select();
    void ready();
    void back_up();

    smlt::StagePtr stage_;
    smlt::CameraPtr persp_camera_;
    smlt::PipelinePtr persp_pipeline_;

    smlt::TexturePtr qtex_;
    smlt::ui::Image* lhs_ = nullptr;
    smlt::ui::Image* rhs_ = nullptr;

    std::vector<Club> clubs_;

    Team current_choice_ = TEAM_A;
    uint16_t selected_club_[TEAM_MAX] = {0, 0};

    smlt::ActorPtr carousel_;
    smlt::Quaternion target_rotation_;

    smlt::ui::Image* left_chevron_ = nullptr;
    smlt::ui::Image* right_chevron_ = nullptr;

    smlt::ActorPtr generate_carousel(float ratio = 1.0f, float y_shift = 0.0f, const std::vector<Club> &exclude={});
    int32_t carousel_selection_ = 0;
    std::vector<Club> carousel_clubs_;

    smlt::Promise<void> next_;

    bool freeze_input_ = false;
    smlt::ui::Widget* selected_widget_ = nullptr;
    float flash_ = 0.0f;
    int flash_direction_ = 1;
    float countdown_to_next_team_ = 0.0f;

    std::map<std::string, smlt::ui::Widget*> club_widgets_;

};
