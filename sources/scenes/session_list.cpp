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

#include "session_list.h"
#include "../networking/network_manager.h"
#include "../networking/http/client.h"
#include "../behaviours/car.h"
#include "game_lobby.h"
#include <simulant/utils/json.h>
#include "../options.h"
#include "config.h"
#include "../constants.h"
#include "../networking/netcode/netcode.h"

#define NETWORK_PORT 30099

static const smlt::Colour HIGHLIGHT_COLOUR = smlt::Colour::from_bytes(190, 20, 20, 255);

std::set<int64_t> SessionListScene::our_session_ids;

/*
 * FIXME!
 *
 * - Protocol should be https if the client supports it
 * - Show the platform icon in the list
 */

smlt::optional<smlt::JSONIterator> make_json_request(Options* opts, smlt::SceneManager* scenes, const std::string& url) {

    auto resp = smlt::http::get(
        url,
        smlt::http::QueryParams(),
        smlt::http::Data(),
        smlt::http::Headers({
            {"X-Reality-Jump-Token", opts->auth_token},
        })
    );

    if(resp.second != smlt::http::HTTP_NO_ERROR) {
        S_ERROR("Error making request to server");
        return smlt::optional<smlt::JSONIterator>();
    }

    if(resp.first.status_code != 200) {
        S_ERROR(_F("Couldn't fetch json from: {0} ({1})").format(url, resp.first.status_code));
        return smlt::optional<smlt::JSONIterator>();
    }

    auto response_content = resp.first.content;

    if(response_content.empty()) {
        S_ERROR("JSON request returned no content");
        return smlt::optional<smlt::JSONIterator>();
    }

    smlt::cr_yield();

    printf("Parsing: %s\n", response_content.c_str());
    auto json = smlt::json_parse(response_content);

    return json;
}

/* DC99: ask the server for a new room; whoever makes it joins first and becomes its leader */
int64_t SessionListScene::create_room() {
    auto opts = get_options();
    auto resp = smlt::http::post(
        _F("{0}://{1}/ds/rooms").format(opts->protocol(), opts->domain),
        smlt::http::QueryParams(), std::string("{}"),
        smlt::http::Headers({{"X-Reality-Jump-Token", opts->auth_token}, {"Content-Type", "application/json"}}),
        smlt::http::RequestSettings()
    );
    if(resp.second != smlt::http::HTTP_NO_ERROR || resp.first.status_code != 200) {
        S_ERROR("Couldn't create a room: {0}/{1}", resp.second, resp.first.status_code);
        rooms_full_ = resp.second == smlt::http::HTTP_NO_ERROR && resp.first.status_code == 503;
        return -1;
    }
    return smlt::json_parse(resp.first.content)["id"]->to_int().value_or(-1);
}

void SessionListScene::host_room() {
    if(is_joining_session()) return;

    message_box(_T("Just a moment... \nYour game is being created!"), "", MESSAGE_BOX_TYPE_MODAL);

    fetch_token_promise_ = smlt::cr_async([=]() -> std::string {
        smlt::cr_yield();   /* let the message show first */
        auto id = create_room();
        if(id > -1) {
            auto token = fetch_connect_token(id);
            if(token) return token.value();
        }
        message_box(rooms_full_ ? _T("All the rooms are busy.\nJoin one, or try again soon.") : _T("Failed to create an online session"), "", MESSAGE_BOX_TYPE_OK);
        rooms_full_ = false;
        return "";
    });
}

