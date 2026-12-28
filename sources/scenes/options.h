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

#include <deque>
#include <simulant/simulant.h>
#include "base/menu.h"

class OptionsScene:
    public smlt::Scene<OptionsScene>,
    public Menu<OptionsScene> {

public:
    // Boilerplate
    OptionsScene(smlt::Window* window):
        smlt::Scene<OptionsScene>(window),
        Menu(this) {}

    void load() override;
    void activate() override;
    void update(float dt) override;

private:
    void update_bba_options();
    void build_widgets();
    void on_change();
    void push_chooser(smlt::ui::Frame** row, const unicode& lbl, const unicode& def);
    void push_slider(smlt::ui::Frame **row, const unicode &lbl, const float &def, const float& min = 0.0f, const float& max = 1.0f, bool show_label = true);
    bool save();
    void change_video_mode(bool sixty);
    void back_up();

    uint16_t y_scroll_ = 0;

    smlt::ui::Label* title_ = nullptr;
    smlt::ui::Frame* main_frame_ = nullptr;

    smlt::ui::Frame* name_chooser_ = nullptr;
    smlt::ui::Frame* difficulty_chooser_ = nullptr;
    smlt::ui::Frame* control_chooser_ = nullptr;
    smlt::ui::Frame* button_choosers_[4] = {nullptr, nullptr, nullptr, nullptr};   /* DC99 */
    void name_gas_row();
    smlt::ui::Frame* deadzone_chooser_ = nullptr;
    smlt::ui::Frame* game_length_chooser_ = nullptr;
    smlt::ui::Frame* rumble_chooser_ = nullptr;
    smlt::ui::Frame* hz_chooser_ = nullptr;

    smlt::ui::Frame* bba_method_ = nullptr;
    smlt::ui::Frame* bba_ip_ = nullptr;
    smlt::ui::Frame* bba_subnet_ = nullptr;
    smlt::ui::Frame* bba_gateway_ = nullptr;
    smlt::ui::Frame* bba_dns_ = nullptr;

    smlt::ui::Frame* mode_fullscreen_ = nullptr;
    smlt::ui::Frame* mode_resolution_ = nullptr;
    smlt::ui::Frame* mode_aspect_chooser_ = nullptr;

    smlt::ui::Frame* https_chooser_ = nullptr;
    smlt::ui::Frame *upnp_chooser_ = nullptr;

    smlt::ui::Keyboard* keyboard_ = nullptr;
    smlt::ui::Keyboard* ip_keyboard_ = nullptr;

    smlt::TexturePtr selector_;

    smlt::ui::Label* version_ = nullptr;

    float actions_disabled_ = 0.0f;

    smlt::SoundPtr sfx_confirm_;
    smlt::PlayingSoundID sfx_confirm_sound_;

    smlt::SoundPtr sfx_navigate_;
    smlt::PlayingSoundID sfx_navigate_sound_;
};
