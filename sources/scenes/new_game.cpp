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


#include "new_game.h"

InterstitialAdPtr NewGameScene::ad_;

void NewGameScene::chooser_select(PlayerChooser* chooser, int position) {
    assert(chooser);
    assert(chooser->frame);
    assert(chooser->image);
    assert(chooser->label);

    smlt::TexturePtr textures [] = {
        team_a_shield_,
        cpu_,
        team_b_shield_
    };

    std::string first_name = config->first_club.name.str();
    std::transform(first_name.begin(), first_name.end(), first_name.begin(), ::toupper);

    std::string second_name = config->second_club.name.str();
    std::transform(second_name.begin(), second_name.end(), second_name.begin(), ::toupper);

    unicode labels [] ={
        first_name,
        _T("CPU"),
        second_name
    };

    chooser->title->set_text(labels[position + 1]);
    chooser->image->set_texture(textures[position + 1]);
    chooser->image->resize(64 * ui_scale(), 64 * ui_scale());
}

static std::set<smlt::GameControllerID>
    current_controllers(smlt::InputState& state) {
    std::set<smlt::GameControllerID> controllers;
    for(std::size_t i = 0; i < state.game_controller_count(); ++i) {
        controllers.insert(
            state.game_controller(smlt::GameControllerIndex(i))->id());
    }

    return controllers;
}

void NewGameScene::update_choosers() {
    auto new_controllers = current_controllers(input->state);

    if(new_controllers != known_controllers_) {
        /* Rebuild is necessary */
        known_controllers_ = new_controllers;

        int human_players =
            std::min(std::max(1, int(new_controllers.size())), 4);

        struct State {
            int8_t pos;
            bool is_ready;
            bool is_playing;

            State(int8_t pos, bool ready, bool playing) :
                pos(pos), is_ready(ready), is_playing(playing) {}
        };

        std::map<smlt::GameControllerID, State> last_known;

        // Destroy all the choosers
        for(int i = 0; i < 4; ++i) {
            if(choosers_[i].controller_id.to_int8_t() > -1) {
                // Store the last known controller positions
                last_known.insert(std::make_pair(
                    choosers_[i].controller_id,
                    State(controller_positions_[i], choosers_[i].is_ready,
                          choosers_[i].is_playing)));
            }
            destroy_chooser(&choosers_[i]);
        }

        // Rebuild the choosers for the controllers we know
        // (keyboard and controller 0 are the same)
        for(auto& id: known_controllers_) {
            auto index =
                input->state->game_controller_index_from_id(id).to_int8_t();

            // Restore any controller positions we know about
            auto saved = last_known.count(id) ? last_known.at(id)
                                              : State(0, false, false);

            choosers_[index].is_ready = saved.is_ready;
            choosers_[index].is_playing = saved.is_playing;
            build_chooser(&choosers_[index], human_players, index, saved.pos);

            choosers_[index].controller_id = id;
        }
    } else {
        // Update selected images
        for(int i = 0; i < chooser_count(); ++i) {
            chooser_select(&choosers_[i], controller_positions_[i]);
        }
    }

    update_game_configs();
}

void NewGameScene::destroy_chooser(PlayerChooser* chooser) {
    if(!chooser || !chooser->frame) {
        return;
    }

    chooser->frame->destroy();

    chooser->frame = nullptr;
    chooser->title = nullptr;
    chooser->label = nullptr;
    chooser->chevron_left = nullptr;
    chooser->chevron_right = nullptr;
    chooser->image = nullptr;
}

