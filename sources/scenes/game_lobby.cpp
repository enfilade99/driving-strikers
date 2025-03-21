// Copyright (C) 2025 Reality Jump and LD2K
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <https://www.gnu.org/licenses/>.

#include <thread>
#include <mutex>

#include "game_lobby.h"
#include "../behaviours/car.h"
#include "../networking/network_manager.h"
#include "../networking/server.h"
#include "../networking/client.h"
#include "../networking/http/client.h"
#include "../networking/http/utils.h"
#include "../networking/netcode/netcode.h"
#include "../networking/nat/upnp.h"

#include "../options.h"
#include "config.h"
#include "cd_tracks.h"
#include "game.h"
#include "stadiums.h"
#include "session_list.h"
#include "../constants.h"

#include <simulant/threads/atomic.h>
#include <simulant/utils/json.h>

#define MEMORY_CHECKPOINT() \
    do { auto _app = smlt::get_platform(); \
    S_DEBUG("\nFREE: {0} ({1}:{2})\n\n", _app->available_ram_in_bytes(), __FILE__, __LINE__); } while(0)


#if !defined(__DREAMCAST__)
#undef MEMORY_CHECKPOINT
#define MEMORY_CHECKPOINT() do {} while(0)
#endif

/* FIXME:
 * - Disallow punctuation in the player name - particularly quotes (could break the JSON)
 * - Escape all JSON in POSTs
 */

static const smlt::Colour PLAYER_COLOURS [] = {
    smlt::Colour::YELLOW,
    smlt::Colour::RED,
    smlt::Colour::BLUE,
    smlt::Colour::GREEN
};

static const smlt::Colour OFF_WHITE = smlt::Colour(1.0f, 1.0f, 1.0f, 0.75f);

static const float JOY_SENSITIVITY = 0.25f;

static auto serialize_team = [](Team t) -> uint8_t {
    switch(t) {
        case TEAM_A: return 1;
        case TEAM_B: return 2;
        default: return 0;
    }
};

static auto deserialize_team = [](uint8_t t) -> Team {
    switch(t) {
    case 1: return TEAM_A;
    case 2: return TEAM_B;
    default: return TEAM_INVALID;
    }
};


static unicode format_name(const unicode& name) {
    if(name.length() > 10) {
        return name.slice((int32_t) 0, (int32_t) 7) + "...";
    }

    return name;
}

static smlt::thread::Mutex _ACTIVE_SESSION_MUTEX;
static int64_t _ACTIVE_SESSION = {-1};

void set_active_session(int64_t sid) {
    smlt::thread::Lock<smlt::thread::Mutex> lg(_ACTIVE_SESSION_MUTEX);
    _ACTIVE_SESSION = sid;
}

static int64_t active_session() {
    smlt::thread::Lock<smlt::thread::Mutex> lg(_ACTIVE_SESSION_MUTEX);
    return _ACTIVE_SESSION;
}

static smlt::thread::Atomic<bool> DISCOVERABLE = {false};

void set_game_discoverable(bool value) {
    DISCOVERABLE = value;
}


bool GameLobbyScene::should_update_matchmaker(float dt, bool force) {
    const static float UPDATE_SECONDS = 10;

    bool ret = (
        active_session() > -1 &&
        has_config() &&
        config->network_manager &&
        config->network_manager->has_server() &&
        DISCOVERABLE
    );

    if(!ret) {
        return false;
    }

    time_till_next_matchmaker_update_ -= dt;

    if(time_till_next_matchmaker_update_ < 0.0f || force) {
        time_till_next_matchmaker_update_ = UPDATE_SECONDS;
        return true;
    } else {
        return false;
    }
}

void GameLobbyScene::notify_match_maker(const char* status, bool block) {
    S_WARN("Notifying matchmaker of the session");

    if(!has_config() || !config->network_manager || active_session() < 0) {
        S_WARN("Skipping matchmaker update as things weren't as expected");
        return;
    }

    if(matchmaker_update_.is_valid()) {
        S_WARN("Skipping matchmaker update as previous update wasn't complete");
        return;
    }

    auto opts = get_options();

    smlt::http::RequestSettings settings;
    settings.timeout = 3;

    std::string url = _F("{0}://strikers.{1}/api/v1/games/driving-strikers/sessions/{2}/keep-alive/").format(
        opts->protocol(), opts->domain, active_session()
    );

    smlt::http::QueryParams params;
    smlt::http::Headers headers({
        {"X-Reality-Jump-Token", opts->auth_token},
        {"Content-Type", "application/json"}
    });

    auto json = _F("{\"player_count\": {0}, \"status\": \"{1}\"}").format(
        (config->network_manager->server()->client_count() + 1), status
    );

    if(block) {
        S_WARN("Updating matchmaker");
        smlt::http::post(url, params, json, headers, settings);
        S_WARN("Matchmaker updated");
    } else {
        matchmaker_update_ = smlt::thread::async([=]() {
            S_WARN("Updating matchmaker");
            smlt::http::post(url, params, json, headers, settings);
            S_WARN("Matchmaker updated");
            matchmaker_update_ = smlt::thread::Future<void>();
        });
    }
}

int64_t GameLobbyScene::create_online_session() {
    int64_t sid = -1;
    if(active_session() > -1) {
        S_INFO("Not creating session as one is already active");
        sid = active_session();
    } else {
        auto opts = get_options();

        std::string private_key = "[";
        for(int i = 0; i < 32; ++i) {
            private_key += _F("{0}").format(int(config->network_manager->config->private_key[i]));
            if(i < 32 - 1) {
                private_key += ", ";
            }
        }
        private_key += "]";

        uint32_t timestamp = time(NULL);

        std::string payload = _F("{\"username\": \"{0}\", ").format(smlt::network::json_escape(opts->player_name.encode()));
        payload += "\"player_count\": 1, ";
        payload += _F("\"protocol_id\": {0}, ").format(config->network_manager->config->protocol_id);
        payload += _F("\"uid\": {0}, ").format(config->network_manager->uid());
        payload += _F("\"private_key\": {0}, ").format(private_key);
        payload += _F("\"port\": {0}, ").format(NETWORK_PORT);
        payload += _F("\"timestamp\": {0}}").format(timestamp);

        auto resp = smlt::http::post(
            _F("{0}://strikers.{1}/api/v1/games/driving-strikers/sessions/").format(opts->protocol(), opts->domain),
            smlt::http::QueryParams(),
            payload,
            smlt::http::Headers({
                {"X-Reality-Jump-Token", opts->auth_token},
                {"Content-Type", "application/json"}
            })
        );

        /* FIXME: 204? */
        if(resp.second != smlt::http::HTTP_NO_ERROR || resp.first.status_code != 200) {
            S_ERROR("Error creating online session");
            return -1;
        }

        auto json = smlt::json_parse(resp.first.content);

        sid = json["id"]->to_int().value_or(-1);
    }

    assert(sid > -1);
    if(sid == -1) {
        S_ERROR("Invalid session ID");
        return -1;
    }

    /* Store our session in the global list */
    SessionListScene::our_session_ids.insert(sid);

    return sid;
}

void GameLobbyScene::load() {
    MEMORY_CHECKPOINT();

    /* Ensure we're always discoverable at the lobby */
    set_game_discoverable(true);

    netcode_log_level(NETCODE_LOG_LEVEL_DEBUG);

    lobby_mode_ = get_load_arg<LobbyMode>(0);

    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    MEMORY_CHECKPOINT();

    build_lobby_widgets();
    MEMORY_CHECKPOINT();

    smlt::cr_yield();

    S_INFO("Finished constructing lobby widgets");

    /* Restore the session ID, which would in turn trigger the ping
         * thread */
    if(has_config()) {
        assert(config);
        assert(config->network_manager);

        /* We need to rebuild the chat messages from the config */
        for(auto& msg: config->chat_messages_) {
            push_message(msg, false);  /* Don't rebuild */

            /* Tell the clients about this message again! */
            if(is_server()) {
                config->network_manager->server()->send(netmsg::ChatMessage::MessageID, msg);
            }
        }

        rebuild_chat();  /* Rebuild now */

        MEMORY_CHECKPOINT();

        set_lobby_state(LOBBY_STATE_CONNECTED);
    } else {
        set_active_session(-1);
        set_config(GameConfig());

        switch(lobby_mode_) {
            case LOBBY_MODE_SERVER:
                config->type = GAME_TYPE_NETWORK_SERVER;
            break;
            case LOBBY_MODE_PUBLIC_SERVER:
                config->type = GAME_TYPE_ONLINE_SERVER;
            break;
            case LOBBY_MODE_CLIENT:
                config->type = GAME_TYPE_NETWORK_CLIENT;
            break;
            case LOBBY_MODE_PUBLIC_CLIENT:
                config->type = GAME_TYPE_ONLINE_CLIENT;
            break;
        }

        MEMORY_CHECKPOINT();
        message_box(
            _T("Hold tight! Booting up the network!"),
            "Connecting to Server",
            MESSAGE_BOX_TYPE_MODAL
        );
        MEMORY_CHECKPOINT();
        initialize_networking();
        MEMORY_CHECKPOINT();
    }

    if(config->type == GAME_TYPE_ONLINE_SERVER || config->type == GAME_TYPE_NETWORK_SERVER) {
        smlt::network::IPAddress ip;

        auto nm = config->network_manager;
        if(nm && nm->server()) {
            ip = nm->server()->local_address().value_or(smlt::network::IPAddress());
        }

        port_forward_ip_ = overlay_->ui->new_widget_as_label(
            ip.to_string()
        );

        port_forward_ip_->set_font("Kanit", 20 * ui_scale(), smlt::FONT_WEIGHT_NORMAL);
        port_forward_ip_->set_anchor_point(1.0f, 1.0f);
        port_forward_ip_->move_to(window->width() - 8, window->height() - 8);
    }

    smlt::cr_yield();

    /* Reset the teams to ? */
    for(int i = 0; i < 4; ++i) {
        assert(i < 4);
        config->car_configs[i].team = TEAM_INVALID;
    }

    MEMORY_CHECKPOINT();

    std::vector<MenuAction> actions;

    actions.push_back(MenuAction{'X', _T("CHAT"), "X", std::bind(&GameLobbyScene::on_chat, this)});

    if(lobby_mode_ == LOBBY_MODE_PUBLIC_SERVER || lobby_mode_ == LOBBY_MODE_SERVER) {
        actions.push_back(MenuAction{'Y', _T("PLAY!"), "Y", [&](){}});
        actions.push_back(MenuAction{'A', _T("CHANGE"), "Fire1", [&](){}});
    }

    actions.push_back(MenuAction{'B', _T("CANCEL"), "Fire2", [&](){
        message_box(
            _T("Are you sure you want to\n finish the game?"),
            "End the online game?", MESSAGE_BOX_TYPE_OK_CANCEL
        ).then([&](MessageBoxResult result) {
            if(result == MESSAGE_BOX_RESULT_OK) {
                if(active_session() > -1) {
                    notify_match_maker("FINISHED", true);
                    set_active_session(-1);
                }

                if(!has_config() || (config->type == GAME_TYPE_ONLINE_SERVER || config->type == GAME_TYPE_ONLINE_CLIENT)) {
                    scenes->activate("session_list");
                } else {
                    scenes->activate("online");
                }
            }
        });
     }});

    set_menu_actions(actions);
    MEMORY_CHECKPOINT();
}

