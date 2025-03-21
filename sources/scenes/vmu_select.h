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
#include "base/menu.h"


class VMUSelect:
    public smlt::Scene<VMUSelect>,
    public Menu<VMUSelect> {

public:
    friend class Menu<VMUSelect>;

    VMUSelect(smlt::Window* window):
        smlt::Scene<VMUSelect>(window),
        Menu<VMUSelect>(this) {}

    void load() override;
    void update(float dt) override;
    void unload() override;

private:
    void build_widgets();

    smlt::ui::Label* title_ = nullptr;
    smlt::ui::Label* columns_[4] = {0};
    smlt::ui::Image* vmus_[8] = {0};

    int current_selection_ = -1;

    smlt::TexturePtr vmu_image_;
    smlt::TexturePtr vmu_image_silhouette_;
    smlt::TexturePtr vmu_icon_;
    smlt::TexturePtr vmu_no_space_;

    bool vmus_changed();
    void rebuild_vmus();
    void load_vmu(bool reset_hz);

    float time_since_last_scan_ = 0.0f;
    std::set<int> available_vmus_;

    void rebuild_if_necessary(float dt);
};