void NewGameScene::build_chooser(PlayerChooser *chooser, int human_players, int index, int position) {
    auto vieww = window->height() * menu_aspect();
    int hmargin = 16 * ui_scale();
    int frame_width = vieww - (hmargin * 2);
    frame_width = (frame_width / 4);

    chooser->frame = overlay_->ui->new_widget_as_frame("");
    chooser->frame->set_background_colour(smlt::Colour(0, 0, 0, 0.75f));
    chooser->frame->set_foreground_colour(smlt::Colour::NONE);
    chooser->frame->set_border_colour(smlt::Colour::NONE);

    std::string name = config->first_club.name.str();
    std::transform(name.begin(), name.end(), name.begin(), ::toupper);

    chooser->title = overlay_->ui->new_widget_as_label(name);
    chooser->title->set_font(
        "Kanit", 20 * ui_scale(),
        smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC
    );

    chooser->title->set_border_width(4 * ui_scale());
    chooser->title->set_wrap_mode(smlt::ui::WRAP_MODE_WORD);
    chooser->title->resize(frame_width - (chooser->title->border_width() * 2), int(2.5f * 30.0f * ui_scale()));

    auto chevron_left = smlt::get_app()->shared_assets->find_texture("chevron_left");
    auto chevron_right = smlt::get_app()->shared_assets->find_texture("chevron_right");

    assert(chevron_left);
    assert(chevron_right);

    smlt::Colour colours [] = {
        smlt::Colour(1, 1, 0, 0.55f),
        smlt::Colour(1, 0, 0, 0.55f),
        smlt::Colour(0, 0, 1, 0.55f),
        smlt::Colour(0, 1, 0, 0.55f),
    };

    smlt::Colour colour = colours[index];

    chooser->label = overlay_->ui->new_widget_as_label(_F("P{0}").format(index + 1));
    chooser->image = overlay_->ui->new_widget_as_image(team_a_shield_);
    chooser->image->resize(64 * ui_scale(), 64 * ui_scale());

    auto chevron_size = 32 * ui_scale();
    chooser->chevron_left = overlay_->ui->new_widget_as_image(chevron_left);
    chooser->chevron_right = overlay_->ui->new_widget_as_image(chevron_right);

    chooser->chevron_left->resize(chevron_size, chevron_size);
    chooser->chevron_right->resize(chevron_size, chevron_size);

    chooser->ready = overlay_->ui->new_widget_as_button("READY?");
    chooser->ready->set_background_colour(colour);
    chooser->ready->set_foreground_colour(smlt::Colour::NONE);
    chooser->ready->set_border_colour(smlt::Colour::NONE);
    chooser->ready->set_border_width(4 * ui_scale());
    chooser->ready->resize(frame_width - (chooser->ready->border_width() * 2), -1);
    chooser->ready->set_font(
        "Kanit", 20 * ui_scale(),
        smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC
    );

    chooser->ready->signal_clicked().connect([=]() {
        if(!chooser->is_playing) {
            set_playing(chooser, true);
            return;
        }

        if(chooser->is_ready) {
            return;
        }

        chooser->ready->set_background_colour(smlt::Colour::NONE);
        chooser->ready->set_text_colour(colour);
        chooser->ready->set_text(_T("READY!"));
        chooser->is_ready = true;

        /* If we can start, and we have a single controller - just start. Otherwise
        * ask for confirmation */
        if(can_start_game()) {
            /* If we can display an ad, then do so */
            if(ad_ && ad_->show()) {
                stop_music();
                ad_->signal_clicked().connect([=]() { kick_off(); });
                ad_->signal_dismissed().connect([=]() { kick_off(); });
            } else {
                kick_off();
            }
        }
    });

    chooser->chevron_right->signal_clicked().connect([=]() {
        if(!chooser->is_playing || chooser->is_ready || team_b_count_ == 2) {
            return;
        }

        sfx_navigate_sound_ = camera_->play_sound(sfx_navigate_);

        int i = index;

        controller_positions_[i] = 1;
        controller_positions_[i] = smlt::clamp(controller_positions_[i], -1, 1);
        update_choosers();
    });

    chooser->chevron_left->signal_clicked().connect([=]() {
        if(!chooser->is_playing || chooser->is_ready || team_a_count_ == 2) {
            return;
        }

        sfx_navigate_sound_ = camera_->play_sound(sfx_navigate_);

        int i = index;

        controller_positions_[i] = -1;
        controller_positions_[i] = smlt::clamp(controller_positions_[i], -1, 1);
        update_choosers();
    });

    chooser->label->set_font(
        "Kanit", 30 * ui_scale(),
        smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC
    );
    chooser->label->set_wrap_mode(smlt::ui::WRAP_MODE_WORD);
    chooser->label->resize(frame_width / 2, int(2.0f * 30.0f * ui_scale()));

    auto row = overlay_->ui->new_widget_as_frame("");
    row->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
    row->pack_child(chooser->chevron_left);
    row->pack_child(chooser->label);
    row->pack_child(chooser->chevron_right);
    row->set_background_colour(smlt::Colour::NONE);
    row->set_foreground_colour(smlt::Colour::NONE);
    row->set_border_colour(smlt::Colour::NONE);

    chooser->frame->pack_child(chooser->title);
    chooser->frame->pack_child(chooser->image);
    chooser->frame->pack_child(row);
    chooser->frame->pack_child(chooser->ready);
    chooser->frame->resize(frame_width, -1);

    int xshift = 0;

    switch(human_players) {
        case 1:
            xshift = 0;
            break;
        case 2:
            xshift = frame_width / 2;
            break;
        case 3:
            xshift = frame_width;
            break;
        default:
        case 4:
            xshift = (2 * frame_width) + (frame_width / 2);
            break;
    }

    int hw = window->width() / 2;
    int off = frame_width * index;

    chooser->frame->set_anchor_point(0.5f, 0.5f);
    chooser->frame->move_to(hw - xshift + off, window->height() / 2);

    set_playing(chooser, chooser->is_playing);
    chooser_select(chooser, position);

    // Preload the Ad if it's not been loaded yet
    if(!ad_) {
        preload_ad();
    }
}