void GameLobbyScene::on_chat_done(const unicode& text) {
    /* Make sure unicode strings don't overflow the buffer */

    if(!text.empty()) {
        auto opts = get_options();
        unicode name = (is_online_game()) ? opts->username : opts->player_name;

        netmsg::ChatMessage msg;

        /* We can send up to 64 bytes as a chat message, but for unicode
         * that can be fewer than 64 chars so we truncate here */
        std::string name_s = truncate_and_encode(name, sizeof(msg.user));
        std::string text_s = truncate_and_encode(text, sizeof(msg.message));

        auto rgen = smlt::RandomGenerator();
        auto& nm = config->network_manager;

        msg.id = rgen.int_in_range(1, std::numeric_limits<int32_t>::max() - 1);
        msg.timestamp = smlt::get_app()->time_keeper->now_in_us();

        strncpy((char*) msg.user, name_s.c_str(), 32);
        strncpy((char*) msg.message, text_s.c_str(), sizeof(msg.message));

        if(!is_server()) {
            for(int i = 0; i < 10; ++i) {
                nm->client()->send(netmsg::ChatMessage::MessageID, msg);
            }

            /* Hackity hack! Messages are ordered by *host* time, not client
             * and we don't know what that is until they "bounce back", so
             * here we just add 1 to the last message timestamp until it gets
             * updated by the host */
            if(!config->chat_messages_.empty()) {
                auto last_message = config->chat_messages_.back();
                msg.timestamp = last_message.timestamp + 1;
            }

            push_message(msg);
        } else {
            // Send a few times, to make sure it gets through
            for(int i = 0; i < 3; ++i) {
                nm->server()->send(netmsg::ChatMessage::MessageID, msg);
            }
            push_message(msg);
        }
    }

    input->stop_text_input();
    set_chat_dialog_visible(false);
}

void GameLobbyScene::on_chat() {
    /* We can only chat when we're connected */
    if(lobby_state_ != LOBBY_STATE_CONNECTED) {
        return;
    }

#if QUICK_CHAT_ENABLED

    if(quick_chat_dialog_->is_visible()) {
        return;
    }

    set_chat_dialog_visible(true);

#else

    if(input->text_input_active()) {
        return;
    }

    if(input->start_text_input()) {
        // We have an onscreen keyboard
        assert(input->onscreen_keyboard_active());

        /* FIXME: Should this happen automatically? */
        input->onscreen_keyboard->signal_cancelled().connect([=]() {
            input->stop_text_input();
        });

        input->onscreen_keyboard->signal_done().connect(
            std::bind(&GameLobbyScene::on_chat_done, this, std::placeholders::_1
        ));
    } else {
        set_chat_dialog_visible(true);
    }

#endif

    hide_buttons();
}

void GameLobbyScene::set_chat_dialog_visible(bool show) {
#if QUICK_CHAT_ENABLED
    assert(quick_chat_dialog_);
    quick_chat_dialog_->set_visible(show);
#else
    assert(chat_entry_);
    assert(chat_dialog_);

    chat_entry_->set_text("");
    chat_dialog_->set_visible(show);
#endif
}

void GameLobbyScene::activate() {
    initialize_music("Music[Lobby]");

    /* We might have players from the previous game, so
     * repopulate everything */
    MEMORY_CHECKPOINT();

    rebuild_player_labels();

    MEMORY_CHECKPOINT();

    on_game_config_changed();

    MEMORY_CHECKPOINT();

    set_game_discoverable(true);
}

void GameLobbyScene::deactivate() {
#ifdef __DREAMCAST__
    cdrom_cdda_pause();
#endif

    chat_entry_connection_.disconnect();

    S_WARN("Done");
}

void GameLobbyScene::set_platform_logo(int player_idx, netmsg::Platform p) {
    auto name = netmsg::platform_to_string(p);
    auto tex = smlt::get_app()->shared_assets->find_texture(name);
    if(!tex) {
        if(p == netmsg::PLATFORM_UNKNOWN) {
            S_ERROR("Unknown logo is missing!");
            return;
        }
        set_platform_logo(player_idx, netmsg::PLATFORM_UNKNOWN);
        return;
    }

    player_rows_[player_idx].logo->set_background_image(tex);

    /* FIXME:! Setting background image doesn't force a rebuild? */
    player_rows_[player_idx].logo->set_text("1");
    player_rows_[player_idx].logo->set_text("");
}

netmsg::Platform GameLobbyScene::determine_platform() {
    auto platform = smlt::get_platform()->name();
    if(platform == "dreamcast") {
        return netmsg::PLATFORM_DREAMCAST;
    } else if(platform == "linux") {
        return netmsg::PLATFORM_LINUX;
    } else if(platform == "windows") {
        return netmsg::PLATFORM_WINDOWS;
    } else if(platform == "osx") {
        return netmsg::PLATFORM_APPLE;
    } else if(platform == "psp") {
        return netmsg::PLATFORM_PSP;
    } else if(platform == "android") {
        return netmsg::PLATFORM_ANDROID;
    }

    return netmsg::PLATFORM_UNKNOWN;
}

bool GameLobbyScene::receive_chat_message(const netmsg::ChatMessage& msg) {
    S_INFO("Received chat message: {0}", msg.id);
    return push_message(msg);
}

void GameLobbyScene::handle_messages_from_clients() {
    auto& nm = config->network_manager;

    smlt::optional<smlt::network::MessageTypeID> pid;

    for(auto cid: nm->server()->client_ids()) {
        /* Keep looking to see if we have any messages */
        while((pid = nm->server()->peek(cid))) {
            /* If we do, grab the ID */
            smlt::network::MessageTypeID mid = pid.value();

            /* Depending on the message ID, read the message */
            switch(mid) {
            case netmsg::ClientConfigMessage::MessageID: {
                auto message = nm->server()->receive<netmsg::ClientConfigMessage>(cid, nullptr);
                if(message) {
                    auto idx = nm->server()->client_index(cid);
                    if(idx < 3) {
                        player_platforms_[1 + idx] = message->platform;
                        set_platform_logo(1 + idx, message->platform);

                        /* Update all the clients with the new data */
                        on_game_config_changed();
                    }
                } else {
                    S_ERROR("Couldn't parse ClientConfigMessage");
                }
            } break;
            case netmsg::ChatMessage::MessageID: {
                auto message = nm->server()->receive<netmsg::ChatMessage>(cid, nullptr);
                if(message) {
                    auto msg = message.value();

                    /* We override the timestamp from clients, because what do they know? */
                    msg.timestamp = smlt::get_app()->time_keeper->now_in_us();

                    if(receive_chat_message(msg) && is_server()) {
                        /* If we're the server, relay this back to the clients */
                        for(int i = 0; i < 10; ++i) {
                            config->network_manager->server()->send(netmsg::ChatMessage::MessageID, msg);
                        }
                    }
                } else {
                    S_ERROR("Couldn't parse ChatMessage");
                }
            } break;
            case netmsg::ClientTeamChangeMessage::MessageID: {
                auto message = nm->server()->receive<netmsg::ClientTeamChangeMessage>(cid, nullptr);
                if(message) {
                    auto msg = message.value();
                    auto id = nm->server()->client_index(cid) + 1;
                    assert(id >= 0 && id < 4);
                    auto& client_config = config->car_configs[id];
                    client_config.team = deserialize_team(msg.selected_team);
                    reselect_chosen_teams();
                }
            } break;
            default:
                S_INFO("Ignoring unknown message type {0} from {1}", mid, cid);
                nm->server()->skip(cid);
                break;
            }
        }
    }
}

void GameLobbyScene::handle_messages_from_server() {
    auto& nm = config->network_manager;

    smlt::optional<smlt::network::MessageTypeID> pid;

    /* Keep looking to see if we have any messages */
    while((pid = nm->client()->peek())) {
        /* If we do, grab the ID */
        smlt::network::MessageTypeID mid = pid.value();

        /* Depending on the message ID, read the message */
        switch(mid) {
        case netmsg::GameConfigMessage::MessageID: {
            auto message = nm->client()->receive<netmsg::GameConfigMessage>(nullptr);
            if(message) {
                if(!game_config_message_received_) {
                    /* First time we've received this, send back our
                     * additional info */

                    netmsg::ClientConfigMessage msg;
                    msg.platform = determine_platform();
                    nm->client()->send(netmsg::ClientConfigMessage::MessageID, msg);
                }
                handle_message_game_config(message.value());

                /* If we were waiting for the host, we can do stuff now! */
                if(lobby_state_ == LOBBY_STATE_WAITING) {
                    set_lobby_state(LOBBY_STATE_CONNECTED);
                    cancel_message_box();
                }
            } else {
                S_ERROR("Couldn't parse GameConfigMessage");
            }
        } break;
        case netmsg::ChatMessage::MessageID: {
            auto message = nm->client()->receive<netmsg::ChatMessage>(nullptr);
            if(message) {
                auto msg = message.value();
                receive_chat_message(msg);
            } else {
                S_ERROR("Couldn't parse ChatMessage");
            }
        } break;
        case netmsg::GameReadyMessage::MessageID:
        case netmsg::SnapshotMessage::MessageID:  // Ignore this
            nm->client()->skip();
            break;
        default:
            S_INFO("Ignoring unknown message type: {0}", mid);
            nm->client()->skip();
            break;
        }
    }
}

