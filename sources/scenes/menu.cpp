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

#include "menu.h"
#include "../constants.h"
#include "../behaviours/car.h"
#include "base/game_config_holder.h"
#include "../options.h"
#include "base/netconnect.h"

bool SHOW_DIRECT_IP = false;

static const smlt::Colour INACTIVE_BG_COLOUR = smlt::Colour::NONE;
static const smlt::Colour ACTIVE_BG_COLOUR = smlt::Colour::NONE;
static const smlt::Colour INACTIVE_FG_COLOUR = smlt::Colour::WHITE;
static const smlt::Colour ACTIVE_FG_COLOUR = smlt::Colour::YELLOW;
static const int BUTTON_SPACING = 24;

smlt::ui::Button* MenuScene::push_button(const unicode& text, const std::string& image, const std::function<void ()>& clicked) {
    auto new_button = overlay_->ui->new_widget_as_button(text, -1, -1);
    new_button->set_padding(0, 0, 0, 0);
    new_button->signal_clicked().connect(clicked);
    new_button->signal_focused().connect(std::bind(&MenuScene::focus_button, this, new_button));
    new_button->signal_blurred().connect(std::bind(&MenuScene::blur_button, this, new_button));
    new_button->set_precedence(1);

    if(!image.empty()) {
        smlt::TextureFlags flags;
        flags.filter = smlt::TEXTURE_FILTER_BILINEAR;
        flags.mipmap = smlt::MIPMAP_GENERATE_NONE;
        auto tex = overlay_->assets->new_texture_from_file(image, flags);
        assert(tex);
        tex->flush();

        new_button->set_foreground_image(tex);
        new_button->resize(tex->width(), tex->height());
        new_button->set_foreground_colour(smlt::Colour::WHITE);
    }

    new_button->set_border_colour(smlt::Colour::NONE);
    new_button->set_background_colour(INACTIVE_BG_COLOUR);
    new_button->set_text_colour(INACTIVE_FG_COLOUR);
    new_button->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);

    button_frame_->pack_child(new_button);

    if(!buttons_.empty()) {
        new_button->set_focus_previous(buttons_.back());
    }

    buttons_.push_back(new_button);

    widest_button_size_ = std::max((int) new_button->width(), widest_button_size_);

    return new_button;
}