smlt::optional<std::string> SessionListScene::fetch_connect_token(const uint64_t session_id) {
    auto opts = get_options();
    std::string url = _F("{0}://{1}/ds/rooms/{2}/join").format(
        opts->protocol(),
        opts->domain, session_id
    );

    smlt::http::QueryParams params;
    smlt::http::Headers headers({
        {"X-Reality-Jump-Token", opts->auth_token},
        {"Content-Type", "application/json"}
    });

    auto resp = smlt::http::post(url, params, std::string("{}"), headers, smlt::http::RequestSettings());

    if(resp.second != smlt::http::HTTP_NO_ERROR) {
        S_ERROR("Error fetching connect token");
        return smlt::optional<std::string>();
    }

    if(resp.first.status_code != 200) {
        S_ERROR(_F("Couldn't fetch json from: {0} ({1})").format(url, resp.first.status_code));
        return smlt::optional<std::string>();
    }

    auto response_content = resp.first.content;

    if(response_content.empty()) {
        S_ERROR("JSON request returned no content");
        return smlt::optional<std::string>();
    }

    /* DC99: the token comes as plain bytes with the empty end cut off (1 KB instead of ~8 KB of text) */
    if(response_content.size() < 1024 || response_content.size() > NETCODE_CONNECT_TOKEN_BYTES) {
        S_ERROR("Connect token is the wrong size: {0}", response_content.size());
        return smlt::optional<std::string>();
    }
    response_content.resize(NETCODE_CONNECT_TOKEN_BYTES, '\0');
    return response_content;
}

void SessionListScene::join_session(uint64_t id) {
    if(is_joining_session()) {
        return;
    }

    S_INFO("Attempting to join session: {0}", id);

    message_box(
        _T("Attempting to join the session.\nPlease wait..."),
        _T("Joining the game"), MESSAGE_BOX_TYPE_MODAL
    );

    fetch_token_promise_ = smlt::cr_async([=]() -> std::string {
        auto token_maybe = fetch_connect_token(id);
        if(!token_maybe) {
            message_box(_T("Unable to join :("), _T("There was a problem joining the game"), MESSAGE_BOX_TYPE_OK);
            return "";
        }

        return token_maybe.value();
    });
}

void SessionListScene::load() {
    reset_config();

    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    build_menu_widgets();

    set_menu_actions({
        MenuAction{'L', "<", "LTrigger", [&]() {}},
        MenuAction{'R', ">", "RTrigger", [&]() {}},
        MenuAction{'X', _T("RANKINGS"), "X", [&](){
            if(!is_joining_session()) transition_activate("rankings");
        }},
        MenuAction{'Y', _T("HOST"), "Y", [&](){
            host_room();
        }},
        MenuAction{'A', _T("JOIN"), "Fire1", [&](){
            if(!game_frame_) {
                return;
            }

            if(game_frame_->packed_children().size() <= 1) {
                return;
            }

            auto selected = game_frame_->packed_children()[1]->focused_in_chain();
            if(selected && selected->data->exists("session_id")) {
                message_box(_T("Joining the game.\nPlease wait..."), _T("Requesting to join the game"), MESSAGE_BOX_TYPE_MODAL);

                auto id = selected->data->get<uint64_t>("session_id");

                auto conn = std::make_shared<smlt::sig::Connection>();
                *conn = smlt::get_app()->signal_frame_finished().connect([=]() {
                    static bool done = false;
                    if(!done) {
                        done = true;
                        return;
                    }

                    join_session(id);
                    conn->disconnect();
                });
            }
        }},
        MenuAction{'B', _T("CANCEL"), "Fire2", [&](){transition_activate("menu");}}
    });

    initialize_music();
}

static unicode format_name(const unicode& name) {
    if(name.length() > 10) {
        return name.slice((int32_t) 0, (int32_t) 7) + "...";
    }

    return name;
}

