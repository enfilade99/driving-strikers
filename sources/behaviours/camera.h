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

class CameraBehaviour:
    public smlt::Behaviour,
    public smlt::RefCounted<CameraBehaviour> {

public:
    CameraBehaviour(smlt::ActorPtr ball, smlt::ActorPtr* players):
        ball_(ball),
        cars_(players) {
    }

    void on_behaviour_added(smlt::Organism* controllable) override {
        camera_ = dynamic_cast<smlt::Camera*>(controllable);
    }

    smlt::AABB find_containing_box();

    smlt::Vec3 calc_focal_point(smlt::AABB& box) {
        /* This returns the focal target */
        auto ret = box.centre();
        ret.y = 0.0f;
        return ret;
    }

    float calculate_zoom_distance(smlt::AABB& box);

    void update(float dt) override;

    /* DC99: how far back the camera sits. 1.0 is the retail distance */
    static float distance();
    static void next_distance();

    /* Jump straight to where the camera wants to be */
    void snap() { follow(1.0f); }

    const char* name() const override {
        return "BallCam";
    }

    bool is_paused() const {
        return is_paused_;
    }

    void pause() {
        is_paused_ = true;
    }

    void resume() {
        is_paused_ = false;
    }

private:
    smlt::StageNode* camera_;

    smlt::ActorPtr ball_;
    smlt::ActorPtr* cars_;

    bool is_paused_ = false;

    void follow(float amount);

    // Visible height 1 meter in front
    const float cameraView_ = 2.0f * std::tan(0.5f * smlt::Radians(smlt::Degrees(45.0f)).value);
};
