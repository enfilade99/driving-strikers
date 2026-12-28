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

#include "auth.h"
#include "../networking/network_manager.h"
#include "../networking/http/client.h"
#include "../behaviours/car.h"
#include "game_lobby.h"
#include "base/netconnect.h"
#include "../networking/dc99_online.h"
#include <simulant/utils/json.h>
#include "../options.h"
#include "../constants.h"
#include "../networking/http/utils.h"

#define MEMORY_CHECKPOINT() \
    do { auto _app = smlt::get_platform(); \
    printf("\nFREE: %" PRIu64 "(%s:%d)\n\n", _app->available_ram_in_bytes(), __FILE__, __LINE__); } while(0)


#if !defined(__DREAMCAST__)
#undef MEMORY_CHECKPOINT
#define MEMORY_CHECKPOINT() do {} while(0)
#endif

/*
 * FIXME!
 *
 * - Protocol should be https if the client supports it
 */

/* DC99: no website sign-in. The game says who it is and gets a pass for this session */
bool AuthScene::refresh_auth_token() {
    auto opts = get_options();
    auto p = smlt::http::post(
        _F("{0}://{1}/ds/login").format(opts->protocol(), opts->domain),
        smlt::http::QueryParams(),
        std::string("{\"name\": \"") + smlt::network::json_escape(opts->player_name.encode()) + "\", \"v\": 3}",   /* VERSION in ds_lobby.py */
        smlt::http::Headers{{"Content-Type", "application/json"}, {"X-Reality-Jump-Token", opts->auth_token}},   /* keeps our name if we were on before */
        smlt::http::RequestSettings()
    );

    if(p.second != smlt::http::HTTP_NO_ERROR || p.first.status_code != 200) {
        S_WARN("Login failed: {0}/{1}", p.second, p.first.status_code);
        return false;
    }

    auto json = smlt::json_parse(p.first.content);
    opts->auth_token = json["token"]->to_str().value_or("");
    opts->username = unicode(json["name"]->to_str().value_or(""), "utf-8");
    return !opts->auth_token.empty();
}


AuthScene::AuthCodeStatus AuthScene::generate_auth_code() {
#ifdef __DREAMCAST__
    if(!network_device_needs_connection_to_work()) {
        problem_ = "No network found.\nIs the cable plugged in?";
        url_->set_text(_T("Starting the network..."));
        if(!start_lan(&cancelled_)) return AUTH_CODE_STATUS_FAILED;
    }
#endif
    /* The first packets on a network that just woke up often get lost, so one failed try means nothing.
     * Keep going by ourselves instead of sending the player back to the menu to press ONLINE again */
    problem_ = "Couldn't reach DC99 Online.\nPlease try again in a moment.";
    url_->set_text(_T("Connecting..."));
    const auto give_up = smlt::TimeKeeper::now_in_us() + 30 * 1000000ull;
    for(int tries = 1; !cancelled_; ++tries) {
#ifdef __DREAMCAST__
        const bool found = find_server();
#else
        const bool found = true;
#endif
        if(found && !cancelled_ && refresh_auth_token()) {
            printf("DC99LOGIN ok, try %d\n", tries);
            return AUTH_CODE_STATUS_READY;
        }
        printf("DC99LOGIN try %d failed (%s)\n", tries, found ? "login" : "no answer");
        if(smlt::TimeKeeper::now_in_us() > give_up) break;
        if(!cancelled_) url_->set_text(_F("Still trying... ({0})").format(tries + 1));
        smlt::cr_yield_for(smlt::Seconds(1.0f));
    }
    return AUTH_CODE_STATUS_FAILED;
}


void AuthScene::load() {
    initialize_menu("");
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    build_menu_widgets();

    set_menu_actions({
        MenuAction{'B', _T("CANCEL"), "Fire2", [&](){cancelled_ = true; transition_activate("menu");}},
    });

    background_pipeline_->deactivate();
    pipeline_->set_clear_flags(smlt::BUFFER_CLEAR_ALL);
    pipeline_->viewport->set_colour(smlt::Colour::from_bytes(26, 124, 220, 255));
}

void AuthScene::activate() {
    cancelled_ = false;
    if(get_options()->name_chosen) {
        connect();
    } else {
        ask_for_name();
    }
}