void GameLobbyScene::set_lobby_state(LobbyState state) {
    if(state == lobby_state_) {
        return;
    }

    auto prev_state = lobby_state_;

    lobby_state_ = state;

    if(state == LOBBY_STATE_CONNECTED || state == LOBBY_STATE_DISCONNECTED) {
        cancel_message_box();
        netcode_promise_ = smlt::Promise<bool>();  // Reset the promise, we're all done!
    }

    /* FAILED! */
    if(state == LOBBY_STATE_DISCONNECTED) {
        S_ERROR("Something went wrong initializing the connection");
        message_box(
            "There was an error starting the network system",
            "Connection Error",
            MESSAGE_BOX_TYPE_OK
        ).then([&](MessageBoxResult) {
            if(is_online_game()) {
                scenes->activate("session_list");
            } else {
                scenes->activate("online");
            }
        });
        return;
    }

    if(state == LOBBY_STATE_CONNECTED && prev_state == LOBBY_STATE_CONNECTING) {
        auto& nm = config->network_manager;

        /* We've started successfully! */
        if(nm->has_server()) {
            /* If we're a server, we set our own name into this one */
            auto opts = get_options();
            player_rows_[0].label->set_text(format_name((is_online_game()) ? opts->username : opts->player_name));
            player_rows_[0].label->set_text_colour(PLAYER_COLOURS[0]);
            player_platforms_[0] = determine_platform();
            set_platform_logo(0, player_platforms_[0]);

            client_connected_conn_ = nm->server()->signal_client_connected().connect(
                std::bind(&GameLobbyScene::on_client_connected, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3)
            );

            client_disconnected_conn_ = nm->server()->signal_client_disconnected().connect(
                std::bind(&GameLobbyScene::on_client_disconnected, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3, std::placeholders::_4)
            );

            S_INFO("Watching for clients");
        } else {
            assert(nm->has_client());

            /* We set the status to waiting while we wait for the server */
            set_lobby_state(LOBBY_STATE_WAITING);
            message_box(_T("Waiting for the host!\n\n This may take a few minutes\n if they're already playing a game."), "Nearly ready!", MESSAGE_BOX_TYPE_MODAL);

            if(!disconnected_conn_.is_connected()) {
                disconnected_conn_ = nm->client()->signal_disconnected().connect(
                    std::bind(&GameLobbyScene::on_disconnected, this)
                );
            }
        }
    }
}

#ifdef QUICK_CHAT_ENABLED
void GameLobbyScene::update_quick_chat() {
    if(quick_chat_dialog_ && quick_chat_dialog_->is_visible()) {
        if(input->axis_was_pressed("LTrigger")) {
            quick_chat_dialog_->unpack_child(quick_chat_panels_[quick_chat_current_panel_], smlt::ui::CHILD_CLEANUP_RETAIN);
            quick_chat_panels_[quick_chat_current_panel_]->set_visible(false);
            quick_chat_current_panel_--;
            if(quick_chat_current_panel_ < 0) {
                quick_chat_current_panel_ += 3;
            }
            quick_chat_dialog_->pack_child(quick_chat_panels_[quick_chat_current_panel_]);
            quick_chat_panels_[quick_chat_current_panel_]->set_visible(true);
            quick_chat_headings_[quick_chat_current_panel_]->focus();
        } else if(input->axis_was_pressed("RTrigger")) {
            quick_chat_dialog_->unpack_child(quick_chat_panels_[quick_chat_current_panel_], smlt::ui::CHILD_CLEANUP_RETAIN);
            quick_chat_panels_[quick_chat_current_panel_]->set_visible(false);
            quick_chat_current_panel_ = (quick_chat_current_panel_ + 1) % 3;
            quick_chat_dialog_->pack_child(quick_chat_panels_[quick_chat_current_panel_]);
            quick_chat_panels_[quick_chat_current_panel_]->set_visible(true);
            quick_chat_headings_[quick_chat_current_panel_]->focus();
        } else if(input->axis_was_pressed("Horizontal")) {
            auto focused = quick_chat_first_items_[quick_chat_current_panel_]->focused_in_chain();
            if(focused) {
                if(input->axis_value_hard("Horizontal") > 0) {
                    focused->focus_next_in_chain();
                } else {
                    focused->focus_previous_in_chain();
                }
            } else {
                quick_chat_first_items_[quick_chat_current_panel_]->focus();
            }

        } else if(input->axis_was_pressed("Vertical")) {
            auto focused = quick_chat_first_items_[quick_chat_current_panel_]->focused_in_chain();
            if(focused) {
                for(int k = 0; k < 2; ++k) {
                    auto next = input->axis_value_hard("Vertical") > 0 ? focused->previous_in_focus_chain() : focused->next_in_focus_chain();
                    if(next) {
                        focused = next;
                    } else {
                        break;
                    }
                }

                focused->focus();
            } else {
                quick_chat_first_items_[quick_chat_current_panel_]->focus();
            }

        } else if(input->axis_was_pressed("Fire1")) {
            auto focused = quick_chat_first_items_[quick_chat_current_panel_]->focused_in_chain();
            if(focused) {
                on_chat_done(focused->text());
            }
        }
    }
}
#endif

void GameLobbyScene::update(float dt) {
    if(!is_active()){
        return;
    }

    if(handle_message_box_input()) {
        return;
    }

    if(update_transition(dt)) {
        return;
    }

#ifdef QUICK_CHAT_ENABLED
    update_quick_chat();
#endif

    /* Hack: When the keyboard changes to being invisible, this
     * gives us a little time before the actions are enabled again! Otherwise
     * cancelling the keyboard immediately also activates "back" */
    actions_disabled_ = std::max(actions_disabled_ - dt, 0.0f);
    if(input->text_input_active()) {
        actions_disabled_ = 0.25f;
    }

    if(actions_disabled_) {
        return;
    }

    if(!is_message_box_active()) {
        show_buttons();

        if(home_team_chooser_) {
            bool ok = home_team_chooser_->packed_children().back()->text() != away_team_chooser_->packed_children().back()->text();
            show_button('Y', ok);
        }
    }

    check_actions();

    if(should_update_matchmaker(dt)) {
        notify_match_maker("LOBBY");
    }

    if(netcode_promise_.is_initialized()) {
        if(netcode_promise_.is_ready()) {
            if(connection_status_.status == smlt::network::CONNECTION_STATUS_READY) {
                set_lobby_state(LOBBY_STATE_CONNECTED);

                if(lobby_mode_ == LOBBY_MODE_PUBLIC_SERVER) {

                    /* Attempt to enable port-forwarding automatically */
                    auto upnp = smlt::network::upnp_discover();
                    auto opts = get_options();
                    if (upnp && opts->upnp_enabled) {
                        S_INFO("Found upnp server at {0}", upnp->service_url());
                        auto rule_id = upnp->forward_port(smlt::network::PROTOCOL_TYPE_UDP,
                                                          30099,
                                                          "DrivingStrikers");
                        if(rule_id < 0) {
                            /* We tried to forward the port, but it failed, so let's reset the upnp server pointer
                             * and display a message box explaining that port forwarding must be configured */
                            upnp.reset();

                            S_ERROR("Attempted to create a UPNP rule but it failed");
                        } else {
                            /* Maintain the UPNP pointer, and make sure when the game shuts down, we
                             * remove the rule. FIXME: This will result in multiple upnp instances :( */
                            smlt::get_app()->signal_shutdown().connect([upnp, rule_id]() {
                                S_INFO("Removing UPNP forwarding rule");
                                upnp->remove_forwarding_rule(rule_id);
                            });
                        }
                    } else {
                        S_WARN("No UPNP server found");
                    }

                    set_active_session(create_online_session());

                    if(active_session() == -1) {
                        message_box(
                            _T("Failed to create an online session"),
                            "Game creation failed"
                        ).then([&](MessageBoxResult) {
                            scenes->activate("menu");
                        });
                    }
                }
            } else {
                set_lobby_state(LOBBY_STATE_DISCONNECTED);
            }
        } else {
            cancel_message_box();
            /* Still waiting, just update the message box */
            if(connection_status_.status == smlt::network::CONNECTION_STATUS_CONNECTING) {
                message_box(_T("Dialling a connection to the Internet"), "Establishing a Connection!", MESSAGE_BOX_TYPE_MODAL);
            } else if(connection_status_.status == smlt::network::CONNECTION_STATUS_INITIALIZING) {
                message_box(_T("Getting ready to connect"), "Establishing a Connection!", MESSAGE_BOX_TYPE_MODAL);
            } else if(connection_status_.status == smlt::network::CONNECTION_STATUS_CONNECTED) {
                message_box(_T("Connected! Waiting for services..."), "Establishing a Connection!", MESSAGE_BOX_TYPE_MODAL);
            } else {
                message_box(_T("Charging the main deflector..."), "Establishing a Connection!", MESSAGE_BOX_TYPE_MODAL);
            }
        }
    }

    auto& nm = config->network_manager;

    if(lobby_state_ == LOBBY_STATE_CONNECTED || lobby_state_ == LOBBY_STATE_WAITING) {
        /* We can start sending and receiving stuff! */

        bool chat_active = input->text_input_active();
#ifdef QUICK_CHAT_ENABLED
        chat_active = quick_chat_dialog_ && quick_chat_dialog_->is_visible();
#endif

        if(!chat_active && (input->axis_was_pressed("Horizontal") && std::abs(input->axis_value("Horizontal"))) > JOY_SENSITIVITY) {
            auto i = 0;
            if(!is_server()) {
                auto my_client_id = nm->client()->id();
                auto my_config = std::find_if(std::begin(config->car_configs), std::end(config->car_configs), [=](CarConfig& config) -> bool {
                    return config.client_id == my_client_id;
                });

                if(my_config != std::end(config->car_configs)) {
                    i = std::distance(std::begin(config->car_configs), my_config);
                }
            }

            assert(i < 4);

            auto home_teams = std::count_if(std::begin(config->car_configs), std::end(config->car_configs), [=](CarConfig& config) -> bool {
                return config.team == TEAM_A;
            });

            auto away_teams = std::count_if(std::begin(config->car_configs), std::end(config->car_configs), [=](CarConfig& config) -> bool {
                return config.team == TEAM_B;
            });

            int max_cars_per_team = config->car_count / 2;
            bool team_changed = false;
            if(input->axis_value_hard("Horizontal") < 0) {
                if(config->car_configs[i].team == TEAM_INVALID) {
                    if(home_teams < max_cars_per_team) {
                        config->car_configs[i].team = TEAM_A;
                        team_changed = true;
                    }
                } else if(config->car_configs[i].team == TEAM_B) {
                    config->car_configs[i].team = TEAM_INVALID;
                    team_changed = true;
                }
            } else if(input->axis_value_hard("Horizontal") > 0){
                assert(i < 4);

                if(config->car_configs[i].team == TEAM_INVALID) {
                    if(away_teams < max_cars_per_team) {
                        config->car_configs[i].team = TEAM_B;
                        team_changed = true;
                    }
                } else if(config->car_configs[i].team == TEAM_A) {
                    config->car_configs[i].team = TEAM_INVALID;
                    team_changed = true;
                }
            }

            if(team_changed) {
                rebuild_player_labels();
                /* If we're on a client, send the clients new team */
                if(!is_server()) {
                    netmsg::ClientTeamChangeMessage msg;
                    msg.selected_team = serialize_team(config->car_configs[i].team);

                    for(int i = 0; i < 10; ++i) {
                        nm->client()->send(netmsg::ClientTeamChangeMessage::MessageID, msg);
                    }
                }

                on_game_config_changed();
            }
        }

        if(nm->has_client()) {
            /* We're a client, we just need to watch for config changes */
            handle_messages_from_server();
        } else if(nm->has_server()) {

            // Regular game config syncing
            send_game_config_if_necessary(dt);

            handle_messages_from_clients();

            if(!chat_active && input->axis_was_pressed("Vertical")) {
                auto v = input->axis_value("Vertical");
                if(v < -JOY_SENSITIVITY) {
                    stadium_chooser_->focused_in_chain()->focus_next_in_chain();
                } else if(v > JOY_SENSITIVITY) {
                    stadium_chooser_->focused_in_chain()->focus_previous_in_chain();
                }
            }

            /* Handle cycling the options for the focused row */
            if(!chat_active && input->axis_was_pressed("Fire1")) {
                smlt::ui::Widget* focused_widget = stadium_chooser_->focused_in_chain();
                smlt::ui::Frame* focused = dynamic_cast<smlt::ui::Frame*>(focused_widget);
                if(focused) {
                    const auto& choices = widget_choices_.at(focused);
                    smlt::ui::Widget* child = (focused->packed_children().empty()) ? nullptr : focused->packed_children().at(1);
                    if(child) {
                        auto text = child->text();
                        auto index = std::distance(choices.begin(), std::find(choices.begin(), choices.end(), text.encode()));
                        index = (index + 1) % choices.size();
                        text = choices.at(index);
                        child->set_text(text);
                        on_game_config_changed();
                        update_match_type();
                        rebuild_player_labels();
                    }
                }
            }

            if(button_is_visible('Y') && input->axis_was_pressed("Y")) {
                hide_buttons();
                message_box(_T("Ready to Play?"), "", MESSAGE_BOX_TYPE_YES_NO).then([=](const MessageBoxResult& result) {
                    if(result != MESSAGE_BOX_RESULT_OK) {
                        /* Don't do anything! */
                        show_buttons();
                        return;
                    }

                    /* No longer watch for new players, game is finalized */
                    client_connected_conn_.disconnect();
                    client_disconnected_conn_.disconnect();

                    /* Distribute the teams equally */
                    auto home_teams = std::count_if(std::begin(config->car_configs), std::end(config->car_configs), [=](CarConfig& config) -> bool {
                        return config.team == TEAM_A;
                    });

                    auto away_teams = std::count_if(std::begin(config->car_configs), std::end(config->car_configs), [=](CarConfig& config) -> bool {
                        return config.team == TEAM_B;
                    });

                    int max_cars = config->car_count / 2;
                    for(int i = 0; i < config->car_count; ++i) {
                        auto& cfg = config->car_configs[i];

                        if(cfg.team == TEAM_INVALID) {
                            if(home_teams < max_cars) {
                                cfg.team = TEAM_A;
                                home_teams++;
                            } else if(away_teams < max_cars){
                                cfg.team = TEAM_B;
                                away_teams++;
                            } else {
                                assert(0 && "This is bad");
                            }
                        }
                    }

                    /* Tell the clients to start */
                    on_game_config_changed(true);

                    config->car_configs[0].game_controller = GAME_CONTROLLER_PLAYER;
                    int i = 1;

                    auto cids = nm->server()->client_ids();

                    for(auto cid: cids) {
                        assert(i < 4);

                        config->car_configs[i].game_controller = GAME_CONTROLLER_NETWORK;
                        config->car_configs[i].client_id = cid;
                        ++i;
                    }

                    while(i++ < 4) {
                        config->car_configs[i].game_controller = GAME_CONTROLLER_AI;
                        config->car_configs[i].client_id = -1;
                    }

                    notify_match_maker("IN_GAME", true);
                    scenes->activate("loading");
                });
            }
        }
    }
}

