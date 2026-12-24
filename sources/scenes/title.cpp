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

#include "title.h"
#include "../constants.h"
#include "../voice.h"
#include "../networking/dc99_online.h"
#include "stadiums.h"
#include "clubs.h"
#include "config.h"
#include "game.h"
#include "../misc/ads.h"

extern bool SHOW_DIRECT_IP;

void TitleScene::load() {
    initialize_menu("Background[Title]");
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    unicode message = _T("PRESS START");
    ready_ = true;

    if(touch_mode_enabled()) {
        // Assume touch screen
        message = _T("TAP TO START");
    }

    underlay_ = overlay_->ui->new_widget_as_label("");
    underlay_->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.35f));
    underlay_->set_anchor_point(0.5f, 0.5f);
    underlay_->resize(window->width(), 64 * ui_scale());
    underlay_->move_to(window->width() / 2, 80 * ui_scale());

    /* PRESS START */
    press_start_ = overlay_->ui->new_widget_as_label(message);
    press_start_->set_font("Kanit", 50 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    press_start_->set_anchor_point(0.5f, 0.5f);
    press_start_->move_to(window->width() / 2, 80 * ui_scale());
    press_start_->set_text_colour(smlt::Colour::WHITE);

    chime_ = smlt::get_app()->shared_assets->find_sound("chime");
    sfx_navigate_ = smlt::get_app()->shared_assets->find_sound("SFXNavigate");
    sfx_confirm_ = smlt::get_app()->shared_assets->find_sound("SFXConfirm");

#ifdef __DREAMCAST__
#if !DISABLE_NETWORKING
    start_network();   /* DC99: normally started by the logos already */

    online_ = overlay_->ui->new_widget_as_label("");
    online_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD, smlt::FONT_STYLE_NORMAL);
    online_->set_anchor_point(0.5f, 1.0f);
    online_->move_to(window->width() / 2, window->height() - (28 * ui_scale()));
    online_->set_text_colour(smlt::Colour::WHITE);
    online_->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.35f));
    online_->set_padding(16, 16, 2, 2);
    online_->set_visible(false);
#endif
#endif
}

void TitleScene::activate() {
    initialize_music("", true, false, true);  /* Force the music to play on the title */

    // Inititalize ads once we've got the screen up and running */
    ads_initialize();
}

void TitleScene::unload() {
    background_->destroy();
    overlay_->assets->run_garbage_collection();
}

void TitleScene::enable_level_select() {
    camera_->play_sound(chime_, smlt::AUDIO_REPEAT_NONE, smlt::DISTANCE_MODEL_AMBIENT);

    auto stadiums = load_stadiums(true, true);
    level_select_enabled_ = true;
    selected_level_ = 0;
    level_ = overlay_->ui->new_widget_as_label(stadiums[selected_level_].name);
    level_->set_anchor_point(0.5f, 0.0f);
    level_->move_to(window->width() / 2, 96);
}

void TitleScene::next_level() {
    auto stadiums = load_stadiums(true, true);
    selected_level_ = (selected_level_ + 1) % stadiums.size();
    level_->set_text(stadiums[selected_level_].name);
}

void TitleScene::prev_level() {
    auto stadiums = load_stadiums(true, true);
    selected_level_ = (selected_level_ - 1) % stadiums.size();
    level_->set_text(stadiums[selected_level_].name);
}

void TitleScene::start_auto_mode() {
    /* Kick straight into a quick match */
    auto clubs = load_clubs();
    auto stadiums = load_stadiums(false, false);
    auto rgen = smlt::RandomGenerator();
    GameConfig config;
    config.type = GAME_TYPE_MATCH;
    config.auto_mode = true;
    config.chosen_stadium = stadiums[rgen.int_in_range(0, stadiums.size() - 1)];
    config.first_club = clubs[0];
    config.second_club = clubs[1];
    config.car_count = 4;
    config.car_configs[0].team = TEAM_A;
    config.car_configs[0].game_controller = GAME_CONTROLLER_AI;
    config.car_configs[1].team = TEAM_B;
    config.car_configs[1].game_controller = GAME_CONTROLLER_AI;
    config.car_configs[2].team = TEAM_A;
    config.car_configs[2].game_controller = GAME_CONTROLLER_AI;
    config.car_configs[3].team = TEAM_B;
    config.car_configs[3].game_controller = GAME_CONTROLLER_AI;
    config.length_in_seconds = 60;
    set_config(config);
    transition_activate("loading");
}

void TitleScene::on_mouse_down(const smlt::MouseEvent& e) {
    touching_ = true;
}

void TitleScene::on_mouse_up(const smlt::MouseEvent& e) {
    touching_ = false;
}