void AuthScene::ask_for_name() {
    auto opts = get_options();
    title_->set_text(_T("YOUR NAME"));
    url_->set_text(_F("Press START when done.\nLeave it empty to be {0}").format(opts->player_name.encode()));
    url_->move_to(window->width() / 2, window->height() - 108 * ui_scale());

    keyboard_ = overlay_->ui->new_widget_as_keyboard(smlt::ui::KEYBOARD_MODE_UPPERCASE);
    keyboard_->set_anchor_point(0.5f, 0.0f);
    keyboard_->set_keyboard_integration_enabled(true);
    keyboard_->move_to(window->width() / 2, 64 * ui_scale());
    keyboard_->cursor_to_char('Q');
    keyboard_->set_text("");

    auto done = [this](bool changed, const unicode& text) {
        auto o = get_options();
        if(changed && text.length()) o->player_name = text.replace(" ", "_").substr(0, 16);
        o->name_chosen = true;
        o->unsaved = true;
        o->save_if_needed();
        keyboard_->set_visible(false);
        keyboard_wait_ = 0.25f;     /* the same press shouldn't also cancel */
        title_->set_text("DC99 ONLINE");
        url_->set_text(_T("Please wait..."));
        url_->move_to(window->coordinate_from_normalized(0.5f, 0.5f));
        connect();
    };
    keyboard_->signal_done().connect([=](const unicode& text) { done(true, text); });
    keyboard_->signal_cancelled().connect([=]() { done(false, unicode()); });
}

void AuthScene::connect() {
    MEMORY_CHECKPOINT();
    signed_in_already_ = smlt::cr_async([&]() -> AuthCodeStatus {
        MEMORY_CHECKPOINT();

        return generate_auth_code();
    });
}

void AuthScene::build_menu_widgets() {
    title_ = overlay_->ui->new_widget_as_label("DC99 ONLINE");
    title_->set_font("Kanit", 50 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    title_->set_anchor_point(0.5f, 1.0f);
    title_->move_to(window->width() / 2, window->height() - (32 * ui_scale()));

    url_ = overlay_->ui->new_widget_as_label(_T("Please wait..."));
    url_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD, smlt::FONT_STYLE_NORMAL);
    url_->set_anchor_point(0.5f, 0.5f);
    url_->move_to(window->coordinate_from_normalized(0.5f, 0.5f));
}

void AuthScene::update(float dt) {
    if(!is_active()) {
        return;
    }

    if(keyboard_ && keyboard_->is_visible()) return;
    if(keyboard_wait_ > 0.0f) {
        keyboard_wait_ -= dt;
        return;
    }

    if(check_actions()) {
        return;
    }

    if(update_transition(dt)) {
        return;
    }

    MEMORY_CHECKPOINT();

    if(!signin_link_generated_) {
        if(!signed_in_already_.is_ready()) {
            return;
        }

        cancel_message_box();

        MEMORY_CHECKPOINT();
        /* OK so we're ready, what do we do? */
        auto status = signed_in_already_.value();
        if(status == AUTH_CODE_STATUS_READY) {
            /* We can go straight to the session list */
            scenes->activate("session_list");
        } else if(status == AUTH_CODE_STATUS_FAILED) {
            MEMORY_CHECKPOINT();
            /* Something went wrong! */
            message_box(
                problem_,
                "DC99 Online"
            ).then([&](MessageBoxResult) {
                // Make sure we hang up before returning to the menu
                network_device_disconnect();
                scenes->activate("menu");
            });
            MEMORY_CHECKPOINT();
        }
        signin_link_generated_ = true;
        return;
    }

    MEMORY_CHECKPOINT();
    MEMORY_CHECKPOINT();

    if(handle_message_box_input()) {
        MEMORY_CHECKPOINT();
        return;
    }

    /* Allow going back to the main menu */
    if(input->axis_was_pressed("Fire2")) {
        MEMORY_CHECKPOINT();
        scenes->activate("menu");
    }
}

void AuthScene::unload() {
    cancelled_ = true;
    if(signed_in_already_.is_initialized()) smlt::cr_await(signed_in_already_);
}
