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

class SessionListScene:
    public smlt::Scene<SessionListScene>,
    public Menu<SessionListScene> {
public:
    friend class Menu<SessionListScene>;

    // Boilerplate
    SessionListScene(smlt::Window* window):
        smlt::Scene<SessionListScene>(window),
        Menu(this) {}

    void load() override;
    void update(float dt) override;
    void unload() override;

    /* Whenever we create a session, we push an ID onto this list s
     * we can ignore it when building the table. Bit hacky maybe */
    static std::set<int64_t> our_session_ids;

private:
    std::size_t page_number_ = 0;
    bool has_next_ = false;
    bool has_prev_ = false;

    smlt::ui::Label* message_ = nullptr;
    smlt::ui::Label* nobody_ = nullptr;   /* DC99: shown while the list is empty */
    bool rooms_full_ = false;
    smlt::ui::Label* title_ = nullptr;
    smlt::ui::Frame* game_frame_ = nullptr;
    smlt::ui::Label* connection_warning_ = nullptr;

    std::map<uint64_t, smlt::ui::Frame*> session_row_cache_;

    void build_menu_widgets();

    void rebuild_game_frame();
    void fetch_game_list();

    smlt::Promise<std::string> fetch_token_promise_;
    bool is_joining_session() const;
    bool is_ready_to_join() const;
    void join_session(uint64_t id);
    int64_t create_room();   /* DC99 */
    void host_room();

    smlt::optional<std::string> fetch_connect_token(const uint64_t session_id);

    smlt::Promise<bool> fetch_promise_;

    float time_since_last_check_ = 0.0f;

    smlt::TexturePtr selector_;
};
