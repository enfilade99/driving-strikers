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

class LanguageSelectScene:
    public smlt::Scene<LanguageSelectScene>,
    public Menu<LanguageSelectScene> {

public:
    // Boilerplate
    LanguageSelectScene(smlt::Window* window):
        smlt::Scene<LanguageSelectScene>(window),
        Menu(this) {}

    void load() override;
    void activate() override;
    void deactivate() override;
    void update(float dt) override;

private:
    smlt::ui::Label* title_ = nullptr;
    smlt::ui::Widget* first_widget_ = nullptr;
    smlt::ui::Widget* last_widget_ = nullptr;
};
