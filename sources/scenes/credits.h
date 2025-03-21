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

#include <deque>
#include <simulant/simulant.h>
#include "base/menu.h"

class CreditsScene:
    public smlt::Scene<CreditsScene>,
    public Menu<CreditsScene> {

public:
    // Boilerplate
    CreditsScene(smlt::Window* window):
        smlt::Scene<CreditsScene>(window),
        Menu(this) {}

    void load() override;
    void activate() override;
    void deactivate() override;
    void update(float dt) override;

private:
    struct PromiseHolder {
        PromiseHolder(smlt::Promise<void> p):
            promise_(p) {}

        smlt::Promise<void> promise_;
    };

    std::deque<unicode> texts_;

    smlt::ui::Label* label_ = nullptr;
    std::shared_ptr<PromiseHolder> promise_;

    std::shared_ptr<int> marker_ = std::make_shared<int>(1);

    void fade_in_out_text(bool final, std::weak_ptr<int> marker);
    void load_next_text();

    bool music_started_ = false;
    float time_playing_ = 0.0f;
};
