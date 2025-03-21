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
#include <simulant/utils/json.h>
#include "../options.h"
#include "../constants.h"
#include "deps/qrcodegen.h"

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

const float SIGNIN_REFRESH_IN_SECONDS = 10.0f;

bool AuthScene::refresh_auth_token() {
    MEMORY_CHECKPOINT();

    auto opts = get_options();
    auto p = smlt::http::post(
        _F("{0}://signin.{1}/api/v1/tokens/refresh/").format(opts->protocol(), opts->domain),
        smlt::http::QueryParams(),
        smlt::http::Data{{"game_slug", "driving-strikers"}},
        smlt::http::Headers{
            {"Content-Type", "application/json"},
            {"X-Reality-Jump-Token", opts->auth_token}
        }
    );

    auto ok = (p.second == smlt::http::HTTP_NO_ERROR) && (p.first.status_code == 200);
    if(ok) {
        /* We resave the returned token, in case we decide to cycle tokens
         * on the server when they are refreshed */
        auto content = p.first.content;
        auto json = smlt::json_parse(content);
        opts->auth_token = json["auth_token"]->to_str().value_or("");
        opts->username = unicode(json["username"]->to_str().value_or(""), "utf-8");
        opts->save();

        S_DEBUG("Received auth_token ({0}) and username ({1})", opts->auth_token, opts->username);
    } else {
        S_WARN("Failed to refresh auth_token. Status was: {0}/{1}", p.second, p.first.status_code);
    }

    return ok;
}


AuthScene::AuthCodeStatus AuthScene::generate_auth_code(std::string* auth_code) {
    /* This is run as a background thread and does the following:
     *
     * 1. Connect to the internet if necessary
     * 2. Refreshes any existing token in the config
     * 3. Otherwise, fetches a new token and generates the signin link
     */

    MEMORY_CHECKPOINT();

    /* Before we do anything, we can check to see if we already have an auth token */
    auto opts = get_options();
    if(!opts->auth_token.empty()) {
        if(refresh_auth_token()) {
            S_INFO("Successfully refreshed token");
            return AUTH_CODE_STATUS_READY;  /* We can redirect to the lobby */
        }
    } else {
        S_INFO("No token exists, fetching a new one");
    }

    auto resp = fetch_token();
    if(!resp) {
        S_ERROR("There was a problem fetching the auth code");
        return AUTH_CODE_STATUS_FAILED;
    }

    if(auth_code) *auth_code = resp.value();
    return AUTH_CODE_STATUS_WAITING;  /* We need to wait for the sign in */
}


void AuthScene::load() {
    initialize_menu("");
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    build_menu_widgets();

    set_menu_actions({
        MenuAction{'B', _T("CANCEL"), "Fire2", [&](){transition_activate("menu");}},
    });

    background_pipeline_->deactivate();
    pipeline_->set_clear_flags(smlt::BUFFER_CLEAR_ALL);
    pipeline_->viewport->set_colour(smlt::Colour::from_bytes(26, 124, 220, 255));
}

void AuthScene::activate() {
    MEMORY_CHECKPOINT();
    signed_in_already_ = smlt::cr_async([&]() -> AuthCodeStatus {
        MEMORY_CHECKPOINT();

        if(!smlt::network::internet_available()) {
            return AUTH_CODE_STATUS_FAILED;
        }

        return generate_auth_code(&code_);
    });
}

smlt::optional<std::string> AuthScene::fetch_token() {
    auto opts = get_options();
    auto p = smlt::http::post(
        _F("{0}://signin.{1}/api/v1/codes/").format(opts->protocol(), opts->domain),
        smlt::http::QueryParams(),
        smlt::http::Data{{"game_slug", "driving-strikers"}},
        smlt::http::Headers{{"Content-Type", "application/json"}}
    );

    if(p.second != smlt::http::HTTP_NO_ERROR || p.first.status_code != 200) {
        S_ERROR("Couldn't generate code. Status was: {0} and err value: {1}", p.first.status_code, p.second);
        return smlt::optional<std::string>();
    }

    auto content = p.first.content;
    auto json = smlt::json_parse(content);
    return json["code"]->to_str();
}

void AuthScene::build_menu_widgets() {
    auto tex = smlt::get_app()->shared_assets->find_texture("realityjump");
    title_ = overlay_->ui->new_widget_as_image(tex);
    title_->scale_to(0.5f * ui_scale(), 0.5f * ui_scale(), 0.5f * ui_scale());
    title_->set_anchor_point(0.5f, 1.0f);
    title_->move_to(window->width() / 2, window->height() - (32 * ui_scale()));

    description_ = overlay_->ui->new_widget_as_label(
        _T("Online play requires a Reality Jump account.\nPlease visit the following address\non another device to sign in")
    );

    description_->set_anchor_point(0.5f, 1.0f);
    description_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD, smlt::FONT_STYLE_NORMAL);
    description_->move_to(window->coordinate_from_normalized(0.5f, 0.75f));

    url_ = overlay_->ui->new_widget_as_label(_T("Please wait..."));
    url_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD, smlt::FONT_STYLE_NORMAL);
    url_->set_anchor_point(0.5f, 0.5f);
    url_->move_to(window->coordinate_from_normalized(0.5f, 0.5f));
}

