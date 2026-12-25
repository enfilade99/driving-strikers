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
#include "../networking/common.h"

#include "base/menu.h"
#include "base/game_config_holder.h"
#include "../behaviours/car.h"
#include "messages.h"

enum LobbyMode {
    LOBBY_MODE_SERVER,
    LOBBY_MODE_CLIENT,
    LOBBY_MODE_PUBLIC_SERVER,
    LOBBY_MODE_PUBLIC_CLIENT,
};

enum LobbyState {
    LOBBY_STATE_CONNECTING,  /* Initializing the network */
    LOBBY_STATE_WAITING,     /* Waiting for the server */
    LOBBY_STATE_CONNECTED,    /* Connected */
    LOBBY_STATE_DISCONNECTED   /* Bad times */
};

/* Controls whether pings should be sent to the server to
 * notify that the host is still online. On Dreamcast we turn this
 * off during gameplay to avoid using bandwidth. This means that a host
 * will be undiscoverable while they are in game, which is unfortunate but
 * neccessary */
void set_game_discoverable(bool value);

void register_net_messages(smlt::network::NetworkManager& nm);

class GameLobbyScene :
    public smlt::Scene<GameLobbyScene>,
    public Menu<GameLobbyScene>,
    public GameConfigHolder {

public:
    friend class Menu<GameLobbyScene>;

    GameLobbyScene(smlt::Window* window):
        smlt::Scene<GameLobbyScene>(window),
        Menu(this) {}

    void load() override;
    void activate() override;
    void deactivate() override;

    void update(float dt) override;
    void unload() override;

private:
    void build_lobby_widgets();
    void initialize_networking();
    int64_t create_online_session();
    void set_lobby_state(LobbyState state);

    /* DC99: rooms on the match server. The first player is the leader and picks the settings */
    void build_actions(bool can_choose);
    void update_settings_choosers();
    int wanted_car_count() const;
    void on_leader_changed();
    void send_lobby_command(bool start);
    void update_leader(float dt, bool chat_active);
    bool leader_ = false;
    bool command_pending_ = false;
    bool starting_ = false;
    float command_resend_ = 0.0f;

    LobbyMode lobby_mode_ = LOBBY_MODE_SERVER;
    LobbyState lobby_state_ = LOBBY_STATE_CONNECTING;

    smlt::network::ConnectionProgress connection_status_;
    smlt::Promise<bool> netcode_promise_;

    smlt::ui::Label* title_ = nullptr;
    smlt::ui::Label* port_forward_ip_ = nullptr;

    struct PlayerRow {
        smlt::ui::Image* logo = nullptr;
        smlt::ui::Label* label = nullptr;
        smlt::ui::Label* home = nullptr;
        smlt::ui::Label* question = nullptr;
        smlt::ui::Label* away = nullptr;
    };

    PlayerRow player_rows_[4];

    smlt::ui::Frame* lobby_settings_ = nullptr;
    smlt::ui::Frame* stadium_chooser_ = nullptr;
    smlt::ui::Frame* home_team_chooser_ = nullptr;
    smlt::ui::Frame* away_team_chooser_ = nullptr;
    smlt::ui::Frame* match_type_chooser_ = nullptr;
    smlt::ui::Frame* length_chooser_ = nullptr;    /* DC99 */
    int wanted_minutes() const;

    smlt::ui::Frame* lobby_players_ = nullptr;
    netmsg::Platform player_platforms_[4] = {netmsg::PLATFORM_UNKNOWN};

    smlt::ui::Label* chat_title_ = nullptr;
    smlt::ui::Frame* chat_box_ = nullptr;

#ifdef QUICK_CHAT_ENABLED
    smlt::ui::Frame* quick_chat_dialog_ = nullptr;
    smlt::ui::Label* quick_chat_headings_[3] = {0};
    smlt::ui::Frame* quick_chat_panels_[3] = {0};
    int8_t quick_chat_current_panel_ = 0;
    smlt::ui::Label* quick_chat_first_items_[3] = {0};

    void update_quick_chat();
#else
    smlt::ui::Frame* chat_dialog_ = nullptr;
    smlt::ui::Label* chat_dialog_title_ = nullptr;
    smlt::ui::TextEntry* chat_entry_ = nullptr;    
#endif

    smlt::ui::Label* warning_ = nullptr;

    void build_chat_dialog(int vp_width, int vp_height, int rightx, int screen_margin);
    void set_chat_dialog_visible(bool show);

    void on_chat();
    void on_chat_done(const unicode& text);
    bool push_message(const netmsg::ChatMessage &msg, bool rebuild=true);
    void rebuild_chat();

    void on_game_config_changed(bool start_game=false);
    void on_client_connected(smlt::network::ClientID client_id, const uint8_t* user_data, uint32_t len);
    void on_client_disconnected(smlt::network::ClientID client_id, uint16_t idx, const uint8_t* user_data, uint32_t len);
    void on_disconnected();
    void update_match_type();

    smlt::sig::connection client_connected_conn_;
    smlt::sig::connection client_disconnected_conn_;
    smlt::sig::connection disconnected_conn_;
    smlt::sig::connection chat_entry_connection_;

    void handle_message_game_config(const netmsg::GameConfigMessage& msg);
    void reselect_chosen_teams();

    void rebuild_player_labels();

    bool is_server() const;
    bool is_online_game() const;

    void handle_messages_from_server();
    void handle_messages_from_clients();

    void set_platform_logo(int cid, netmsg::Platform p);

    netmsg::Platform determine_platform();

    bool game_config_message_received_ = false;

    bool receive_chat_message(const netmsg::ChatMessage& msg);

    smlt::FontPtr chat_font_;

    typedef std::vector<unicode> ChoiceList;
    std::map<smlt::ui::Widget*, ChoiceList> widget_choices_;

    std::shared_ptr<smlt::sig::Connection> chat_rebuild_signal_;

    float actions_disabled_ = 0.0f;

    /* Even though we send game config updates when things change,
     * we also send a regular sync every X seconds so that if anything goes
     * wrong the clients will synchronise to the correct state */
    bool game_started_ = false;
    constexpr static float time_between_config_syncs_ = 5.0f;
    float time_since_last_game_config_sync_ = 0.0f;
    void send_game_config_if_necessary(float dt);

    float time_till_next_matchmaker_update_ = 0.0f;
    smlt::thread::Future<void> matchmaker_update_;
    bool should_update_matchmaker(float dt, bool force=false);
    void notify_match_maker(const char* status, bool block=false);
};