void GameLobbyScene::unload() {
    client_connected_conn_.disconnect();
    client_disconnected_conn_.disconnect();
    disconnected_conn_.disconnect();
}

static smlt::network::NetworkStream concat(const smlt::network::NetworkStream& s1, const smlt::network::NetworkStream& s2) {
    auto ret = s1;
    ret.insert(ret.end(), s2.begin(), s2.end());
    return ret;
}

void GameLobbyScene::initialize_networking() {
    set_lobby_state(LOBBY_STATE_CONNECTING);

    config->network_manager = smlt::network::NetworkManager::create();


    /* Register serializers */
    config->network_manager->serialization->register_serializer<netmsg::GameConfigMessage>(
        [](const netmsg::GameConfigMessage& msg) -> smlt::network::NetworkStream {
            const uint8_t* stadium_name = (const uint8_t*) &msg.stadium_name;
            const uint8_t* home_team = (const uint8_t*) &msg.home_team;
            const uint8_t* away_team = (const uint8_t*) &msg.away_team;
            const uint8_t* public_game = (const uint8_t*) &msg.public_game;
            const uint8_t* player_count = (const uint8_t*) &msg.player_count;
            const uint8_t* game_time_in_seconds = (const uint8_t*) &msg.game_time_in_seconds;
            const uint8_t* player_client_ids = (const uint8_t*) msg.player_client_ids;
            const uint8_t* player_name0 = (const uint8_t*) &msg.player_name0;
            const uint8_t* player_name1 = (const uint8_t*) &msg.player_name1;
            const uint8_t* player_name2 = (const uint8_t*) &msg.player_name2;
            const uint8_t* player_name3 = (const uint8_t*) &msg.player_name3;
            const uint8_t* player_platform0 = (const uint8_t*) &msg.player_platform0;
            const uint8_t* player_platform1 = (const uint8_t*) &msg.player_platform1;
            const uint8_t* player_platform2 = (const uint8_t*) &msg.player_platform2;
            const uint8_t* player_platform3 = (const uint8_t*) &msg.player_platform3;
            const uint8_t* player_team0 = (const uint8_t*) &msg.player_team0;
            const uint8_t* player_team1 = (const uint8_t*) &msg.player_team1;
            const uint8_t* player_team2 = (const uint8_t*) &msg.player_team2;
            const uint8_t* player_team3 = (const uint8_t*) &msg.player_team3;
            const uint8_t* start_game = (const uint8_t*) &msg.start_game;
            const uint8_t* car_count = (const uint8_t*) &msg.car_count;

            auto ret = smlt::network::NetworkStream(stadium_name, stadium_name + 32);
            ret = concat(ret, smlt::network::NetworkStream(home_team, home_team + 3));
            ret = concat(ret, smlt::network::NetworkStream(away_team, away_team + 3));
            ret = concat(ret, smlt::network::NetworkStream(public_game, public_game + 1));
            ret = concat(ret, smlt::network::NetworkStream(player_count, player_count + 1));
            ret = concat(ret, smlt::network::NetworkStream(game_time_in_seconds, game_time_in_seconds + 2));

            ret = concat(ret, smlt::network::NetworkStream(player_client_ids, player_client_ids + 4));

            ret = concat(ret, smlt::network::NetworkStream(player_name0, player_name0 + 32));
            ret = concat(ret, smlt::network::NetworkStream(player_name1, player_name1 + 32));
            ret = concat(ret, smlt::network::NetworkStream(player_name2, player_name2 + 32));
            ret = concat(ret, smlt::network::NetworkStream(player_name3, player_name3 + 32));

            ret = concat(ret, smlt::network::NetworkStream(player_platform0, player_platform0 + 1));
            ret = concat(ret, smlt::network::NetworkStream(player_platform1, player_platform1 + 1));
            ret = concat(ret, smlt::network::NetworkStream(player_platform2, player_platform2 + 1));
            ret = concat(ret, smlt::network::NetworkStream(player_platform3, player_platform3 + 1));

            ret = concat(ret, smlt::network::NetworkStream(player_team0, player_team0 + 1));
            ret = concat(ret, smlt::network::NetworkStream(player_team1, player_team1 + 1));
            ret = concat(ret, smlt::network::NetworkStream(player_team2, player_team2 + 1));
            ret = concat(ret, smlt::network::NetworkStream(player_team3, player_team3 + 1));

            ret = concat(ret, smlt::network::NetworkStream(start_game, start_game + 1));
            ret = concat(ret, smlt::network::NetworkStream(car_count, car_count + 1));
            return ret;
        },

        [](const smlt::network::NetworkStream& stream) -> netmsg::GameConfigMessage {
            netmsg::GameConfigMessage msg;

            const char* ptr = (const char*) &stream[0];
            std::strncpy((char*) msg.stadium_name, ptr, 32);
            ptr += 32;

            std::strncpy((char*) msg.home_team, ptr, 3);
            ptr += 3;

            std::strncpy((char*) msg.away_team, ptr, 3);
            ptr += 3;

            std::memcpy((char*) &msg.public_game, ptr++, 1);
            std::memcpy((char*) &msg.player_count, ptr++, 1);

            std::memcpy((char*) &msg.game_time_in_seconds, ptr, 2);
            ptr += 2;

            std::memcpy((char*) &msg.player_client_ids, ptr, 4);
            ptr += 4;

            std::strncpy((char*) msg.player_name0, ptr, 32);
            ptr += 32;

            std::strncpy((char*) msg.player_name1, ptr, 32);
            ptr += 32;

            std::strncpy((char*) msg.player_name2, ptr, 32);
            ptr += 32;

            std::strncpy((char*) msg.player_name3, ptr, 32);
            ptr += 32;

            std::memcpy((char*) &msg.player_platform0, ptr++, 1);
            std::memcpy((char*) &msg.player_platform1, ptr++, 1);
            std::memcpy((char*) &msg.player_platform2, ptr++, 1);
            std::memcpy((char*) &msg.player_platform3, ptr++, 1);

            std::strncpy((char*) &msg.player_team0, ptr++, 1);
            std::strncpy((char*) &msg.player_team1, ptr++, 1);
            std::strncpy((char*) &msg.player_team2, ptr++, 1);
            std::strncpy((char*) &msg.player_team3, ptr++, 1);

            std::memcpy((char*) &msg.start_game, ptr++, 1);
            std::memcpy((char*) &msg.car_count, ptr++, 1);

            return msg;
        }
    );

    config->network_manager->serialization->register_serializer<netmsg::SnapshotMessage>(
        &netmsg::SnapshotMessage::serialize,
        &netmsg::SnapshotMessage::deserialize
    );

    config->network_manager->serialization->register_serializer<netmsg::GameFinishedMessage>(
        &netmsg::GameFinishedMessage::serialize,
        &netmsg::GameFinishedMessage::deserialize
    );

    config->network_manager->serialization->register_serializer<netmsg::GameReadyMessage>(
        &netmsg::GameReadyMessage::serialize,
        &netmsg::GameReadyMessage::deserialize
    );

    config->network_manager->serialization->register_serializer<netmsg::ClientReadyMessage>(
        &netmsg::ClientReadyMessage::serialize,
        &netmsg::ClientReadyMessage::deserialize
    );

    config->network_manager->serialization->register_serializer<netmsg::ClientConfigMessage>(
        &netmsg::ClientConfigMessage::serialize,
        &netmsg::ClientConfigMessage::deserialize
    );

    config->network_manager->serialization->register_serializer<netmsg::ClientInputMessage>(
        &netmsg::ClientInputMessage::serialize,
        &netmsg::ClientInputMessage::deserialize
    );

    config->network_manager->serialization->register_serializer<netmsg::ChatMessage>(
        &netmsg::ChatMessage::serialize,
        &netmsg::ChatMessage::deserialize
    );

    config->network_manager->serialization->register_serializer<netmsg::ClientTeamChangeMessage>(
        &netmsg::ClientTeamChangeMessage::serialize,
        &netmsg::ClientTeamChangeMessage::deserialize
    );

    config->network_manager->serialization->register_serializer<netmsg::SoundEffectMessage>(
        &netmsg::SoundEffectMessage::serialize,
        &netmsg::SoundEffectMessage::deserialize
    );

    smlt::network::NetworkConfig netcfg;

    /* Host + 3 players max */
    netcfg.server.max_clients = 3;
    netcfg.server.port = NETWORK_PORT;

    /* Hard-coded key used for direct mode only */
    const uint8_t direct_private_key [] = {
        0x60, 0x6a, 0xbe, 0x6e, 0xc9, 0x19, 0x10, 0xea,
        0x9a, 0x65, 0x62, 0xf6, 0x6f, 0x2b, 0x30, 0xe4,
        0x43, 0x71, 0xd6, 0x2c, 0xd1, 0x99, 0x27, 0x26,
        0x6b, 0x3c, 0x60, 0xf4, 0xb7, 0x15, 0xab, 0xcc
    };

    netcfg.protocol_id = ONLINE_PROTOCOL_ID;

    auto opts = get_options();

    if(lobby_mode_ == LOBBY_MODE_SERVER) {
        std::memcpy(netcfg.private_key, direct_private_key, sizeof(direct_private_key));

        netcode_promise_ = config->network_manager->start(
            smlt::network::NETWORK_MODE_SERVER,
            smlt::network::MATCHMAKER_MODE_DIRECT,
            netcfg, &connection_status_
        );
    } else if(lobby_mode_ == LOBBY_MODE_CLIENT) {
        auto token_or_address = get_load_arg<smlt::network::NetLoc>(1);

        std::string ip = token_or_address.to_string();
        ip = ip.substr(0, ip.find(':'));

        std::memcpy(netcfg.private_key, direct_private_key, sizeof(direct_private_key));
        netcfg.client.direct_ip = ip;
        netcfg.client.direct_port = NETWORK_PORT;

        std::string player_name = truncate_and_encode(opts->player_name, sizeof(netcfg.client.extra_data));
        std::strncpy(
            (char*) netcfg.client.extra_data,
            player_name.c_str(),
            sizeof(netcfg.client.extra_data)
        );

        netcode_promise_ = config->network_manager->start(
            smlt::network::NETWORK_MODE_CLIENT,
            smlt::network::MATCHMAKER_MODE_DIRECT,
            netcfg, &connection_status_
        );
    } else if(lobby_mode_ == LOBBY_MODE_PUBLIC_SERVER) {
        netcode_promise_ = config->network_manager->start(
            smlt::network::NETWORK_MODE_SERVER,
            smlt::network::MATCHMAKER_MODE_ONLINE,
            netcfg, &connection_status_
        );
    } else {
        assert(lobby_mode_ == LOBBY_MODE_PUBLIC_CLIENT);
        if(lobby_mode_ != LOBBY_MODE_PUBLIC_CLIENT) {
            S_ERROR("Something went very wrong!");
            scenes->activate("menu");
        }

        std::string token_or_address = get_load_arg<std::string>(1);
        netcfg.client.connect_token = token_or_address;

        std::string username = truncate_and_encode(opts->username, sizeof(netcfg.client.extra_data));
        std::strncpy(
            (char*) netcfg.client.extra_data,
            username.c_str(),
            sizeof(netcfg.client.extra_data)
        );

        netcode_promise_ = config->network_manager->start(
            smlt::network::NETWORK_MODE_CLIENT,
            smlt::network::MATCHMAKER_MODE_ONLINE,
            netcfg, &connection_status_
        );
    }
}