void SessionListScene::fetch_game_list() {
    fetch_promise_ = smlt::cr_async([=]() -> bool {
        auto opts = get_options();
        std::string url = _F("{0}://{1}/ds/rooms?page={2}&protocol_id={3}").format(
            opts->protocol(), opts->domain, page_number_ + 1, ONLINE_PROTOCOL_ID
        );

        auto json_maybe = make_json_request(opts, scenes, url);
        if(!json_maybe) {
            return false;
        }

        auto json = json_maybe.value();

        if(!json->has_key("sessions")) {
            S_ERROR("Invalid session list response");
            return false;
        }

        auto sessions = json["sessions"];

        has_next_ = json["has_next"]->to_bool().value_or(false);
        has_prev_ = json["has_prev"]->to_bool().value_or(false);

        if(!json["message"]->is_null()) {
            auto message = json["message"]->to_str();
            if(message) {
                message_->set_text(message.value());
                message_->set_visible(true);
            } else {
                message_->set_visible(false);
            }
        } else {
            message_->set_visible(false);
        }


        std::set<uint64_t> seen_sessions;

        auto new_row = [&](const std::string& host_name, const std::string& pcount, const std::string& status, const uint64_t id, const std::string& platform_name) {
            seen_sessions.insert(id);

            smlt::ui::Frame* row = nullptr;
            if(session_row_cache_.count(id)) {
                row = session_row_cache_.at(id);

                assert(row->data->get<uint64_t>("session_id") == id);

                auto host = row->packed_children()[0];
                host->set_text(format_name(host_name));

                auto players = row->packed_children()[1];
                players->set_text(pcount);

                auto statuslbl = row->packed_children()[2];
                statuslbl->set_text(status);
            } else {
                auto host = overlay_->ui->new_widget_as_label(host_name);
                host->resize(128 * ui_scale(), -1);
                host->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD);

                auto players = overlay_->ui->new_widget_as_label(pcount);
                players->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD);
                players->resize(128 * ui_scale(), -1);

                auto statuslbl = overlay_->ui->new_widget_as_label(status);
                statuslbl->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD);
                statuslbl->resize(164 * ui_scale(), -1);

                auto platform_image_from_name = [](const std::string& name) -> smlt::TexturePtr {
                    auto tex = menu_texture(name);
                    if(!tex) {
                        return menu_texture("unknown");
                    } else {
                        return tex;
                    }
                };

                auto platformlbl = overlay_->ui->new_widget_as_image(
                    platform_image_from_name(platform_name)
                );

                platformlbl->resize(16 * ui_scale(), 16 * ui_scale());

                row = overlay_->ui->new_widget_as_frame("");
                row->set_space_between(2 * ui_scale());
                row->set_background_colour(smlt::Colour::NONE);
                row->set_foreground_colour(smlt::Colour::NONE);
                row->set_border_colour(smlt::Colour::NONE);
                row->set_border_width(0);

                row->data->stash(id, "session_id");

                row->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
                row->pack_child(host);
                row->pack_child(players);
                row->pack_child(statuslbl);
                row->pack_child(platformlbl);
                row->pack_child(overlay_->ui->new_widget_as_label("", 160));

                /* First row is headings, we don't want that selectable */
                auto rows = game_frame_->packed_children().size();
                if(rows > 0) {
                    row->signal_focused().connect([=]() {
                        row->set_background_image(selector_);
                        row->set_background_colour(smlt::Colour::WHITE);
                    });

                    row->signal_blurred().connect([=]() {
                        row->set_background_colour(smlt::Colour::NONE);
                    });
                }

                session_row_cache_[id] = row;
            }
            game_frame_->pack_child(row);
        };

        /* Make sure we clear everything before rebuilding */
        rebuild_game_frame();

        for(std::size_t i = 0; i < sessions->size(); ++i) {
            smlt::cr_yield();

            auto node = sessions[i];

            uint64_t id = node["id"]->to_int().value_or(0);
            if(SessionListScene::our_session_ids.count(id)) {
                S_INFO("Ignoring our own session in list");
                continue;
            }

            std::string name = node["host_name"]->to_str().value_or("ERROR");
            auto count = node["player_count"]->to_int().value_or(4);
            auto status = node["status"]->to_str().value_or("LOBBY");

            if(status == "FINISHED") {
                S_INFO("Ignoring finished match");
                continue;
            }

            auto status_str = (status == "LOBBY") ? "In the Lobby" : "Playing a Match";
            auto ip_address = node["ip_address"]->to_str().value_or("");
            auto platform_name = node["host_platform"]->to_str().value_or("unknown");

            smlt::cr_yield();

            new_row(name, _F("{0} / 4").format(count), status_str, id, platform_name);
        }

        /* Rebuild the focus chain based on display order */
        int i = 0;
        for(auto& row: game_frame_->packed_children()) {
            row->set_focus_next(nullptr);
            row->set_focus_previous(nullptr);

            if(i > 1) {
                row->set_focus_previous(game_frame_->packed_children()[i - 1]);
            }
            ++i;
        }

        /* Remove any sessions that didn't come back in the last response */
        for(auto it = session_row_cache_.begin(); it != session_row_cache_.end();) {
            if(!seen_sessions.count(it->first)) {
                it->second->destroy();
                it = session_row_cache_.erase(it);
            } else {
                ++it;
            }
        }

        /* Focus the first item if nothing is focused and we have some */
        if(game_frame_->packed_children().size() > 1) {
            if(game_frame_->packed_children()[1]->focused_in_chain() == nullptr) {
                game_frame_->packed_children()[1]->focus();
            }
        }

        show_button('R', has_next_);
        show_button('L', has_prev_);

        const bool empty = game_frame_->packed_children().size() <= 1;
        show_button('A', !empty);
        if(!nobody_) {
            nobody_ = overlay_->ui->new_widget_as_label(_T("No games right now. Press Y to host one!"));
            nobody_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD);
            nobody_->set_anchor_point(0.5f, 0.5f);
            nobody_->move_to(window->width() / 2, window->height() / 2);
        }
        nobody_->set_visible(empty);

        return true;
    });
}

