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

#include <memory>
#include <simulant/simulant.h>
#include "base/menu.h"
#include "base/game_config_holder.h"

class LoadingScene:
    public smlt::Scene<LoadingScene>,
    public Menu<LoadingScene>,
    public GameConfigHolder {

public:
    friend class Menu<LoadingScene>;

    // Boilerplate
    LoadingScene(smlt::Window* window):
        smlt::Scene<LoadingScene>(window),
        Menu(this) {}

    void load() override;
    void update(float dt) override;
    void activate() override;
    void deactivate() override;

private:
    smlt::Promise<void> promise_;

    smlt::ui::Label* label_ = nullptr;
    smlt::ui::Label* tip_ = nullptr;

    int dots_ = 0;
    float dot_timer_ = 0.0f;
};