void GameLobbyScene::send_game_config_if_necessary(float dt) {
    time_since_last_game_config_sync_ += dt;
    if(time_since_last_game_config_sync_ >= time_between_config_syncs_) {
        time_since_last_game_config_sync_ -= time_between_config_syncs_;
        on_game_config_changed(false);
    }
}

void GameLobbyScene::on_game_config_changed(bool start_game) {
    /* This is called whenever a client is connected or disconnected
         * or we change a setting */
    if(!is_server()) {
        return;
    }

    /* Don't send anymore updates, we've already sent the kick-off */
    if(game_started_) {
        return;
    }

    /* We are GOOOO! */
    if(start_game) {
        game_started_ = true;
    }

    netmsg::GameConfigMessage msg;

    auto clubs = load_clubs();
    auto stadiums = load_stadiums();

    auto home_team = std::find_if(clubs.begin(), clubs.end(), [&](const Club& c) -> bool {
        assert(home_team_chooser_->packed_children().size());
        return c.name == home_team_chooser_->packed_children().back()->text().encode();
    });

    auto away_team = std::find_if(clubs.begin(), clubs.end(), [&](const Club& c) -> bool {
        assert(away_team_chooser_->packed_children().size());
        return c.name == away_team_chooser_->packed_children().back()->text().encode();
    });

    auto stadium = std::find_if(stadiums.begin(), stadiums.end(), [&](const Stadium& c) -> bool {
        assert(stadium_chooser_->packed_children().size());
        return c.name == stadium_chooser_->packed_children().back()->text().encode();
    });

    if(match_type_chooser_->packed_children().back()->text() == _T("2 Cars")) {
        config->car_count = 2;
    } else {
        config->car_count = 4;
    }

    assert(home_team != clubs.end());
    assert(away_team != clubs.end());
    assert(stadium != stadiums.end());

    config->first_club = *home_team;
    config->second_club = *away_team;
    config->chosen_stadium = *stadium;
    assert(config->chosen_stadium);

    std::strncpy((char*) msg.home_team, config->first_club.initials.c_str(), config->first_club.initials.capacity());
    std::strncpy((char*) msg.away_team, config->second_club.initials.c_str(), config->second_club.initials.capacity());

    auto stadium_s = config->chosen_stadium->name.encode();
    std::strncpy((char*) msg.stadium_name, stadium_s.c_str(), 32);

    auto& nm = config->network_manager;
    auto ccount = nm->server()->client_count();
    config->human_player_count = msg.player_count = ccount + 1;

    auto opts = get_options();

    auto name = (is_online_game()) ? opts->username : opts->player_name;
    auto name_s = truncate_and_encode(name, 32);

    std::strncpy((char*) msg.player_name0, name_s.c_str(), 32);
    msg.player_platform0 = player_platforms_[0];

    msg.player_team0 = serialize_team(config->car_configs[0].team);
    msg.player_team1 = serialize_team(config->car_configs[1].team);
    msg.player_team2 = serialize_team(config->car_configs[2].team);
    msg.player_team3 = serialize_team(config->car_configs[3].team);

    auto client_ids = nm->server()->client_ids();

    std::memset(msg.player_client_ids, -1, sizeof(msg.player_client_ids));

    if(ccount > 0) {
        msg.player_client_ids[1] = client_ids.at(0);
        auto p1name = nm->server()->client_extra_data(client_ids.at(0)).value_or("ERROR");
        std::strncpy((char*) msg.player_name1, p1name.c_str(), 32);
        msg.player_platform1 = player_platforms_[1];
    }

    if(ccount > 1) {
        msg.player_client_ids[2] = client_ids.at(1);
        auto p2name = nm->server()->client_extra_data(client_ids.at(1)).value_or("ERROR");
        std::strncpy((char*) msg.player_name2, p2name.c_str(), 32);
        msg.player_platform2 = player_platforms_[2];
    }

    if(ccount > 2) {
        msg.player_client_ids[3] = client_ids.at(2);
        auto p3name = nm->server()->client_extra_data(client_ids.at(2)).value_or("ERROR");
        std::strncpy((char*) msg.player_name3, p3name.c_str(), 32);
        msg.player_platform3 = player_platforms_[3];
    }

    msg.start_game = start_game;
    msg.game_time_in_seconds = config->length_in_seconds;
    msg.car_count = config->car_count;

    auto ret = nm->server()->send(netmsg::GameConfigMessage::MessageID, msg);
    if(!ret) {
        S_ERROR("Couldn't send config message");
    } else {
        S_INFO("Sent game config update");
    }
}

