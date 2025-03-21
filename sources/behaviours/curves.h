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

#include <vector>
#include <utility>
#include <simulant/simulant.h>

class InterpolationCurve {
public:
    typedef std::pair<float, float> entry;

    void add_stop(float x, float y) {
        stops_.push_back(std::make_pair(x, y));
        std::sort(stops_.begin(), stops_.end(), [](const entry& lhs, const entry& rhs) -> bool {
            return lhs.first < rhs.first;
        });
    }

    float value_y(float x) const {
        entry lower = std::make_pair(0.0f, 0.0f);
        entry upper = std::make_pair(0.0f, 0.0f);
        for(std::size_t i = 0; i < stops_.size(); ++i) {
            auto& s = stops_[i];
            if(s.first > x) {
                if(i == 0) {
                    return s.first;
                } else {
                    lower = stops_[i - 1];
                    upper = stops_[i];
                    break;
                }
            } else if(i == stops_.size() - 1) {
                return stops_.back().second;
            }
        }        

        float t = (x - lower.first) / (upper.first - lower.first);
        return smlt::lerp(lower.second, upper.second, t);
    }

private:
    std::vector<entry> stops_;
};

