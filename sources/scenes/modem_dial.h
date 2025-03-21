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
#include "base/netconnect.h"

#include "../networking/network_manager.h"

class ModemDialScene:
    public smlt::Scene<ModemDialScene>,
    public Menu<ModemDialScene>,
    public NetConnect {

public:
    friend class Menu<ModemDialScene>;

    // Boilerplate
    ModemDialScene(smlt::Window* window):
        smlt::Scene<ModemDialScene>(window),
        Menu(this) {}

    void load() override;
    void activate() override;
    void update(float dt) override;
    void unload() override;

private:
    bool connection_failed_ = false;
    smlt::Promise<bool> connection_succeeded_;
    smlt::ui::Label* title_ = nullptr;
    smlt::ui::Label* status_ = nullptr;

    std::string target_scene_;

    void build_menu_widgets();

    smlt::StagePtr stage_;
    smlt::CameraPtr ball_camera_;
    smlt::PipelinePtr ball_pipeline_;
    smlt::MeshPtr ball_;
    smlt::ActorPtr ball_actor_;

    smlt::LightPtr circle_light_;

    float time_since_activated_ = 0.0f;
};