void GameLobbyScene::rebuild_player_labels() {
    /* Clients and servers need to keep this list in sync */
    for(int i = 0; i < 4; ++i) {
        auto& cfg = config->car_configs[i];
        if(cfg.team == TEAM_A) {
            player_rows_[i].home->focus();
        } else if(cfg.team == TEAM_B) {
            player_rows_[i].away->focus();
        } else {
            player_rows_[i].question->focus();
        }
    }

    /* Clients do this via config messages, not on manual trigger */
    if(!is_server() || !config->network_manager) {
        return;
    }

    auto& nm = config->network_manager;

    /* Rebuild the client list, switching around colours etc. */
    for(auto cid: nm->server()->client_ids()) {
        auto idx = nm->server()->client_index(cid);
        auto maybe_name = nm->server()->client_extra_data(cid);
        if(maybe_name) {
            auto name = unicode(maybe_name.value(), "utf-8");
            player_rows_[1 + idx].label->set_text(format_name(name));
        } else {
            player_rows_[1 + idx].label->set_text("???");
        }
        player_rows_[1 + idx].label->set_text_colour(PLAYER_COLOURS[idx + 1]);

        set_platform_logo(1 + idx, player_platforms_[1 + idx]);
    }

    for(int i = nm->server()->client_count(); i < 3; ++i) {
        player_rows_[1 + i].label->set_text(_T("Waiting..."));

        if(i >= config->car_count - 1) {
            player_rows_[1 + i].label->set_text_colour(smlt::Colour(0.25f, 0.25f, 0.25f, 0.75f));
        } else {
            player_rows_[1 + i].label->set_text_colour(smlt::Colour(1.0f, 1.0f, 1.0f, 0.75f));
        }

        set_platform_logo(1 + i, netmsg::PLATFORM_UNKNOWN);
    }
}

bool GameLobbyScene::is_server() const {
    return config.get() && config->network_manager && config->network_manager->has_server();
}

bool GameLobbyScene::is_online_game() const {
    return config->type == GAME_TYPE_ONLINE_CLIENT || config->type == GAME_TYPE_ONLINE_SERVER;
}

void GameLobbyScene::update_match_type() {
    if(!is_server()) {
        return;
    }

    auto& nm = config->network_manager;
    auto ccount = nm->server()->client_count();

    auto original_count = widget_choices_[match_type_chooser_].size();

    std::vector<unicode> match_types = {_T("4 Cars"), _T("2 Cars")};
    if(ccount > 1) {
        // Remove 2 cars when there is more than one client connected
        match_types.pop_back();
    }

    auto child = match_type_chooser_->packed_children().back();
    if(!child) {
        S_WARN("Couldn't find child to update");
        return;
    }

    if(original_count != match_types.size()) {
        /* We removed the 2 car option, so update some things */
        widget_choices_[match_type_chooser_] = match_types;

        /* If we have only one option, then force it, otherwise whatever
         * is already there is valid anyway */
        if(match_types.size() == 1) {
            child->set_text(match_types[0]);
        }
    }

    /* Now update the config to reflect the chosen type */
    config->car_count = child->text() == _T("2 Cars") ? 2 : 4;

    /* Make sure we only have one car per team if it's two car mode */
    int max_cars = config->car_count / 2;
    int home = 0;
    int away = 0;
    int i = 0;
    for(auto& cfg: config->car_configs) {
        if(cfg.team == TEAM_A) {
            if(home >= max_cars) {
                cfg.team = TEAM_INVALID;
            }
            home++;
        }

        if(cfg.team == TEAM_B) {
            if(away >= max_cars) {
                cfg.team = TEAM_INVALID;
            }
            away++;
        }

        ++i;
    }

    rebuild_player_labels();
}

void GameLobbyScene::on_client_connected(smlt::network::ClientID client_id, const uint8_t *user_data, uint32_t len) {
    rebuild_player_labels();
    on_game_config_changed();

    /* Tell the client about the messages that have been sent */
    for(auto& msg: config->chat_messages_) {
        config->network_manager->server()->send(netmsg::ChatMessage::MessageID, msg, client_id);
    }

    update_match_type();
}

void GameLobbyScene::on_client_disconnected(smlt::network::ClientID client_id, uint16_t idx, const uint8_t *user_data, uint32_t len) {
    rebuild_player_labels();
    on_game_config_changed();
    update_match_type();
}

void GameLobbyScene::on_disconnected() {
    if(!is_active()) {
        return;
    }

    message_box(_T("Lost connection to server"), _T("Something went wrong :(")).then([=](MessageBoxResult) {
        if(config->type == GAME_TYPE_NETWORK_CLIENT) {
            scenes->activate("join_game");
        } else {
            scenes->activate("session_list");
        }
    });
}

void GameLobbyScene::handle_message_game_config(const netmsg::GameConfigMessage &msg) {
    S_INFO("Received game config change");

    game_config_message_received_ = true;

    for(auto label: player_rows_) {
        label.label->set_text_colour(OFF_WHITE);
        label.label->set_text(_T("Waiting..."));
    }

    config->human_player_count = msg.player_count;
    config->length_in_seconds = msg.game_time_in_seconds;
    config->car_count = msg.car_count;

    config->car_configs[0].name = unicode(std::string((char*) msg.player_name0, 32), "utf-8");

    config->car_configs[0].client_id = -1;
    config->car_configs[1].client_id = msg.player_client_ids[1];
    config->car_configs[2].client_id = msg.player_client_ids[2];
    config->car_configs[3].client_id = msg.player_client_ids[3];

    config->car_configs[0].team = deserialize_team(msg.player_team0);
    config->car_configs[1].team = deserialize_team(msg.player_team1);
    config->car_configs[2].team = deserialize_team(msg.player_team2);
    config->car_configs[3].team = deserialize_team(msg.player_team3);

    reselect_chosen_teams();

    if(msg.player_count > 1) config->car_configs[1].name = unicode(std::string((char*) msg.player_name1, 32), "utf-8");
    if(msg.player_count > 2) config->car_configs[2].name = unicode(std::string((char*) msg.player_name2, 32), "utf-8");
    if(msg.player_count > 3) config->car_configs[3].name = unicode(std::string((char*) msg.player_name3, 32), "utf-8");

    /* Update the label colors to reflect the in-game players */
    for(int i = 0; i < msg.player_count; ++i) {
        assert(i < 4);
        player_rows_[i].label->set_text(format_name(config->car_configs[i].name));
        player_rows_[i].label->set_text_colour(PLAYER_COLOURS[i]);
        player_platforms_[i] = *((&msg.player_platform0) + i);
        set_platform_logo(i, player_platforms_[i]);
    }

    auto clubs = load_clubs();

    /* Clients need to load all stadiums otherwise if the host tries to play one that
     * isn't unlocked (i.e. xmas) then weird things will happen! */
    auto stadiums = (is_server()) ? load_stadiums() : load_stadiums(true, true);

    auto home_team = std::find_if(clubs.begin(), clubs.end(), [&](const Club& c) -> bool {
        smlt::LimitedString<3> name = (const char*) msg.home_team;
        return c.initials == name;
    });

    auto away_team = std::find_if(clubs.begin(), clubs.end(), [&](const Club& c) -> bool {
        smlt::LimitedString<3> name = (const char*) msg.away_team;
        return c.initials == name;
    });

    auto stadium = std::find_if(stadiums.begin(), stadiums.end(), [&](const Stadium& c) -> bool {
        smlt::LimitedString<32> name = (const char*) msg.stadium_name;
        return c.name == name.str();
    });

    assert(home_team != clubs.end());
    assert(away_team != clubs.end());
    assert(stadium != stadiums.end());

    if(home_team != clubs.end()) {
        config->first_club = *home_team;
        home_team_chooser_->packed_children().back()->set_text(home_team->name.str());
    }

    if(away_team != clubs.end()) {
        config->second_club = *away_team;
        away_team_chooser_->packed_children().back()->set_text(away_team->name.str());
    }

    if(stadium != stadiums.end()) {
        config->chosen_stadium = *stadium;
        stadium_chooser_->packed_children().back()->set_text(stadium->name);
    }

    if(config->car_count == 2) {
        match_type_chooser_->packed_children().back()->set_text(_T("2 Cars"));
    } else {
        match_type_chooser_->packed_children().back()->set_text(_T("4 Cars"));
    }

    rebuild_player_labels();

    if(msg.start_game) {
        /* Disable all control, as we're a client! */
        for(auto& c: config->car_configs) {
            c.game_controller = GAME_CONTROLLER_NULL;
        }

        /* Pass the game config to the app before activating */
        scenes->activate("loading");
    }
}

void GameLobbyScene::reselect_chosen_teams() {
    int i = 0;
    for(auto& config: config->car_configs) {
        smlt::ui::Label* chain = player_rows_[i].home;

        if(config.team == TEAM_A) {
            chain->focus();
        } else if(config.team == TEAM_B) {
            chain->next_in_focus_chain()->next_in_focus_chain()->focus();
        } else {
            chain->next_in_focus_chain()->focus();
        }
        ++i;
    }
}

