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
#include "base/netconnect.h"

class OnlineScene:
    public smlt::Scene<OnlineScene>,
    public Menu<OnlineScene>,
    public NetConnect {

public:
    friend class Menu<OnlineScene>;

    // Boilerplate
    OnlineScene(smlt::Window* window):
        smlt::Scene<OnlineScene>(window),
        Menu(this) {}

    void load() override;
    void activate() override;
    void update(float dt) override;
    void unload() override;

private:
    void host_game();
    void join_game();

    smlt::ui::Frame* initial_menu_ = nullptr;
    smlt::ui::Button* host_game_ = nullptr;
    smlt::ui::Button* join_game_ = nullptr;
    smlt::ui::Button* focused_ = nullptr;

    smlt::TexturePtr selector_tex_;
    smlt::ui::Image* selector_ = nullptr;

    void build_menu_widgets();

    bool connection_done_ = false;
    smlt::Promise<bool> connection_established_;

    bool dial_modem() const;
    bool has_network_device() const;
};
