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

#include "onscreen_controls.h"
#include "../constants.h"

OnScreenControls::OnScreenControls(smlt::StagePtr stage):
    stage_(stage) {

    build_widgets();

    smlt::get_app()->window->register_event_listener(this);
}

OnScreenControls::~OnScreenControls() {
    smlt::get_app()->window->unregister_event_listener(this);

    if(thumb_pad_) {
        thumb_pad_->destroy();
        thumb_pad_ = nullptr;
    }

    if(thumb_pad_indicator_) {
        thumb_pad_indicator_->destroy();
        thumb_pad_indicator_ = nullptr;
    }
}

float OnScreenControls::jump() const {
    if(!jump_button_->is_visible()) {
        return 0.0f;
    }

    return jump_button_->is_pressed() ? 1.0f : 0.0f;
}

float OnScreenControls::boost() const {
    if(!boost_button_->is_visible()) {
        return 0.0f;
    }

    return boost_button_->is_pressed() ? 1.0f : 0.0f;
}

smlt::Vec2 OnScreenControls::direction() const {
    if(!thumb_pad_->is_visible()) {
        return smlt::Vec2();
    }

    return direction_;
}

void OnScreenControls::on_touch_begin(const smlt::TouchEvent& evt) {
    if(!thumb_pad_->is_visible()) {
        return;
    }

    int hw = smlt::get_app()->window->width() / 2;
    if(evt.coord.x < hw && thumb_pad_touch_id_ == -1) {
        thumb_pad_->set_anchor_point(0.5f, 0.5f);
        thumb_pad_->move_to(evt.coord.x, evt.coord.y);
        thumb_pad_indicator_->move_to(evt.coord.x, evt.coord.y);
        thumb_pad_held_ = true;
        thumb_pad_touch_id_= evt.touch_id;
    }
}

void OnScreenControls::on_touch_end(const smlt::TouchEvent& evt) {
    if(!thumb_pad_->is_visible()) {
        return;
    }

    int hw = smlt::get_app()->window->width() / 2;
    if(evt.coord.x < hw && evt.touch_id == (smlt::TouchPointID) thumb_pad_touch_id_) {
        thumb_pad_held_ = false;
        direction_ = smlt::Vec2();
        thumb_pad_indicator_->move_to(thumb_pad_->absolute_position());
        thumb_pad_touch_id_ = -1;
    }
}

void OnScreenControls::on_touch_move(const smlt::TouchEvent& evt) {
    if(!thumb_pad_->is_visible()) {
        return;
    }

    const float dead_zone = 0.1f;

    int hw = smlt::get_app()->window->width() / 2;
    if(evt.coord.x < hw && evt.touch_id == (smlt::TouchPointID) thumb_pad_touch_id_) {
        if(thumb_pad_held_) {
            smlt::Vec2 pos(evt.coord.x, evt.coord.y);
            smlt::Vec2 dir = pos - thumb_pad_->transformed_aabb().centre().xy();

            float r = thumb_pad_->aabb().max_dimension() * 0.5f;
            dir.limit(r);

            float l2 = dir.length_squared();

            if(l2 <= r * r) {
                direction_ = dir / r;

                if(direction_.length() < dead_zone) {
                    return;
                }

                dir.limit(r - (thumb_pad_indicator_->aabb().max_dimension() * 0.5f) - 2);

                thumb_pad_indicator_->move_to(
                    thumb_pad_->absolute_position() +
                    smlt::Vec3(dir, 0)
                );
            }
        }
    }
}

void OnScreenControls::build_widgets() {
    auto thumbpad_width = 112 * ui_scale();
    auto indicator_width = 32 * ui_scale();
    auto button_width = 72 * ui_scale();

    auto tex = stage_->assets->new_texture_from_file("assets/ui/thumb_pad.png");
    thumb_pad_ = stage_->ui->new_widget_as_image(tex);
    thumb_pad_->resize(thumbpad_width, thumbpad_width);
    thumb_pad_->set_anchor_point(0.5f, 0.5f);
    thumb_pad_->move_to(
        64 * ui_scale(),
        64 * ui_scale()
    );

    thumb_pad_indicator_ = stage_->ui->new_widget_as_image(tex);
    thumb_pad_indicator_->resize(indicator_width, indicator_width);
    thumb_pad_indicator_->set_anchor_point(0.5f, 0.5f);
    thumb_pad_indicator_->move_to(thumb_pad_->absolute_position().xy());

    boost_button_ = stage_->ui->new_widget_as_image(tex);
    boost_button_->resize(button_width, button_width);

    boost_button_->set_anchor_point(1.0f, 0.0f);
    boost_button_->move_to(
        smlt::get_app()->window->width() - (48 * ui_scale()),
        64 * ui_scale()
    );

    jump_button_ = stage_->ui->new_widget_as_image(tex);
    jump_button_->resize(button_width, button_width);
    jump_button_->set_anchor_point(1.0f, 0.0f);
    jump_button_->move_to(
        boost_button_->transformed_aabb().min().x - (48 * ui_scale()),
        64 * ui_scale()
    );    
}