void GameLobbyScene::rebuild_chat() {
    /* Don't queue multiple signals to rebuild the chat */
    if(chat_rebuild_signal_) {
        S_INFO("Not rebuilding chat as already in progress");
        return;
    }

    while(!chat_box_->packed_children().empty()) {
        chat_box_->unpack_child(chat_box_->packed_children().back());
    }

    chat_rebuild_signal_ = std::make_shared<smlt::sig::connection>();

    S_INFO("Deferring rebuild of the chat");

    /* We async this so that the original widgets get destroyed before we create new ones */
    *chat_rebuild_signal_ = app->signal_post_coroutines().connect([=]() {
        assert(chat_box_ && chat_box_->packed_children().empty());
        for(auto& msg: config->chat_messages_) {
            unicode name(std::string((const char*) msg.user, 32), std::string("utf-8"));
            unicode message(std::string((const char*) msg.message, sizeof(msg.message)), std::string("utf-8"));

            smlt::ui::Px w = smlt::ui::Px(chat_box_->width()) - (16  * ui_scale()) - (2 * ui_scale());

            auto new_user = overlay_->ui->new_widget_as_label(name + ":");
            new_user->resize(w, -1);
            new_user->set_text_alignment(smlt::ui::TEXT_ALIGNMENT_LEFT);
            new_user->set_font("Kanit", 20 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);

            auto new_message = overlay_->ui->new_widget_as_label(message);
            new_message->resize(w, -1);
            new_message->set_text_alignment(smlt::ui::TEXT_ALIGNMENT_LEFT);
            new_message->set_font("Kanit", 20 * ui_scale(), smlt::FONT_WEIGHT_NORMAL);

            auto new_row = overlay_->ui->new_widget_as_frame("");
            new_row->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_TOP_TO_BOTTOM);
            new_row->pack_child(new_user);
            new_row->pack_child(new_message);
            new_row->set_background_colour(smlt::Colour::NONE);
            new_row->set_border_width(0);

            chat_box_->pack_child(new_row);
            chat_box_->set_visible(true);
        }

        chat_rebuild_signal_->disconnect();
        chat_rebuild_signal_.reset();
        S_INFO("Chat rebuild finished");
    });
}

bool GameLobbyScene::push_message(const netmsg::ChatMessage& msg, bool rebuild) {
    auto it = std::find_if(
        config->chat_messages_.begin(), config->chat_messages_.end(),
        [&](netmsg::ChatMessage& elem) -> bool {
            return elem.id == msg.id;
        }
    );

    bool new_message = true;

    if(it != config->chat_messages_.end()) {
        new_message = false;
        if(it->timestamp == msg.timestamp) {
            return false;
        } else {
            /* If the timestamp differs, we update and reorganize */
            it->timestamp = msg.timestamp;
        }
    } else {
        S_INFO("Pushing back message: {0}", msg.id);
        config->chat_messages_.push_back(msg);
    }

    std::sort(config->chat_messages_.begin(), config->chat_messages_.end(), [](const netmsg::ChatMessage& lhs, const netmsg::ChatMessage& rhs) -> bool {
        return lhs.timestamp < rhs.timestamp;
    });

    while(config->chat_messages_.size() >= MAX_CHAT_MESSAGES) {
        config->chat_messages_.erase(config->chat_messages_.begin());
    }

    if(rebuild) {
        rebuild_chat();
    }

    return new_message;
}

void GameLobbyScene::build_chat_dialog(int vp_width, int vp_height, int rightx, int screen_margin) {
    auto chat_width = smlt::ui::Px((vp_width / 2) - (screen_margin * 2));

    chat_title_ = overlay_->ui->new_widget_as_label(_T("PLAYER CHAT"));
    chat_title_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    chat_title_->resize(chat_width, 32 * ui_scale());
    chat_title_->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.5f));
    chat_title_->set_foreground_colour(smlt::Colour::NONE);
    chat_title_->set_anchor_point(1.0f, 1.0f);
    chat_title_->move_to(rightx - screen_margin, window->height() - (96 * ui_scale()));

    MEMORY_CHECKPOINT();

    chat_box_ = overlay_->ui->new_widget_as_frame("");
    chat_box_->resize(chat_width, vp_height - (128 * ui_scale()) - screen_margin - (32 * ui_scale()));
    chat_box_->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.5f));
    chat_box_->set_foreground_colour(smlt::Colour::NONE);
    chat_box_->set_border_width(0);
    chat_box_->set_anchor_point(1.0f, 1.0f);
    chat_box_->move_to(rightx - screen_margin, window->height() - (128 * ui_scale()));

#if QUICK_CHAT_ENABLED
    const static int QUICK_CHAT_SECTIONS = 3;
    const unicode QUICK_CHAT_ENTRIES [QUICK_CHAT_SECTIONS][20] = {
        {_T("GENERAL"),
         _T("Hi!"), _T("Hello!"), _T("I gtg!"), _T("Bye!"), _T("See you next time!"),
         _T("I'll be back soon"), _T("Same time tomorrow?"), _T("Same time next week?"),
         _T("Be right back"), _T("How are you?"), _T("I'm good!"), _T("Not great :("),
         _T("Everyone ready?"), _T("I'm ready!"), _T("OK"), _T("Go!"), ""
        },
        {_T("REACTIONS"),
         _T("Yes!"), _T("No"), _T("No thanks!"), _T("Great game!"), _T("That was awesome!"),
         _T("That was close!"), _T("Wait a moment..."), _T("Lag..."), _T("Want me to host?"),
         _T("Can someone else host?"), _T("How did you do that?!"), _T("I love this game!"),
         _T("We lost them!"), _T("I don't believe it!"), _T("No way!"), _T("A new player!"),
         ""
        },
        {_T("MODES"),
         _T("Blue Sky Beach!"), _T("Red Hot Rocks!"), _T("Cobblestone Castle!"), _T("Moon Light City!"),
         _T("Lapland Village!"), _T("Two car mode!"), _T("Four car mode!"),
         _T("Frozen Thunder"), _T("Flaming Wheels"), _T("Cruel Fuel"), _T("Steel Rebels"),
         _T("Venomous Rhinos"), _T("Lucky Vixens"), _T("Skilled Allstars"), _T("Electric Squad"), ""
        }
    };

    int dialog_width = (vp_width * 0.8f);
    while(dialog_width % 3 != 0) {
        dialog_width--;
    }

    quick_chat_dialog_ = overlay_->ui->new_widget_as_frame("");
    quick_chat_dialog_->set_border_width(0);
    quick_chat_dialog_->set_padding(4 * ui_scale());
    quick_chat_dialog_->resize(smlt::ui::Px(dialog_width), -1);
    quick_chat_dialog_->set_background_colour(smlt::Colour::from_bytes(0, 0, 57, 252));
    quick_chat_dialog_->set_foreground_colour(smlt::Colour::NONE);

    auto section_header = overlay_->ui->new_widget_as_frame("");
    section_header->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
    section_header->set_border_width(0);
    section_header->set_space_between(0);
    section_header->set_background_colour(smlt::Colour::from_bytes(0, 0, 0, 128));

    quick_chat_dialog_->pack_child(section_header);

    for(int i = 0; i < QUICK_CHAT_SECTIONS; ++i) {
        const unicode* it = QUICK_CHAT_ENTRIES[i];
        const unicode section_title = *(it++);

        auto section_heading = overlay_->ui->new_widget_as_label(section_title);
        quick_chat_headings_[i] = section_heading;

        section_heading->set_font("Kanit", 20 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
        section_heading->resize(dialog_width / 3, -1);
        section_heading->set_padding(0);
        section_heading->set_border_width(0);

        section_header->pack_child(section_heading);
        section_header->set_space_between(0);

        section_heading->signal_focused().connect([=]() {
            section_heading->set_foreground_colour(smlt::Colour(0, 0, 0, 0.0f));
        });

        section_heading->signal_blurred().connect([=]() {
            section_heading->set_foreground_colour(smlt::Colour(0, 0, 0, 0.5f));
        });

        if(i > 0) {
            section_heading->set_focus_previous(quick_chat_headings_[i - 1]);
        } else {
            section_heading->focus();
        }

        auto section_panel = overlay_->ui->new_widget_as_frame("");
        section_panel->set_border_width(0);
        section_panel->set_space_between(0);
        section_panel->set_padding(0);
        section_panel->set_background_colour(smlt::Colour::NONE);

        quick_chat_panels_[i] = section_panel;

        smlt::ui::Frame* panel_row = nullptr;

        int j = 0;
        smlt::ui::Widget* prev = nullptr;

        while(it && !it->empty()) {
            bool new_row = false;

            if(j % 2 == 0) {
                new_row = true;

                panel_row = overlay_->ui->new_widget_as_frame("");
                panel_row->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
                panel_row->set_border_width(0);
                panel_row->set_padding(0);
                panel_row->set_space_between(0);
                panel_row->set_background_colour(smlt::Colour::NONE);
            }

            auto item = overlay_->ui->new_widget_as_label(*it);
            item->resize(dialog_width / 2, -1);
            item->set_background_colour(smlt::Colour::NONE);
            item->set_border_width(0);
            item->set_padding(4);
            item->set_font("Kanit", 20 * ui_scale(), smlt::FONT_WEIGHT_NORMAL);

            item->signal_focused().connect([=]() {
                item->set_foreground_colour(smlt::Colour(1.0f, 1.0f, 1.0f, 0.15f));
            });

            item->signal_blurred().connect([=]() {
                item->set_foreground_colour(smlt::Colour(0, 0, 0, 0.0f));
            });

            panel_row->pack_child(item);

            if(new_row) {
                section_panel->pack_child(panel_row);
            }

            if(prev) {
                item->set_focus_previous(prev);
            } else {
                item->focus();
                quick_chat_first_items_[i] = item;
            }

            prev = item;

            ++j;
            ++it;
        }

        if(i == quick_chat_current_panel_) {
            quick_chat_dialog_->pack_child(section_panel);
        } else {
            section_panel->set_visible(false);
        }
    }

    quick_chat_dialog_->set_anchor_point(0.5f, 0.5f);
    quick_chat_dialog_->move_to(window->width() / 2, window->height() / 2);
#else
    chat_dialog_ = overlay_->ui->new_widget_as_frame("");
    chat_dialog_->set_border_width(0);
    chat_dialog_->set_space_between(8);
    chat_dialog_->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.8f));
    chat_dialog_title_ = overlay_->ui->new_widget_as_label(_T("What would you like to say?"));
    chat_dialog_title_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    chat_entry_ = overlay_->ui->new_widget_as_text_entry();
    chat_entry_->set_text_alignment(smlt::ui::TEXT_ALIGNMENT_LEFT);
    chat_entry_->set_text_colour(smlt::Colour::WHITE);
    chat_entry_->set_font("Kanit", 20 * ui_scale(), smlt::FONT_WEIGHT_NORMAL);
    chat_entry_->resize(smlt::ui::Px(window->height() * (4 / 3) * 0.75f), chat_entry_->line_height() * 2);

    chat_entry_connection_ = input->signal_text_input_received().connect([=](const unicode& chr, smlt::TextInputEvent& evt) -> bool {
        if(chat_entry_->is_visible()) {
            auto txt = chat_entry_->text();

            if(evt.keyboard_code == smlt::KEYBOARD_CODE_RETURN) {
                on_chat_done(txt);
                return true;
            }

            if(evt.keyboard_code == smlt::KEYBOARD_CODE_ESCAPE) {
                input->stop_text_input();
                chat_dialog_->set_visible(false);
                return true;
            }

            if(evt.keyboard_code == smlt::KEYBOARD_CODE_BACKSPACE && !txt.empty()) {
                txt.pop_back();
                chat_entry_->set_text(txt);
            } else {
                if(txt.length() >= (MAX_CHAT_MESSAGE_LENGTH - 1)) {
                    return true;
                }

                chat_entry_->set_text(txt + chr);
            }
        }
        return true;
    });

    chat_dialog_->pack_child(chat_dialog_title_);
    chat_dialog_->pack_child(chat_entry_);
    chat_dialog_->set_anchor_point(0.5f, 0.5f);
    chat_dialog_->move_to(window->width() / 2, window->height() / 2);
    chat_dialog_->set_visible(false);