bool SessionListScene::is_joining_session() const {
    return fetch_token_promise_.is_initialized() && !fetch_token_promise_.is_ready();
}

bool SessionListScene::is_ready_to_join() const {
    return fetch_token_promise_.is_initialized() && fetch_token_promise_.is_ready();
}

void SessionListScene::rebuild_game_frame() {
    if(game_frame_) {
        /* Unpack, but don't destroy the children as we may put them back.
         * DC99: from the end, as each one leaves the list we're looking at. Going forwards skipped rows, and a
         * skipped row whose room had closed stayed in the frame after it was destroyed. */
        while(game_frame_->packed_children().size() > 1) {
            auto child = game_frame_->packed_children().back();
            game_frame_->unpack_child(child, smlt::ui::CHILD_CLEANUP_RETAIN);
        }
    } else {
        game_frame_ = overlay_->ui->new_widget_as_frame("");
        game_frame_->set_background_colour(smlt::Colour::NONE);
        game_frame_->set_foreground_colour(smlt::Colour::NONE);
        game_frame_->set_border_colour(smlt::Colour::NONE);
        game_frame_->set_anchor_point(0.5f, 1.0f);
        game_frame_->move_to(window->width() / 2, window->height() - (96 * ui_scale()));
        game_frame_->set_space_between(0);

        auto host = overlay_->ui->new_widget_as_label(_T("Host"));
        host->resize(128 * ui_scale(), -1);
        host->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);

        auto players = overlay_->ui->new_widget_as_label(_T("Players"));
        players->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
        players->resize(128 * ui_scale(), -1);

        auto statuslbl = overlay_->ui->new_widget_as_label(_T("Status"));
        statuslbl->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
        statuslbl->resize(164 * ui_scale(), -1);

        smlt::ui::Frame* row = overlay_->ui->new_widget_as_frame("");
        row->set_space_between(2);
        row->set_background_colour(smlt::Colour(0.1, 0.1, 0.1, 0.5f));
        row->set_foreground_colour(smlt::Colour::NONE);
        row->set_border_colour(smlt::Colour::NONE);
        row->set_border_width(0);

        host->set_text_colour(HIGHLIGHT_COLOUR);
        players->set_text_colour(HIGHLIGHT_COLOUR);
        statuslbl->set_text_colour(HIGHLIGHT_COLOUR);

        row->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
        row->pack_child(host);
        row->pack_child(players);
        row->pack_child(statuslbl);
        row->pack_child(overlay_->ui->new_widget_as_label("", 192));

        game_frame_->pack_child(row);
    }
}

