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

#include <simulant/utils/json.h>

#include "../networking/network_manager.h"

#include "modem_dial.h"

#define MEMORY_CHECKPOINT() \
    do { auto _app = smlt::get_platform(); \
    printf("\nFREE: %" PRIu64 "(%s:%d)\n\n", _app->available_ram_in_bytes(), __FILE__, __LINE__); } while(0)


#if !defined(__DREAMCAST__)
#undef MEMORY_CHECKPOINT
#define MEMORY_CHECKPOINT() do {} while(0)
#endif


void ModemDialScene::load() {
    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    build_menu_widgets();

    stage_ = new_stage();
    ball_camera_ = stage_->new_camera();
    ball_pipeline_ = compositor->render(stage_, ball_camera_);
    link_pipeline(ball_pipeline_);

    stage_->new_light_as_directional();

    target_scene_ = get_load_arg<std::string>(0);

    ball_ = smlt::get_app()->shared_assets->find_mesh("ball");
    ball_actor_ = stage_->new_actor_with_mesh(ball_);
    ball_actor_->move_to(0.0f, 0.0f, -40.0f);

    circle_light_ = stage_->new_light_as_point(smlt::Vec3(), smlt::Colour::YELLOW);
    circle_light_->move_to(ball_actor_->position());
}

void ModemDialScene::activate() {
    connection_succeeded_ = smlt::cr_async([=]() {
        return establish_connection();
    });
}

void ModemDialScene::build_menu_widgets() {
    title_ = overlay_->ui->new_widget_as_label(_T("NOW DIALLING"));
    title_->set_font("Kanit", 50, smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    title_->set_anchor_point(0.5f, 1.0f);
    title_->move_to(window->width() / 2, window->height() - 32);

    status_ = overlay_->ui->new_widget_as_label(_T("Attempting to connect"));
    status_->set_font("Kanit", 30, smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    status_->set_anchor_point(0.5f, 0.0f);
    status_->move_to(window->width() / 2, 32);
}

void ModemDialScene::update(float dt) {
    if(!is_active()) {
        return;
    }

    if(update_transition(dt)) {
        return;
    }

    if(handle_message_box_input()) {
        return;
    }

    /* If we failed to connect return to the menu when the player presses A on the
     * message box */
    if(connection_failed_) {
        return;
    }

    check_actions();

    time_since_activated_ += dt;

    float dia = ball_->aabb().max_dimension() * 1.1f;

    circle_light_->move_to(
        ball_actor_->position().x + __builtin_sinf(time_since_activated_) * dia,
        ball_actor_->position().y,
        ball_actor_->position().z + __builtin_cosf(time_since_activated_) * dia
    );

    if(connection_succeeded_.is_initialized() && connection_succeeded_.is_ready() && time_since_activated_ > 5.0f) {
        if(connection_succeeded_.value()) {
            scenes->activate(target_scene_);
            return;
        } else {
            connection_succeeded_ = smlt::Promise<bool>();
            message_box(_T("There was a problem connecting\nto the network"), "", MESSAGE_BOX_TYPE_OK).then([=](const MessageBoxResult&) {
                scenes->activate("menu");
            });
            connection_failed_ = true;
            status_->set_text(progress_.message);
        }
    } else {
        if(!progress_.message.empty() && (progress_.message != status_->text())) {
            status_->set_text(progress_.message);
        }
    }

    ball_actor_->rotate_global_z_by(smlt::Degrees(-180.0f * dt));
}

void ModemDialScene::unload() {
    pipeline_->destroy();
    stage_->destroy();
}
