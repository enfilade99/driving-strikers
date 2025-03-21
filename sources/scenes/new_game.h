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
#include "../behaviours/car.h"
#include "base/game_config_holder.h"
#include "base/menu.h"
#include "../misc/ads.h"

class NewGameScene:
    public smlt::Scene<NewGameScene>,
    public GameConfigHolder,
    public Menu<NewGameScene> {
public:
    // Boilerplate
    NewGameScene(smlt::Window* window):
        smlt::Scene<NewGameScene>(window),
        Menu(this) {}

    void load() override;
    void update(float dt) override;
    void activate() override;

    static void preload_ad();

private:
    smlt::ui::Label* title_;

    smlt::TexturePtr team_a_shield_ = nullptr;
    smlt::TexturePtr team_b_shield_ = nullptr;
    smlt::TexturePtr cpu_ = nullptr;

    int8_t controller_positions_[4] = {0, 0, 0, 0};

    int8_t team_a_count_ = 0;
    int8_t team_b_count_ = 0;

    smlt::SoundPtr sfx_navigate_;
    smlt::PlayingSoundID sfx_navigate_sound_;

    bool can_start_game() const;

    float Y_button_timer_ = 0.0f;
    bool cheat_mode_enabled_ = false;

    float time_till_start_game_ = 0.0f;

    struct PlayerChooser {
        smlt::ui::Label* title = nullptr;
        smlt::ui::Frame* frame = nullptr;
        smlt::ui::Image* image = nullptr;
        smlt::ui::Image* chevron_left = nullptr;
        smlt::ui::Image* chevron_right = nullptr;
        smlt::ui::Label* label = nullptr;
        smlt::ui::Button* ready = nullptr;
        bool is_ready = false;
        bool is_playing = false;
        smlt::GameControllerID controller_id = smlt::GameControllerID(-1);
    };

    PlayerChooser choosers_[4];
    std::set<smlt::GameControllerID> known_controllers_;

    int chooser_count() const {
        return std::max(1, (int)known_controllers_.size());
    }

    void update_choosers();
    void build_chooser(PlayerChooser* chooser, int human_players, int index, int position);
    void destroy_chooser(PlayerChooser* chooser);
    void chooser_select(PlayerChooser* chooser, int position);
    void set_playing(PlayerChooser* chooser, bool value);
    void set_opacity(PlayerChooser* chooser, float opacity);
    void update_game_configs();

    void kick_off();

    static InterstitialAdPtr ad_;

    float time_since_controller_refresh_ = 0.0f;
};