void NewGameScene::kick_off() {
    update_game_configs();

    int required_team_count = config->car_count / 2;
    /* Before activating, we need to fill in the gaps in the teams */
    if(team_a_count_ < required_team_count) {
        for(auto& config: config->car_configs) {
            if(config.game_controller == GAME_CONTROLLER_AI) {
                config.team = TEAM_A;
                team_a_count_++;
                if(team_a_count_ == required_team_count) {
                    break;
                }
            }
        }
    }

    if(team_b_count_ < required_team_count) {
        for(auto& config: config->car_configs) {
            if(config.team == TEAM_MAX && config.game_controller == GAME_CONTROLLER_AI) {
                config.team = TEAM_B;
                team_b_count_++;
                if(team_b_count_ == required_team_count) {
                    break;
                }
            }
        }
    }

    assert(team_a_count_ == required_team_count);
    assert(team_b_count_ == required_team_count);

#ifdef USE_VOICES
    time_till_start_game_ = 2.5f;
    auto sound = smlt::get_app()->shared_assets->find_sound("Start");
#else
    time_till_start_game_ = 1.0f;
    auto sound = smlt::get_app()->shared_assets->find_sound("SFXConfirm");
#endif

    if(sound) {
        camera_->play_sound(sound);
    }

    show_button('B', false);
}