void AuthScene::check_token(float dt) {
    auto opts = get_options();

    MEMORY_CHECKPOINT();

    time_since_last_check_ += dt;
    if(time_since_last_check_ > SIGNIN_REFRESH_IN_SECONDS) {
        time_since_last_check_ = 0.0f;

        std::string url = _F("{0}://signin.{1}/api/v1/codes/{2}/").format(opts->protocol(), opts->domain, code_);
        auto pair = smlt::http::get(url);
        auto resp = pair.first;
        auto err = pair.second;

        if(err == smlt::http::HTTP_NO_ERROR && resp.status_code == 200) {
            auto content = resp.content;
            auto json = smlt::json_parse(content);
            auto is_active = json["is_active"]->to_bool();
            if(!is_active) {
                S_ERROR("Token has expired");
                message_box(_T("Token has expired, please try again."), "Token Expired").then([&](MessageBoxResult) {
                    scenes->activate("menu");
                });
            } else {
                auto token_valid = !json["auth_token"]->is_null();
                if(!token_valid) {
                    S_INFO("Token not yet authorized");
                    return;
                } else {
                    auto token = json["auth_token"]->to_str();
                    if(token) {
                        auto opts = get_options();
                        opts->auth_token = token.value();
                        opts->username = unicode(json["username"]->to_str().value_or(""), "utf-8");
                        opts->save();
                        scenes->activate("session_list");
                    } else {
                        S_ERROR("Couldn't get auth token");
                        message_box(_T("Error getting authentication token"), "Auth Failed").then([&](MessageBoxResult) {
                            scenes->activate("menu");
                        });
                    }
                }
            }
        } else {
            /* Bad times! */
            S_ERROR("Failure checking token: {0}/{1}", err, resp.status_code);
        }
    }
    MEMORY_CHECKPOINT();
}

void AuthScene::update(float dt) {
    if(!is_active()) {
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
                _T("Failed to authenticate"),
                "Authentication failed"
            ).then([&](MessageBoxResult) {
                // Make sure we hang up before returning to the menu
                network_device_disconnect();
                scenes->activate("menu");
            });
            MEMORY_CHECKPOINT();
        } else {
            signin_link_generated_ = true;
            auto opts = get_options();
            auto signin_url = _F("{0}://signin.{1}/{2}").format(opts->protocol(), opts->domain, code_);

            uint8_t tmp[qrcodegen_BUFFER_LEN_MAX];
            uint8_t buffer[qrcodegen_BUFFER_LEN_MAX];

            qrcodegen_encodeText(
                signin_url.c_str(),
                tmp, buffer,
                qrcodegen_Ecc_MEDIUM,
                qrcodegen_VERSION_MIN,
                qrcodegen_VERSION_MAX,
                qrcodegen_Mask_AUTO,
                true
            );

            int size = qrcodegen_getSize(buffer);

            qr_code_image_ = overlay_->assets->new_texture(
                32, 32, smlt::TEXTURE_FORMAT_RGBA_1US_4444
            );

            std::vector<uint16_t> new_data(32 * 32);

            // uint16_t colour = ((14 >> 4) << 12) | ((67 >> 4) << 8) | ((119 >> 4) << 4) | 15;
            uint16_t colour = 15;

            for(auto y = 0; y < size; ++y) {
                for(auto x = 0; x < size; ++x) {
                    auto target_idx = (y * 32) + (x);
                    if(qrcodegen_getModule(buffer, x, y)) {
                        new_data[target_idx] = colour;
                    } else {
                        new_data[target_idx] = 0;
                    }
                }
            }

            qr_code_image_->set_data((uint8_t*) &new_data[0], new_data.size() * 2);
            qr_code_ = overlay_->ui->new_widget_as_image(qr_code_image_);
            qr_code_->scale_to(5.0f, 5.0f, 5.0f);
            qr_code_->set_anchor_point(0.5f, 1.0f);
            qr_code_->move_to(window->width() / 2, (window->height() / 2) - 32);

            url_->set_text(signin_url);
        }
        return;
    }

    MEMORY_CHECKPOINT();
    /* We're not signed in, and nothing went wrong, so wait until we get authed */
    check_token(dt);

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
    smlt::cr_await(signed_in_already_);
}