void TitleScene::update(float dt) {
    if(!is_active()) {
        return;
    }

    update_transition(dt);

    if(next_.is_initialized()) {
        alpha_ -= dt * 2;
        alpha2_ -= dt * 2;

        if(alpha_ < 0) alpha_ = 0;
        if(alpha2_ < 0) alpha2_ = 0;

        if(press_start_) {
            press_start_->set_opacity(alpha_);
        }

        if(underlay_) {
            underlay_->set_opacity(alpha2_);
        }

        // We're already transferring to the next scene, don't do anything else
        return;
    }

    check_actions();

    time_till_auto_mode_ -= dt;
    if(time_till_auto_mode_ <= 0) {
        start_auto_mode();
        return;
    }

    if(!level_select_enabled_ && ready_ && input->axis_value("Fire1") > 0.1f) {
        if(input->axis_was_pressed("Vertical")) {
            auto v = input->axis_value("Vertical");
            if(v > 0.1f) {
                S_INFO("Cheat code UP");
                cheat_code_.push_back(BUTTON_UP);
            } else  if(v < -0.1f) {
                S_INFO("Cheat code DOWN");
                cheat_code_.push_back(BUTTON_DOWN);
            }
        }

        if(input->axis_was_pressed("Horizontal")) {
            auto v = input->axis_value("Horizontal");
            if(v > 0.1f) {
                S_INFO("Cheat code RIGHT");
                cheat_code_.push_back(BUTTON_RIGHT);
            } else  if(v < -0.1f) {
                S_INFO("Cheat code LEFT");
                cheat_code_.push_back(BUTTON_LEFT);
            }
        }

        while(cheat_code_.size() > 4) {
            cheat_code_.pop_front();
        }

        auto check_cheat_code = [&](const Button* code, std::function<void ()> callback) {
            int i = 0;

            if(cheat_code_.size() != 4) {
                return;
            }

            for(auto& b: cheat_code_) {
                if(b != code[i++]) {
                    return;
                }
            }

            camera_->play_sound(chime_, smlt::AUDIO_REPEAT_NONE, smlt::DISTANCE_MODEL_AMBIENT);
            callback();
            cheat_code_.clear();
        };

        if(cheat_code_.size() == 4) {
            const Button level_select [] = {
                BUTTON_UP, BUTTON_DOWN, BUTTON_LEFT, BUTTON_RIGHT
            };

            const Button fps_bar [] = {
                BUTTON_UP, BUTTON_UP, BUTTON_UP, BUTTON_DOWN
            };

            const Button holiday_mode [] =  {
                BUTTON_UP, BUTTON_DOWN, BUTTON_UP, BUTTON_DOWN
            };

            const Button two_car_mode [] =  {
                BUTTON_LEFT, BUTTON_LEFT, BUTTON_LEFT, BUTTON_LEFT
            };

            const Button short_matches [] =  {
                BUTTON_LEFT, BUTTON_LEFT, BUTTON_RIGHT, BUTTON_RIGHT
            };

            const Button enable_direct_ip [] = {
                BUTTON_LEFT, BUTTON_RIGHT, BUTTON_LEFT, BUTTON_RIGHT
            };

            check_cheat_code(level_select, [&]() {
                activate_holiday_stadium();
                enable_level_select();
            });

            check_cheat_code(fps_bar, [&]() {
                enable_stat_bar();
            });

            check_cheat_code(holiday_mode, [&]() {
                activate_holiday_stadium();
            });

            check_cheat_code(two_car_mode, [&]() {
                two_car_mode_enabled = true;
            });

            check_cheat_code(short_matches, [&]() {
                short_matches_enabled = true;
            });

            check_cheat_code(enable_direct_ip, [&]() {
                SHOW_DIRECT_IP = true;
            });
        }
    }

    if(level_select_enabled_) {
        if(input->axis_was_pressed("Horizontal")) {
            auto v = input->axis_value("Horizontal");
            if(v > 0.1f) {
                next_level();
            } else  if(v < -0.1f) {
                prev_level();
            }
        }
    }

    if(ready_ && (input->axis_was_pressed("Start") || touching_)) {
        sfx_confirm_sound_ = camera_->play_sound(sfx_confirm_);

        if(level_select_enabled_) {
            /* Kick straight into a quick match */
            auto clubs = load_clubs();
            auto stadiums = load_stadiums(true, true);
            GameConfig config;
            config.type = GAME_TYPE_MATCH;
            config.chosen_stadium = stadiums[selected_level_];
            config.first_club = clubs[0];
            config.second_club = clubs[1];
            config.car_count = two_car_mode_enabled ? 2 : 4;
            config.car_configs[0].team = TEAM_A;
            config.car_configs[0].game_controller = GAME_CONTROLLER_PLAYER;
            config.car_configs[1].team = TEAM_B;
            config.car_configs[1].game_controller = GAME_CONTROLLER_AI;
            config.car_configs[2].team = TEAM_A;
            config.car_configs[2].game_controller = GAME_CONTROLLER_AI;
            config.car_configs[3].team = TEAM_B;
            config.car_configs[3].game_controller = GAME_CONTROLLER_AI;
            set_config(config);
            transition_activate("loading");
            return;
        }

        const float duration = 0.35f;
        say("Strikers");

        next_ = smlt::cr_async([=]() {
            smlt::cr_yield_for(smlt::Seconds(duration));

#ifdef __DREAMCAST__
            scenes->activate("vmu_select");
#else
            scenes->activate("menu");
#endif
        });
    }

    /* DC99: who's on, once we know. Nothing at all without a BBA or when the server is down */
    if(online_ && online_info().reachable && !online_->is_visible()) {
        const int n = online_info().players;
        online_->set_text(n ? _F("DC99 ONLINE - {0} PLAYING").format(n) : std::string("DC99 ONLINE"));
        online_->set_visible(true);
    }

    timer_ += dt;

    if(timer_ > 0.5f) {
        timer_ = 0.0f;
        alpha_ = 1.0f - alpha_;
    }

    if(press_start_) {
        press_start_->set_opacity(alpha_);
    }
}