void SessionListScene::build_menu_widgets() {
    auto hw = window->width() / 2;

    message_ = overlay_->ui->new_widget_as_label("This is a message");
    message_->set_background_colour(smlt::Colour(0.1, 0.1, 0.1, 0.5f));
    message_->set_text_colour(smlt::Colour::from_bytes(255, 232, 93, 192));
    message_->set_anchor_point(0.5f, 1.0f);
    message_->set_text_alignment(smlt::ui::TEXT_ALIGNMENT_CENTER);
    message_->move_to(hw, window->height() - (4 * ui_scale()));
    message_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD);
    message_->set_visible(false);

    title_ = overlay_->ui->new_widget_as_label(_T("ONLINE GAMES"));
    title_->set_anchor_point(0.5f, 1.0f);
    title_->move_to(hw, window->height() - (32 * ui_scale()));
    title_->set_text_colour(smlt::Colour::WHITE);
    title_->set_border_colour(smlt::Colour::NONE);
    title_->set_font("Kanit", 50 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);

    selector_ = menu_texture("selector");

    connection_warning_ = overlay_->ui->new_widget_as_label("Error fetching sessions, unstable connection?");
    connection_warning_->set_background_colour(smlt::Colour::YELLOW);
    connection_warning_->set_anchor_point(0.5f, 1.0f);
    connection_warning_->set_padding(2 * ui_scale());
    connection_warning_->move_to(hw, window->height() - (4 * ui_scale()));
    connection_warning_->set_font("Kanit", 20 * ui_scale(), smlt::FONT_WEIGHT_NORMAL, smlt::FONT_STYLE_NORMAL);
    connection_warning_->set_text_colour(smlt::Colour::RED);
    connection_warning_->set_visible(false);

    fetch_game_list();
}


void SessionListScene::update(float dt) {
    if(update_transition(dt)) {
        return;
    }

    const float TIME_BETWEEN_REFRESHES = 10.0f;

    handle_message_box_input();

    if(check_actions()) {
        return;
    }

    if(is_joining_session()) {
        return;
    }

    if(is_ready_to_join()) {
        S_INFO("Ready to join... parsing token");
        auto token = fetch_token_promise_.value();
        if(!token.empty()) {
            S_INFO("Token retrieved, switching to game lobby");
            scenes->activate("game_lobby", LOBBY_MODE_PUBLIC_CLIENT, token);
            return;
        } else {
            S_ERROR("Received empty token");
            fetch_token_promise_ = smlt::Promise<std::string>();
        }
    }

    if(!fetch_promise_.is_initialized()) {
        time_since_last_check_ += dt;
        if(time_since_last_check_ > TIME_BETWEEN_REFRESHES) {
            fetch_game_list();
        }
    } else if(fetch_promise_.is_ready()) {
        if(!fetch_promise_.value()) {
            S_ERROR("Error fetching game list");
            connection_warning_->set_visible(true);
            fetch_promise_ = smlt::Promise<bool>();
            return;
        } else {
            connection_warning_->set_visible(false);
            fetch_promise_ = smlt::Promise<bool>();
            time_since_last_check_ = 0.0f;
            return;
        }
    }

    /* If someone pushes the trigger to change page, then submit immediately
     * FIXME: Prevent spamming the triggers? */
    if(has_next_ && input->axis_was_pressed("RTrigger")) {
        page_number_++;
        time_since_last_check_ = TIME_BETWEEN_REFRESHES;
    } else if(has_prev_ && input->axis_was_pressed("LTrigger")) {
        page_number_ = (page_number_ > 0) ? page_number_ - 1 : 0;
        time_since_last_check_ = TIME_BETWEEN_REFRESHES;
    }

    if(input->axis_was_pressed("Vertical")) {
        smlt::ui::Widget* focused = nullptr;
        /* DC99: there is no list until the server's first answer */
        if(game_frame_ && game_frame_->packed_children().size() > 1) {
            focused = game_frame_->packed_children()[1]->focused_in_chain();
        }

        if(focused) {
            auto nav_sound = app->shared_assets->find_sound("SFXNavigate");
            camera_->play_sound(nav_sound);

            if(input->axis_value("Vertical") > 0) {
                if(focused != focused->first_in_focus_chain()) {
                    focused->focus_previous_in_chain();
                }
            } else {
                if(focused != focused->last_in_focus_chain()) {
                    focused->focus_next_in_chain();
                }
            }
        }
    }
}

void SessionListScene::unload() {
    /* Don't do anything until the promise has finished or we'll get a crash */
    if(fetch_promise_.is_initialized()) {
        smlt::cr_await(fetch_promise_);
    }
}
