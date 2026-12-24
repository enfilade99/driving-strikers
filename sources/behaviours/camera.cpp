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

#include "../options.h"
#include "camera.h"
#include "car.h"

smlt::AABB CameraBehaviour::find_containing_box() {
    smlt::AABB box;

    box.encapsulate(ball_->transformed_aabb());
    for(std::size_t i = 0; i < 4; ++i) {
        if(cars_[i]) {
            //auto b = cars_[i]->behaviour<CarBehaviour>();
            box.encapsulate(cars_[i]->transformed_aabb());
        }
    }

    return box;
}

float CameraBehaviour::calculate_zoom_distance(smlt::AABB &box) {
    const float cameraDistance = 0.5f; // Constant factor
    const smlt::Vec3 objectSizes = box.max() - box.min();
    const float objectSize = std::max(std::max(objectSizes.x, objectSizes.y), objectSizes.z);
    float distance = smlt::fast_divide(cameraDistance * objectSize, cameraView_); // Combined wanted distance from the object
    distance = fmaf(0.5f, objectSize, distance); // Estimated offset from the center to the outside of the object

    const float max_zoom = 100.0f;
    return std::min(distance, max_zoom);
}

/* DC99: X in the pause menu steps through these. 1.0 is where retail put it */
static const float DISTANCES[] = {0.8f, 0.7f, 0.6f, 0.5f, 1.0f, 0.9f};
static const int DISTANCE_COUNT = sizeof(DISTANCES) / sizeof(DISTANCES[0]);

float CameraBehaviour::distance() {
    return DISTANCES[get_options()->camera % DISTANCE_COUNT];
}

void CameraBehaviour::next_distance() {
    auto opts = get_options();
    opts->camera = (opts->camera + 1) % DISTANCE_COUNT;
    opts->unsaved = true;
}

void CameraBehaviour::update(float dt) {
    if(is_paused_) {
        return;
    }

    /* DC99: this was sqrt(1 - 0.95^dt), which follows faster the higher the frame rate.
     * Same speed at any frame rate now, matched to retail on Dreamcast (about 22 fps) */
    const float follow_per_second = 1.08f;
    follow(1.0f - __builtin_expf(-follow_per_second * dt));
}

void CameraBehaviour::follow(float speed) {
    /* Simple logic, follow the ball! */
    const float height = 50.0f;
    const float zdist = -70.0f;

    smlt::Vec3 desired_pos = ball_->absolute_position();

    desired_pos.y = height;
    desired_pos.z -= zdist;

    desired_pos.x = smlt::clamp(desired_pos.x, -60.0f, 60.0f);
    desired_pos.z = smlt::clamp(desired_pos.z, 80.0f, 100.0f);

    desired_pos.y *= distance();
    desired_pos.z *= distance();

    camera_->move_to(camera_->absolute_position().lerp(desired_pos, speed));

    auto direction = (ball_->absolute_position() - desired_pos).normalized();

    /* Clamp the Y axis to prevent looking too far up or down */
    direction.y = smlt::clamp(direction.y, -0.6f, 0.6f);

    auto desired_rot = smlt::Quaternion::look_rotation(direction.normalized());

    camera_->rotate_to(camera_->absolute_rotation().nlerp(desired_rot, speed));
}