void MenuScene::load() {
    smlt::TextureFlags flags;
    flags.filter = smlt::TEXTURE_FILTER_BILINEAR;
    flags.mipmap = smlt::MIPMAP_GENERATE_NONE;

    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    /* Before we do anything, load any existing options */
    auto opts = get_options();
    opts->save_if_needed();
    opts->reload();

    /* Header Mode Select */
    std::string ext = ".png";
#ifdef __DREAMCAST__
    ext = ".dtex";
#endif

    title_ = overlay_->ui->new_widget_as_label(_T("MODE SELECT"));
    title_->set_font("Kanit", 50 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    title_->set_anchor_point(0.5f, 1.0f);
    title_->set_text_colour(INACTIVE_FG_COLOUR);
    title_->move_to(smlt::Vec2(window->width() / 2, int(window->height() - (32 * ui_scale()))));

    /* Selector */
    selector_tex_ = smlt::get_app()->shared_assets->find_texture("selector");
    selector_ = overlay_->ui->new_widget_as_image(selector_tex_);
    selector_->set_opacity(0.5f);
    selector_->set_anchor_point(0.5f, 1.0f);

    button_frame_ = overlay_->ui->new_widget_as_frame("");

#if !IS_NETDEMO_MODE
    push_button(_T("QUICK MATCH"), "", std::bind(&MenuScene::new_game, this));
#endif

#if !IS_DEMO_MODE
    push_button(_T("LEAGUE"), "", std::bind(&MenuScene::league, this));
#endif

#if !DISABLE_NETWORKING
    push_button(_T("ONLINE"), "", std::bind(&MenuScene::online, this));

    /* Only show direct IP in the full game */
#if !IS_DEMO_MODE
    if(SHOW_DIRECT_IP) {
        push_button(_T("DIRECT IP"), "", std::bind(&MenuScene::network, this));
    }
#endif

    /* If we don't have any network devices then fade the network options */
    if(!has_network_device()) {
#if IS_DEMO_MODE
        buttons_[buttons_.size() - 2]->set_opacity(0.5f);
#else
        buttons_[buttons_.size() - 1]->set_opacity(0.5f);
#endif
    }

    /* DC99: the modem used to hang up here, so every trip through this menu meant dialling again.
     * Now it hangs up when an offline game starts, see hang_up() */

#endif

#ifndef __ANDROID__
    push_button(_T("OPTIONS"), "", std::bind(&MenuScene::options, this));
#endif

    push_button(_T("CREDITS"), "", std::bind(&MenuScene::credits, this));

#if !defined(__DREAMCAST__) && !defined(__PSP__)
    push_button(_T("QUIT"), "", std::bind(&MenuScene::quit, this));
#endif

    button_frame_->set_anchor_point(0.5f, 0.5f);
    button_frame_->set_background_colour(smlt::Colour::NONE);
    button_frame_->set_foreground_colour(smlt::Colour::NONE);
    button_frame_->set_border_colour(smlt::Colour::NONE);
    button_frame_->move_to(window->width() / 2, window->height() / 2);

    selector_->resize(smlt::ui::Px(widest_button_size_ * 2.0f), smlt::ui::Px(buttons_[0]->height() + 4));

    buttons_[0]->focus();
    focused_ = buttons_[0];

    set_menu_actions({
        MenuAction{'A', _T("SELECT"), "Fire1", [&](){}},
        MenuAction{'B', _T("BACK"), "Fire2", [&](){
#ifdef __DREAMCAST__
            scenes->activate("language_select");
#else
            scenes->activate("title");
#endif
        }}
    });

    time_inactive_ = 0.0f;

    /* If we're in touch screen mode, then we don't want the selector
     * or the primary action button - stuff should just be clickable */
    if(touch_mode_enabled()) {
        selector_->set_visible(false);
        show_button('A', false);

        // Increase the space between menu items to avoid mis-hits
        button_frame_->set_space_between(button_frame_->space_between() * 2);
    }
}

void MenuScene::quit() {
    smlt::get_app()->stop_running();
}

void MenuScene::update(float dt) {
    if(update_transition(dt)) {
        return;
    }

    check_actions();

    time_inactive_ += dt;

    if(input->axis_was_pressed("Vertical")) {
        time_inactive_ = 0.0f;
        sfx_navigate_sound_ = camera_->play_sound(sfx_navigate_);
        if(input->axis_value("Vertical") > 0) {
            if(focused_ != focused_->first_in_focus_chain()) {
                focused_->focus_previous_in_chain();
            }
        } else {
            if(focused_ != focused_->last_in_focus_chain()) {
                focused_->focus_next_in_chain();
            }
        }
    }

    if(input->axis_was_pressed("Fire1") || input->axis_was_pressed("Start")) {
        time_inactive_ = 0.0f;
        sfx_confirm_sound_ = camera_->play_sound(sfx_confirm_);
        focused_->click();
    }

    // If we wait 3 minutes, go back to title
    if(time_inactive_ > 120.0f) {
        scenes->activate("title");
    }
}

void MenuScene::activate() {
    initialize_music();

    sfx_confirm_ = app->shared_assets->find_sound("SFXConfirm");
    sfx_navigate_ = app->shared_assets->find_sound("SFXNavigate");
}

void MenuScene::unload() {
    overlay_->assets->run_garbage_collection();
}


/* DC99: free the phone line, unless there's a BBA */
static void hang_up() {
    if(network_device_needs_connection_to_work() && network_device_is_connected()) {
        network_device_disconnect();
    }
}

void MenuScene::new_game() {
    hang_up();
    GameConfig config;
    config.type = GAME_TYPE_MATCH;
    config.car_count = (two_car_mode_enabled) ? 2 : 4;
    config.length_in_seconds = get_options()->game_length_in_seconds;
    set_config(config);
    transition_activate("team_select");
}

void MenuScene::options() {
    transition_activate("options");
}

void MenuScene::credits() {
    transition_activate("credits");
}

void MenuScene::network() {
    if(!has_network_device()) {
        /* FIXME: Play error sound */
        return;
    }

    if(network_device_needs_connection_to_work() && !network_device_is_connected()) {
        std::string target = "online";
        transition_activate("modem_dial", target);
    } else {
        transition_activate("online");
    }
}

void MenuScene::online() {
    if(!has_network_device()) {
        /* FIXME: Play error sound */
        return;
    }

    if(network_device_needs_connection_to_work() && !network_device_is_connected()) {
        std::string target = "auth";
        transition_activate("modem_dial", target);
    } else {
        transition_activate("auth");
    }
}

void MenuScene::league() {
    hang_up();
    GameConfig config;
    config.type = GAME_TYPE_LEAGUE;
    config.chosen_stadium = smlt::optional<Stadium>();

    /* Every team has to play every other team */
    auto clubs = load_clubs();
    for(auto& c1: clubs) {
        for(auto& c2: clubs) {
            if(c1.name == c2.name) {
                continue;
            }

            auto it = std::find_if(
                config.league_matches_left.begin(),
                config.league_matches_left.end(),
                [&](const MatchToPlay& m) -> bool {
                    return (m.home_team_name == c1.name && m.away_team_name == c2.name) ||
                           (m.away_team_name == c1.name && m.home_team_name == c2.name);
                }
            );

            if(it == config.league_matches_left.end()) {
                /* FIXME: Randomize home vs away */
                MatchToPlay new_match;
                new_match.home_team_name = c1.name;
                new_match.away_team_name = c2.name;
                config.league_matches_left.push_back(new_match);
            }
        }
    }

    assert(config.league_matches_left.size() == ((clubs.size() * (clubs.size() - 1)) / 2));
    set_config(config);
    transition_activate("team_select");
}

void MenuScene::world_cup() {
    GameConfig config;
    config.type = GAME_TYPE_CUP;
    transition_activate("team_select", config);
}

void MenuScene::focus_button(smlt::ui::Button* button) {
    button->set_background_colour(ACTIVE_BG_COLOUR);
    focused_ = button;
    selector_->move_to(focused_->absolute_position());
}

void MenuScene::blur_button(smlt::ui::Button* button) {
    button->set_background_colour(INACTIVE_BG_COLOUR);
}
