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

#include "join_game.h"
#include "game_lobby.h"
#include "../networking/utils.h"

#define NETWORK_PORT 30099


std::string JoinGameScene::default_ip_ = "127.0.0.1";

void JoinGameScene::activate() {

}

void JoinGameScene::load() {
    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    build_widgets();

    set_menu_actions({
        MenuAction{'A', _T("SELECT"), "Fire1", [&](){
            if(!input->text_input_active() && !input_cancelled_this_frame_) {
               if(input->start_text_input(true)) {
                    ip_entry_->set_text("");
                    input->onscreen_keyboard->signal_done().connect([=](const unicode& text) {
                        input->stop_text_input();
                        ip_entry_->set_text(text);
                        input_cancelled_this_frame_ = true;
                        show_buttons();
                    });
               }

               hide_buttons();
            }
        }},
        MenuAction{'B', _T("CANCEL"), "Fire2", [&](){transition_activate("online");}},
        MenuAction{'Y', _T("CONNECT"), "Y", [&](){
            std::string ip_text = ip_entry_->text().encode();
            auto parsed_addr = smlt::network::parse_address(ip_text);
            if(parsed_addr) {
                default_ip_ = ip_text;
                auto addr = parsed_addr.value();
                if(!addr.port) {
                    addr.port = NETWORK_PORT;
                }

                /* And now we can move to the lobby */
                ip_frame_->set_visible(false);

                scenes->activate("game_lobby", LOBBY_MODE_CLIENT, addr);
            } else {
                message_box(_T("IP address was not valid"), _T("Invalid IP address"), MESSAGE_BOX_TYPE_OK);
            }
         }}
    });
}

void JoinGameScene::update(float dt) {
    if(handle_message_box_input()) {
        return;
    }

    if(check_actions()) {
        return;
    }

    input_cancelled_this_frame_ = false;

    if(update_transition(dt)) {
        return;
    }    
}

void JoinGameScene::unload() {
    input->stop_text_input();
}

void JoinGameScene::build_widgets() {
    auto vieww = window->height() * menu_aspect();
    auto screen_margin = 64;
    smlt::ui::Px label_width = (int) (vieww - (screen_margin * 2)) / 2;
    auto hh = window->height() / 2;

    title_ = overlay_->ui->new_widget_as_label(_T("JOIN GAME"));
    title_->set_anchor_point(0.5f, 1.0f);
    title_->move_to(window->width() / 2, window->height() - (screen_margin * ui_scale()));
    title_->set_text_colour(smlt::Colour::WHITE);
    title_->set_border_colour(smlt::Colour::NONE);
    title_->set_font("Kanit", 50 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);

    ip_frame_ = overlay_->ui->new_widget_as_frame("");
    ip_frame_->set_background_colour(smlt::Colour::NONE);
    ip_frame_->set_foreground_colour(smlt::Colour::NONE);
    ip_frame_->set_border_colour(smlt::Colour::NONE);
    ip_frame_->set_padding(4);
    ip_frame_->set_space_between(8);

    ip_label_ = overlay_->ui->new_widget_as_label(_T("ENTER THE HOST IP ADDRESS"));
    ip_label_->set_text_colour(smlt::Colour::WHITE);
    ip_label_->set_border_colour(smlt::Colour::NONE);
    ip_label_->set_text_alignment(smlt::ui::TEXT_ALIGNMENT_CENTER);
    ip_label_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD);

    ip_entry_ = overlay_->ui->new_widget_as_text_entry(default_ip_);
    ip_entry_->resize(label_width, -1);
    ip_entry_->set_text_colour(smlt::Colour::WHITE);
    ip_entry_->set_border_colour(smlt::Colour::NONE);
    ip_entry_->set_border_width(1);
    ip_entry_->set_background_colour(smlt::Colour(0.1f, 0.1f, 0.1f, 0.5f));

    ip_frame_->pack_child(ip_label_);
    ip_frame_->pack_child(ip_entry_);

    ip_frame_->set_anchor_point(0.5f, 0.5f);
    ip_frame_->move_to(window->width() / 2, hh + (64 * ui_scale()));

    status_text_ = overlay_->ui->new_widget_as_label(_T("HOST IP ADDRESS"));
    status_text_->set_text_colour(smlt::Colour::WHITE);
    status_text_->set_border_colour(smlt::Colour::NONE);
    status_text_->set_text_alignment(smlt::ui::TEXT_ALIGNMENT_CENTER);
    status_text_->resize(label_width, -1);
    status_text_->set_anchor_point(0.5f, 0.5f);
    status_text_->move_to(window->width() / 2, hh);
    status_text_->set_visible(false);
}
