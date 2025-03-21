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

#include "loading.h"
#include "base/game_config_holder.h"
#include "../networking/network_manager.h"
#include "../networking/server.h"
#include "../networking/client.h"
#include "../constants.h"


void LoadingScene::load() {
    stop_music();

    /* We need to destroy the menu assets otherwise we'll run
     * out of ram! */
    unload_menu_assets();

    /* Yield for a bit, we need everything to be absolutely freed */
    smlt::cr_yield_for(smlt::Seconds(0.25f));

    /* Load only the background and stuff, we don't want all menu assets loading again */
    initialize_menu("Background[Menu]", /* load_all_assets= */false);

    link_pipeline(background_pipeline_);
    link_pipeline(pipeline_);

    auto hw = window->width() / 2;
    auto hh = window->height() / 2;
    auto vw = window->height() * menu_aspect();
    auto r = hw + (vw * 0.5f);

    label_ = overlay_->ui->new_widget_as_label(_T("LOADING"));
    label_->set_anchor_point(1.0f, 0.0f);
    label_->resize(-1, -1);
    label_->move_to(r - (8 * ui_scale()), 4 * ui_scale());
    label_->set_text_colour(smlt::Colour::WHITE);
    label_->set_font("Kanit", 20 * ui_scale());

    auto llogo = overlay_->assets->new_texture_from_file(config->first_club.logo_image);
    auto rlogo = overlay_->assets->new_texture_from_file(config->second_club.logo_image);
    auto lhs_logo = overlay_->ui->new_widget_as_image(llogo);
    auto rhs_logo = overlay_->ui->new_widget_as_image(rlogo);

    auto limg = overlay_->assets->new_texture_from_file(config->first_club.shield_image);
    auto lhs = overlay_->ui->new_widget_as_image(limg);

    auto vs = overlay_->ui->new_widget_as_label(_T("VS"));
    vs->set_font("Kanit", 50 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);

    auto rimg = overlay_->assets->new_texture_from_file(config->second_club.shield_image);
    auto rhs = overlay_->ui->new_widget_as_image(rimg);

    auto left_center = hw - (vw / 4);
    auto right_center = hw + (vw / 4);

    lhs_logo->set_anchor_point(0.5f, 0.0f);
    lhs_logo->move_to(left_center, hh + (96 * ui_scale()));
    lhs_logo->resize(192 * ui_scale(), 96 * ui_scale());

    lhs->set_anchor_point(0.5f, 0.5f);
    lhs->move_to(left_center, hh);
    lhs->resize(128 * ui_scale(), 128 * ui_scale());

    vs->set_anchor_point(0.5f, 0.5f);
    vs->move_to(hw, hh);

    rhs_logo->set_anchor_point(0.5f, 0.0f);
    rhs_logo->move_to(right_center,  hh + (96 * ui_scale()));
    rhs_logo->resize(192 * ui_scale(), 96 * ui_scale());

    rhs->set_anchor_point(0.5f, 0.5f);
    rhs->move_to(right_center, hh);
    rhs->resize(128 * ui_scale(), 128 * ui_scale());

    static const unicode TIPS [] = {
        _T("Control your car by pointing the thumbstick where you want to go."),
        _T("If you get stuck, hit the left trigger to reverse your way out."),
        _T("Use your boost sparingly! It recharges when you're on the ground."),
        _T("Jump to avoid other cars, and score incredible goals!")
    };

    smlt::RandomGenerator rgen;
    unicode tip = rgen.choice(TIPS, sizeof(TIPS) / sizeof(unicode));
    tip_ = overlay_->ui->new_widget_as_label(tip, -1, -1);
    tip_->set_padding(16 * ui_scale(), 16 * ui_scale(), 16 * ui_scale(), 16 * ui_scale());
    tip_->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.5f));
    tip_->set_anchor_point(0.5f, 1.0f);
    tip_->move_to(hw,  hh - (96 * ui_scale()));
    tip_->set_border_radius(smlt::ui::Px(4 * ui_scale()));
    tip_->set_border_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.5f));
    tip_->set_border_width(2 * ui_scale());
    tip_->set_font("Kanit", 20 * ui_scale());
}

void LoadingScene::activate() {
    promise_ = scenes->preload_in_background("app");
}

void LoadingScene::update(float dt) {
    if(update_transition(dt)) {
        return;
    }

    if(promise_.is_initialized() && promise_.is_ready()) {
        smlt::get_app()->scenes->activate("app");
        return;
    }

    dot_timer_ += dt;

    if(dot_timer_ > 1.0f) {
        dot_timer_ -= 1.0f;
        dots_++;
        if(dots_ == 4) {
            dots_ = 0;
        }

        unicode text = _T("LOADING");
        for(int i = 0; i < dots_; ++i) {
            text += ".";
        }
        label_->set_text(text);
    }

    auto& nm = config->network_manager;
    smlt::optional<smlt::network::MessageTypeID> pid;

    /* Ignore all messages from the server/client as we can't process
     * anything useful while we're loading */

    if(nm) {
        /* Give other threads time to do stuff */
        smlt::thread::sleep(100);
        if(nm->has_server()) {
            for(auto cid: nm->server()->client_ids()) {
                while((pid = nm->server()->peek(cid))) {
                    nm->server()->skip(cid);
                }
            }
        }

        if(nm->has_client()) {
            while((pid = nm->client()->peek())) {
                nm->client()->skip();
            }
        }
    }

}

void LoadingScene::deactivate() {

}
