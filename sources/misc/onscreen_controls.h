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

class OnScreenControls : public smlt::EventListener {
public:
    OnScreenControls(smlt::StagePtr stage);

    ~OnScreenControls();

    float jump() const;

    float boost() const;
    smlt::Vec2 direction() const;

    void on_touch_begin(const smlt::TouchEvent& evt) override;
    void on_touch_end(const smlt::TouchEvent& evt) override;
    void on_touch_move(const smlt::TouchEvent &evt) override;

    void set_visible(bool v) {
        thumb_pad_->set_visible(v);
        jump_button_->set_visible(v);
        boost_button_->set_visible(v);
        thumb_pad_indicator_->set_visible(v);
    }

private:
    smlt::StagePtr stage_;

    bool thumb_pad_held_ = false;
    int thumb_pad_touch_id_ = -1;

    smlt::ui::Image* thumb_pad_ = nullptr;
    smlt::ui::Image* jump_button_ = nullptr;
    smlt::ui::Image* boost_button_ = nullptr;
    smlt::ui::Image* thumb_pad_indicator_ = nullptr;

    smlt::Vec2 direction_;

    void build_widgets();
};
