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

#ifndef IS_DEMO_MODE
    #define IS_DEMO_MODE 0
#endif

#ifndef IS_HOLIDAY_MODE
    #define IS_HOLIDAY_MODE 0
#endif

#define IS_NOT_DEMO_MODE (!IS_DEMO_MODE && !IS_HOLIDAY_MODE)

struct UIScale {
    float scale_;

    UIScale(float v) :
        scale_(v) {}

    float to_float() {
        return scale_;
    }
};

static inline uint16_t operator*(const uint16_t lhs, const UIScale& rhs) {
    return float(lhs * rhs.scale_);
}

static inline UIScale ui_scale(uint16_t h = 0) {
    auto height = h;
    if(!h) {
        height = smlt::get_app()->window->height();
    }

    if(height >= 1080) {
        return 3;
    } else if(height >= 768) {
        return 2;
    } else if(height >= 480) {
        return 1;
    } else {
        return 0.75f;
    }
}
