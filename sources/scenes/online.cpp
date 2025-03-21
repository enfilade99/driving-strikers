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

#include "online.h"
#include "../networking/network_manager.h"
#include "../behaviours/car.h"
#include "game_lobby.h"
#include "../constants.h"

void OnlineScene::load() {
    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    build_menu_widgets();
    set_menu_actions({
        MenuAction{'A', _T("SELECT"), "Fire1", [&](){focused_->click();}},
        MenuAction{'B', _T("BACK"), "Fire2", [&](){transition_activate("menu");}}
    });

    /* Make sure we have no config here! */
    reset_config();

    initialize_music();
}

void OnlineScene::build_menu_widgets() {
    selector_tex_ = smlt::get_app()->shared_assets->find_texture("selector");
    selector_ = overlay_->ui->new_widget_as_image(selector_tex_);
    selector_->set_anchor_point(0.5f, 1.0f);

    initial_menu_ = overlay_->ui->new_widget_as_frame("");
    initial_menu_->set_background_colour(smlt::Colour::NONE);
    initial_menu_->set_foreground_colour(smlt::Colour::NONE);
    initial_menu_->set_border_colour(smlt::Colour::NONE);
    initial_menu_->move_to(window->width() / 2, window->height() / 2);

    host_game_ = overlay_->ui->new_widget_as_button(_T("HOST GAME"));
    host_game_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    host_game_->signal_clicked().connect(std::bind(&OnlineScene::host_game, this));
    host_game_->signal_focused().connect([=]() {
        focused_ = host_game_;
        selector_->move_to(host_game_->absolute_position());
    });

    host_game_->set_background_colour(smlt::Colour::NONE);
    host_game_->set_foreground_colour(smlt::Colour::NONE);
    host_game_->set_border_colour(smlt::Colour::NONE);
    host_game_->set_padding(0, 0, 0, 0);

    join_game_ = overlay_->ui->new_widget_as_button(_T("JOIN GAME"));
    join_game_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    join_game_->signal_clicked().connect(std::bind(&OnlineScene::join_game, this));
    join_game_->signal_focused().connect([=]() {
        focused_ = join_game_;
        selector_->move_to(join_game_->absolute_position());
    });

    join_game_->set_focus_previous(host_game_);
    join_game_->set_background_colour(smlt::Colour::NONE);
    join_game_->set_foreground_colour(smlt::Colour::NONE);
    join_game_->set_border_colour(smlt::Colour::NONE);
    join_game_->set_padding(0, 0, 0, 0);

    initial_menu_->pack_child(host_game_);
    initial_menu_->pack_child(join_game_);

    initial_menu_->set_anchor_point(0.5f, 0.5f);
    initial_menu_->move_to(window->width() / 2, window->height() / 2);

    selector_->resize(smlt::ui::Px(host_game_->width() * 2.0f), smlt::ui::Px(host_game_->height() + 4));

    host_game_->focus();
}

bool OnlineScene::has_network_device() const {
    /* On Dreamcast we check net_default_dev - otherwise
     * we assume we have one.. we might be wrong but almost every
     * device has a network device now and I don't have time to
     * properly detect it! FIXME!
     */
#ifdef __DREAMCAST__
    return bool(net_default_dev);
#endif
    return true;
}

bool OnlineScene::dial_modem() const {
#ifdef __DREAMCAST__
    if(!net_default_dev) {
        return false;
    }

    if(strcmp(net_default_dev->name, "ppp") == 0) {
        return true;
    }

#endif
    return false;
}


void OnlineScene::update(float dt) {
    if(update_transition(dt)) {
        return;
    }

    check_actions();

    if(!connection_done_) {
        /* Don't check for anything else until we're connected */
        if(!connection_established_.is_ready()) {
            switch(progress_.status) {
            case smlt::network::CONNECTION_STATUS_CONNECTING:
                message_box(_T("Connecting to network..."), "", MESSAGE_BOX_TYPE_MODAL);
            break;
            default:
                message_box(_T("Checking network..."), "", MESSAGE_BOX_TYPE_MODAL);
            }

            return;
        } else if(connection_established_.is_ready() && !connection_established_.value()) {
            message_box(_T("Unable to connect")).then([=](MessageBoxResult) {
                scenes->activate("menu");
            });
            connection_established_ = smlt::Promise<bool>();
            return;
        } else {
            cancel_message_box();
            connection_done_ = true;
        }
    }

    /* If we get here, then the connection was established */

    if(input->axis_was_pressed("Vertical")) {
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
        focused_->click();
    }
}

void OnlineScene::activate() {
    connection_established_ = smlt::cr_async([=]() {
        if(dial_modem()) {
            return smlt::network::establish_internet_connection();
        }

        return has_network_device();
    });
}

void OnlineScene::unload() {

}

void OnlineScene::join_game() {
    scenes->activate("join_game");
}

void OnlineScene::host_game() {
    /* Display game settings / lobby */
    reset_config();
    scenes->activate("game_lobby", LOBBY_MODE_SERVER);
}

