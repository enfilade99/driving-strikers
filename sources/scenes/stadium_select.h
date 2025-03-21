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

class StadiumSelect:
    public smlt::Scene<StadiumSelect>,
    public GameConfigHolder,
    public Menu<StadiumSelect> {
public:
    StadiumSelect(smlt::Window* window):
        smlt::Scene<StadiumSelect>(window),
        Menu(this) {}

    void load() override;
    void unload() override {}

    void update(float dt) override;

private:
    void select();
    void ready();
    void back_up();

    smlt::ui::Label* header_ = nullptr;

    smlt::StagePtr stage_;
    smlt::CameraPtr persp_camera_;
    smlt::PipelinePtr persp_pipeline_;

    std::vector<Stadium> stadiums_;

    uint16_t selected_stadium_ = 0;

    smlt::ActorPtr carousel_;
    smlt::Quaternion target_rotation_;

    smlt::ui::Image* left_chevron_ = nullptr;
    smlt::ui::Image* right_chevron_ = nullptr;

    smlt::ActorPtr generate_carousel(float ratio = 1.0f, float y_shift = 0.0f, const std::vector<Stadium>& exclude={});
    int32_t carousel_selection_ = 0;
    std::vector<Stadium> carousel_stadiums_;

    smlt::Promise<void> next_;
    smlt::ui::Widget* selected_widget_ = nullptr;
    float flash_ = 0.0f;
    int flash_direction_ = 1;
    std::unordered_map<std::string, smlt::ui::Widget*> stadium_widgets_;
};
