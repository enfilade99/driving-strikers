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

class MenuScene:
    public smlt::Scene<MenuScene>,
    public Menu<MenuScene> {
public:
    // Boilerplate
    MenuScene(smlt::Window* window):
        smlt::Scene<MenuScene>(window),
        Menu(this) {}

    void load() override;
    void update(float dt) override;
    void activate() override;
    void unload() override;

private:
    smlt::TexturePtr selector_tex_;
    smlt::TexturePtr quick_match_tex_;
    smlt::TexturePtr credits_tex_;
    smlt::TexturePtr mode_select_tex_;

    smlt::ui::Label* title_ = nullptr;
    std::vector<smlt::ui::Button*> buttons_;

    smlt::ui::Button* focused_ = nullptr;

    smlt::ui::Image* selector_ = nullptr;

    smlt::ui::Image* box_quick_match_ = nullptr;
    smlt::ui::Image* box_credits_ = nullptr;
    smlt::ui::Image* box_mode_select_ = nullptr;


    void new_game();
    void options();
    void credits();

    void online();
    void network();
    void league();
    void world_cup();

    void focus_button(smlt::ui::Button* button);
    void blur_button(smlt::ui::Button* button);

    void quit();

    smlt::SoundPtr sfx_confirm_;
    smlt::PlayingSoundID sfx_confirm_sound_;

    smlt::SoundPtr sfx_navigate_;
    smlt::PlayingSoundID sfx_navigate_sound_;

    smlt::ui::Frame* button_frame_ = nullptr;
    smlt::ui::Button* push_button(const unicode& text, const std::string &image, const std::function<void ()> &clicked);

    int widest_button_size_ = 0;

    float time_inactive_ = 0.0f;
};
