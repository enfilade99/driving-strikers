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
#include "../networking/utils.h"

class JoinGameScene :
    public smlt::Scene<JoinGameScene >,
    public Menu<JoinGameScene> {

public:
    friend class Menu<JoinGameScene>;

    JoinGameScene (smlt::Window* window):
        smlt::Scene<JoinGameScene>(window),
        Menu<JoinGameScene>(this) {}

    void load() override;
    void update(float dt) override;
    void unload() override;
    void activate() override;

private:
    void build_widgets();

    smlt::ui::Label* title_ = nullptr;

    smlt::ui::Frame* ip_frame_ = nullptr;
    smlt::ui::Label* ip_label_ = nullptr;
    smlt::ui::TextEntry* ip_entry_ = nullptr;

    smlt::ui::Label* status_text_ = nullptr;
    bool input_cancelled_this_frame_ = false;

    bool is_valid_ip(const std::string& text) const;

    static std::string default_ip_;
};
