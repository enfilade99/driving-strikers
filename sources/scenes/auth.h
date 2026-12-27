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

#include "../networking/network_manager.h"

class AuthScene:
    public smlt::Scene<AuthScene>,
    public Menu<AuthScene> {

public:
    friend class Menu<AuthScene>;

    // Boilerplate
    AuthScene(smlt::Window* window):
        smlt::Scene<AuthScene>(window),
        Menu(this) {}

    void load() override;
    void activate() override;
    void update(float dt) override;
    void unload() override;

private:
    /* DC99: asks for a name before the first time online */
    smlt::ui::Keyboard* keyboard_ = nullptr;
    float keyboard_wait_ = 0.0f;
    void ask_for_name();
    void connect();
    bool cancelled_ = false;
    const char* problem_ = "";    /* DC99: shown when it didn't work */

    enum AuthCodeStatus {
        AUTH_CODE_STATUS_READY,
        AUTH_CODE_STATUS_FAILED
    };

    bool signin_link_generated_ = false;
    smlt::Promise<AuthCodeStatus> signed_in_already_;

    smlt::ui::Label* title_ = nullptr;
    smlt::ui::Label* url_ = nullptr;

    void build_menu_widgets();

    bool refresh_auth_token();

    AuthCodeStatus generate_auth_code();
};