#endif

    set_chat_dialog_visible(false);
}

void GameLobbyScene::build_lobby_widgets() {
    auto screen_margin = 32 * ui_scale();
    auto hw = window->width() / 2;
    auto hh = window->height() / 2;

    auto vp_height = window->height();
    auto vp_width = int(window->height() * 1.33333f);

    auto leftx = hw - (vp_width / 2);
    auto rightx = hw + (vp_width / 2);

    auto label_width = (vp_width - (screen_margin * 2)) / 4;
    auto chooser_width = label_width;

    label_width -= (16 * ui_scale());
    chooser_width += (16 * ui_scale());

    if(lobby_mode_ == LOBBY_MODE_SERVER || lobby_mode_ == LOBBY_MODE_PUBLIC_SERVER) {
        title_ = overlay_->ui->new_widget_as_label(_T("HOST GAME"));
    } else {
        title_ = overlay_->ui->new_widget_as_label(_T("JOIN GAME"));
    }

    title_->set_anchor_point(0.5f, 1.0f);
    title_->move_to(hw, window->height() - screen_margin);
    title_->set_text_colour(smlt::Colour::WHITE);
    title_->set_border_colour(smlt::Colour::NONE);
    title_->set_font("Kanit", 50 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);

#ifdef __DREAMCAST__
    bool show_warning = lobby_mode_ == LOBBY_MODE_PUBLIC_SERVER;
    if(show_warning && net_default_dev && strcmp(net_default_dev->name, "ppp") == 0) {
        warning_ = overlay_->ui->new_widget_as_label(_T("Note: Hosting using a Modem may impact performance"));
        if(warning_) {
            warning_->set_font("Kanit", 20 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
            warning_->set_anchor_point(0.5f, 1.0f);
            warning_->move_to(hw, window->height() - screen_margin - title_->height() - 2);
        }
    }
#endif

    auto push_chooser = [=](const unicode& label, const unicode& value) -> smlt::ui::Frame* {
        smlt::ui::Frame* chooser = overlay_->ui->new_widget_as_frame("");
        chooser->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
        chooser->set_border_colour(smlt::Colour::NONE);
        chooser->set_background_colour(smlt::Colour::NONE);

        auto stadium_label = overlay_->ui->new_widget_as_label(label);
        stadium_label->set_font("Kanit", 20 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
        stadium_label->resize(label_width, -1);

        auto stadium_chooser = overlay_->ui->new_widget_as_label(value);
        stadium_chooser->set_font("Kanit", 20 * ui_scale(), smlt::FONT_WEIGHT_NORMAL);
        stadium_chooser->resize(chooser_width, -1);

        chooser->pack_child(stadium_label);
        chooser->pack_child(stadium_chooser);
        lobby_settings_->pack_child(chooser);
        return chooser;
    };


    lobby_settings_ = overlay_->ui->new_widget_as_frame("");
    lobby_settings_->set_background_colour(smlt::Colour::NONE);
    lobby_settings_->set_foreground_colour(smlt::Colour::NONE);
    lobby_settings_->set_border_colour(smlt::Colour::NONE);
    lobby_settings_->set_space_between(4);

    stadium_chooser_ = push_chooser(_T("STADIUM"), "Blue Sky Beach");
    home_team_chooser_ = push_chooser(_T("HOME"), "Flaming Wheels");
    home_team_chooser_->set_focus_previous(stadium_chooser_);
    away_team_chooser_ = push_chooser(_T("AWAY"), "Cruel Fuel");
    away_team_chooser_->set_focus_previous(home_team_chooser_);
    match_type_chooser_ = push_chooser(_T("MATCH TYPE"), "4 Cars");
    match_type_chooser_->set_focus_previous(away_team_chooser_);

    MEMORY_CHECKPOINT();

    lobby_settings_->set_anchor_point(0.0f, 1.0f);
    lobby_settings_->move_to(leftx + screen_margin, window->height() - (96 * ui_scale()));

    lobby_players_ = overlay_->ui->new_widget_as_frame("");
    lobby_players_->set_background_colour(smlt::Colour::NONE);
    lobby_players_->set_border_width(0);
    lobby_players_->set_space_between(8);

    auto unknown_tex = smlt::get_app()->shared_assets->find_texture("unknown");

    smlt::cr_yield();
    MEMORY_CHECKPOINT();

    for(auto i = 0; i < 4; ++i) {
        smlt::ui::Frame* row = overlay_->ui->new_widget_as_frame("");
        row->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
        row->set_background_colour(smlt::Colour::NONE);
        row->set_border_width(0);
        row->set_space_between(8 * ui_scale());

        player_rows_[i].logo = overlay_->ui->new_widget_as_image(unknown_tex);
        player_rows_[i].logo->set_border_colour(smlt::Colour::NONE);
        player_rows_[i].logo->resize(16 * ui_scale(), 16 * ui_scale());
        row->pack_child(player_rows_[i].logo);

        player_rows_[i].label = overlay_->ui->new_widget_as_label(_T("Waiting..."));
        player_rows_[i].label->set_text_colour(smlt::Colour(1.0f, 1.0f, 1.0f, 0.75f));
        player_rows_[i].label->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
        player_rows_[i].label->set_text_alignment(smlt::ui::TEXT_ALIGNMENT_LEFT);
        player_rows_[i].label->resize(label_width + 32, -1);
        row->pack_child(player_rows_[i].label);

        smlt::Colour inactive_colour(0.1f, 0.1f, 0.1f, 0.75f);
        smlt::Colour active_colour(0.85f, 0.84f, 0.22f, 0.75f);

        unicode labels [] = {
            _T("H"), _T("?"), _T("A")
        };

        for(int j = 0; j < 3; ++j) {
            smlt::ui::Label*& widget = (j == 0) ? player_rows_[i].home : (j == 1) ? player_rows_[i].question : player_rows_[i].away;

            widget = overlay_->ui->new_widget_as_label(labels[j]);
            widget->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
            widget->set_background_colour(inactive_colour);
            widget->set_border_colour(active_colour);
            widget->set_border_width(0);
            widget->resize(32 * ui_scale(), -1);

            widget->signal_focused().connect([=]() {
                widget->set_border_width(2);
            });

            widget->signal_blurred().connect([=]() {
                widget->set_border_width(0);
            });

            if(j > 0) {
                widget->set_focus_previous(
                    (j == 1) ? player_rows_[i].home : player_rows_[i].question
                );
            }

            row->pack_child(widget);
        }

        player_rows_[i].question->focus();

        lobby_players_->pack_child(row);
    }

    smlt::cr_yield();
    MEMORY_CHECKPOINT();

    lobby_players_->set_anchor_point(0.0f, 1.0f);
    lobby_players_->move_to(leftx + screen_margin, hh);

    build_chat_dialog(vp_width, vp_height, rightx, screen_margin);

    smlt::cr_yield();

    MEMORY_CHECKPOINT();

    /* If we're a client, we include the xmas stadium no matter what. This
     * is so that if the host selects it, we can deal with it gracefully */
    bool force_include_xmas = lobby_mode_ == LOBBY_MODE_CLIENT || lobby_mode_ == LOBBY_MODE_PUBLIC_CLIENT;
    bool include_bonus = lobby_mode_ == LOBBY_MODE_CLIENT || lobby_mode_ == LOBBY_MODE_PUBLIC_CLIENT;
    auto stadiums = load_stadiums(force_include_xmas, include_bonus);
    std::vector<unicode> stadium_names;
    for(auto& stadium: stadiums) {
        stadium_names.push_back(stadium.name);
    }

    widget_choices_[stadium_chooser_] = stadium_names;

    MEMORY_CHECKPOINT();

    auto clubs = load_clubs();
    std::vector<unicode> club_names;
    for(auto& club: clubs) {
        club_names.push_back(club.name.str());
    }

    widget_choices_[home_team_chooser_] = club_names;
    widget_choices_[away_team_chooser_] = club_names;

    update_match_type();

    std::vector<unicode> match_types = {_T("4 Cars"), _T("2 Cars")};
    widget_choices_[match_type_chooser_] = match_types;

    MEMORY_CHECKPOINT();

    /* Setup signals for changing settings if you're the host */
    if(lobby_mode_ == LOBBY_MODE_SERVER || lobby_mode_ == LOBBY_MODE_PUBLIC_SERVER) {
        auto highlight = smlt::Colour(0.5, 0.5f, 0.5f, 0.25f);
        for(smlt::ui::Frame* widget: {stadium_chooser_, home_team_chooser_, away_team_chooser_, match_type_chooser_}) {
            assert(widget->packed_children().size());
            assert(widget_choices_.count(widget));

            auto child = widget->packed_children().back();
            const auto& choices = widget_choices_.at(widget);

            assert(choices.size());

            if(widget == away_team_chooser_) {
                auto txt = choices.at(1);
                child->set_text(txt);
            } else {
                auto txt = choices.front();
                child->set_text(txt);
            }

            widget->signal_focused().connect([=]() {
                widget->set_background_colour(highlight);
            });

            widget->signal_blurred().connect([=]() {
                widget->set_background_colour(smlt::Colour::NONE);
            });
        }

        stadium_chooser_->focus();
    }

    // Ensure we have this set up correctly
    update_match_type();
}
