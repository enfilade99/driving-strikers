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

class TitleScene:
    public smlt::Scene<TitleScene>,
    public Menu<TitleScene> {

public:
    // Boilerplate
    TitleScene(smlt::Window* window):
        smlt::Scene<TitleScene>(window),
        Menu(this) {}

    void activate() override;
    void load() override;
    void unload() override;
    void update(float dt) override;

private:
    smlt::ui::Label* press_start_ = nullptr;
    smlt::ui::Label* underlay_ = nullptr;
    smlt::ui::Label* online_ = nullptr;   /* DC99 */

    float alpha_ = 1.0f;
    float alpha2_ = 1.0f;
    float timer_ = 0.0f;

    smlt::SoundPtr sfx_confirm_;
    smlt::PlayingSoundID sfx_confirm_sound_;

    smlt::SoundPtr sfx_navigate_;
    smlt::PlayingSoundID sfx_navigate_sound_;

    bool ready_ = false;

    enum Button {
        BUTTON_UP,
        BUTTON_DOWN,
        BUTTON_LEFT,
        BUTTON_RIGHT
    };

    std::deque<Button> cheat_code_;

    void enable_level_select();
    void next_level();
    void prev_level();

    bool level_select_enabled_ = false;

    int selected_level_ = 0;
    smlt::ui::Label* level_ = nullptr;
    smlt::SoundPtr chime_;

    float time_till_auto_mode_ = 30.0f;
    void start_auto_mode();

    smlt::Promise<void> next_;

    bool touching_ = false;
    void on_mouse_down(const smlt::MouseEvent& e) override;
    void on_mouse_up(const smlt::MouseEvent& e) override;
};