void NewGameScene::load() {
    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    assert(config);

    team_a_shield_ = smlt::get_app()->shared_assets->find_texture(_F("{0}_shield").format(config->first_club.initials.str()));
    team_b_shield_ = smlt::get_app()->shared_assets->find_texture(_F("{0}_shield").format(config->second_club.initials.str()));
    cpu_ = smlt::get_app()->shared_assets->find_texture("cpu");

    /* Header Team Select */
    title_ = overlay_->ui->new_widget_as_label(_T("TEAM SELECT"));
    title_->set_font("Kanit", 50 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    title_->set_anchor_point(0.5f, 1.0f);
    title_->set_text_colour(smlt::Colour::WHITE);
    title_->move_to(smlt::Vec2(window->width() / 2, int(window->height() - (16 * ui_scale()))));
    set_menu_actions({
         MenuAction{'B', _T("BACK"), "Fire2", [&](){transition_activate("menu");}}
    });

    update_choosers();

    /* If we have one chooser / controller / touchscreen
     * just assume the player wants to play with it */
    if(chooser_count() == 1) {
        choosers_[0].ready->click();
    }
}

void NewGameScene::set_playing(PlayerChooser* chooser, bool value) {
    chooser->is_playing = value;

    intptr_t diff = chooser - choosers_;
    int index = int(diff);

    if(value) {
        set_opacity(chooser, 1.0f);
        chooser->chevron_left->set_visible(true);
        chooser->chevron_right->set_visible(true);
        chooser->ready->set_text(_T("READY?"));

        /* If someone is now playing, we need to make sure they
         * aren't selecting a CPU player. If they want a CPU player
         * then they need to press back. We assign P1 -> -1, P2 -> 1, P3 -> -1, P4 -> 1
         * unless we already have enough for a team */
        controller_positions_[index] = (index % 2) == 0 ? -1 : 1;

        int team = controller_positions_[index];
        int count = 0;
        for(auto& c: controller_positions_) {
            if(c == team) {
                ++count;
            }
        }

        // Too many for the team, switch it around
        if(count == 3) {
            controller_positions_[int(diff)] *= -1;
        }
    } else {
        set_opacity(chooser, 0.3f);
        chooser->chevron_left->set_visible(false);
        chooser->chevron_right->set_visible(false);
        chooser->ready->set_text(_T("JOIN"));

        // Set the appropriate controller index to CPU
        controller_positions_[index] = 0;
    }

    chooser_select(chooser, controller_positions_[index]);
}

void NewGameScene::set_opacity(PlayerChooser* chooser, float opacity) {
    for(auto& child: chooser->frame->packed_children()) {
        child->set_opacity(opacity);
    }

    chooser->label->set_opacity(opacity);
    chooser->chevron_left->set_opacity(opacity);
    chooser->chevron_right->set_opacity(opacity);

    chooser->ready->set_opacity(1.0f);
}

void NewGameScene::update_game_configs() {
    team_a_count_ = 0;
    team_b_count_ = 0;

    for(int i = 0; i < 4; ++i) {
        if(i >= chooser_count() || controller_positions_[i] == 0 ||
           !choosers_[i].is_ready) {
            config->car_configs[i].team = TEAM_MAX;
            config->car_configs[i].game_controller = GAME_CONTROLLER_AI;
            continue;
        }

        if(controller_positions_[i] == -1) {
            config->car_configs[i].team = TEAM_A;
            config->car_configs[i].game_controller = GAME_CONTROLLER_PLAYER;
            team_a_count_++;
        } else if(controller_positions_[i] == 1) {
            config->car_configs[i].team = TEAM_B;
            config->car_configs[i].game_controller = GAME_CONTROLLER_PLAYER;
            team_b_count_++;
        }
    }
}

void NewGameScene::update(float dt) {
    if(update_transition(dt)) {
        return;
    }

    if(handle_message_box_input()) {
        return;
    }

    if(check_actions()) {
        return;
    }

    if(time_till_start_game_ > 0.0f) {
        time_till_start_game_ -= dt;
        if(time_till_start_game_ <= 0.0f) {
            transition_activate("loading");
        }

        return;
    }

    if(input->axis_value_hard("Y")) {
        Y_button_timer_ += dt;
        if(Y_button_timer_ >= 5.0f) {
            cheat_mode_enabled_ = true;
            show_button('A', true);
        }
    } else {
        Y_button_timer_ = 0.0f;
    }

    time_since_controller_refresh_ += dt;
    if(time_since_controller_refresh_ >= 1.0f) {
        time_since_controller_refresh_ = 0.0f;
        update_choosers();
    }

    for(uint_fast16_t i = 0; i < 4; ++i) {
        std::string input_prefix = _F("Controller{0}_").format(i);
        if(input->axis_was_pressed(input_prefix + "Horizontal")) {
            int8_t h = input->axis_value_hard(input_prefix + "Horizontal");

            if(h > 0) {
                choosers_[i].chevron_right->click();
            } else {
                choosers_[i].chevron_left->click();
            }
        }

        if(input->axis_was_pressed(input_prefix + "Jump")) {
            choosers_[i].ready->click();
        }
    }
}

void NewGameScene::activate() {
    sfx_navigate_ = app->shared_assets->find_sound("SFXNavigate");
}

void NewGameScene::preload_ad() {
    ad_ = ads_load_interstitial();
}

bool NewGameScene::can_start_game() const {
    int playing = 0;
    for(int c = 0; c < chooser_count(); ++c) {
        auto chooser = choosers_[c];
        if(chooser.is_playing) {
            ++playing;
        }
    }

    if(playing == 0) {
        return false;
    }

    /* We can start the game if we have at least one human player
     * and, all players who have "joined" are also "ready" */
    for(int c = 0; c < chooser_count(); ++c) {
        auto chooser = choosers_[c];
        if(chooser.is_playing && !chooser.is_ready) {
            return false;
        }
    }

    return true;
}
