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

#include <simulant/behaviours/physics/simulation.h>

#define CAR_BODY_SQUARE_KIND 1
#define CAR_BODY_ROUND_KIND 2
#define STADIUM_KIND 3
#define BALL_KIND 4


class CollisionFilter : public smlt::behaviours::ContactFilter {
public:
    bool should_collide(const smlt::behaviours::Fixture *lhs, const smlt::behaviours::Fixture *rhs) {
        return true;

        if(!lhs || !rhs) {
            return false;
        }

        auto kind1 = lhs->kind();
        auto kind2 = rhs->kind();

        /* Car square bodies don't collide with stadium bodies */
        if((kind1 == CAR_BODY_SQUARE_KIND && kind2 == STADIUM_KIND)
           || (kind2 == CAR_BODY_SQUARE_KIND && kind1 == STADIUM_KIND)) {

            return false;
        }

        /* Round bodies only collide with the stadium */
        if(kind1 == CAR_BODY_ROUND_KIND) {
            if(kind2 == STADIUM_KIND) {
                return true;
            } else {
                return false;
            }
        }

        if(kind2 == CAR_BODY_ROUND_KIND) {
            if(kind1 == STADIUM_KIND) {
                return true;
            } else {
                return false;
            }
        }

        /* Everything else is OK! */
        return true;
    }
};
