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

#include "logo_parade.h"
#include "../constants.h"
#include "base/menu.h"

void LogoParadeScene::load() {
    overlay_ = new_stage();
    camera_ = overlay_->new_camera_for_ui();
    pipeline_ = compositor->render(overlay_, camera_);
    link_pipeline(pipeline_);

    logos_.push_back("assets/ui/logo_256.dtex");
    logos_.push_back("assets/${RENDERER}/logos/realityjump.dtex");
    logos_.push_back("assets/${RENDERER}/logos/simulant.dtex");
    logos_.push_back("assets/${RENDERER}/logos/loading.dtex");

#if IS_NETDEMO_MODE
    logos_.push_back("assets/logos/disclaimer.dtex");
#endif

    load_next_image();
}

void LogoParadeScene::activate() {
    auto p = smlt::cr_async(std::bind(&LogoParadeScene::fade_in_out_image, this));
    promise_ = std::make_shared<PromiseHolder>(p);
}

void LogoParadeScene::deactivate() {
    if(promise_) {
        smlt::cr_await(promise_->promise_);
    }

    smlt::cr_await(assets_promise_);

    image_->destroy();
    current_logo_->set_garbage_collection_method(smlt::GARBAGE_COLLECT_PERIODIC);
}

void LogoParadeScene::update(float) {
    if(promise_->promise_.is_ready()) {
        if(!logos_.empty()) {
            load_next_image();
            auto p = smlt::cr_async(std::bind(&LogoParadeScene::fade_in_out_image, this));
            promise_ = std::make_shared<PromiseHolder>(p);
        } else {
            scenes->activate("title");
            return;
        }
    }
}

void LogoParadeScene::fade_in_out_image() {
#ifdef __DREAMCAST__
    const float fade_time = 0.5f;
    const float display_time = 3.0f;
#else
    const float fade_time = 0.25f;
    const float display_time = 1.0f;
#endif

    float timer = 0.0f;

    while(timer < fade_time) {
        timer += app->time_keeper->delta_time();
        smlt::cr_yield();

        float x = smlt::clamp(timer / fade_time, 0.0f, 1.0f);
        image_->set_background_colour(
            smlt::Colour(1.0f, 1.0f, 1.0f, x)
        );
    }

    if(counter_ == 1) {
        assets_promise_ = smlt::cr_async(&load_menu_assets_1);
    } else if(counter_ == 2) {
        assets_promise_ = smlt::cr_async(&load_menu_assets_2);
    } else if(counter_ == 4) {
        // 4 == loading image
        assets_promise_ = smlt::cr_async(&load_menu_assets_3);
    }

    timer = 0.0f;
    while(timer < display_time) {
        timer += app->time_keeper->delta_time();
        smlt::cr_yield();
    }

    smlt::cr_await(assets_promise_);

    timer = 0.0f;
    while(timer < fade_time) {
        timer += app->time_keeper->delta_time();
        smlt::cr_yield();

        float x = smlt::clamp(timer / fade_time, 0.0f, 1.0f);
        image_->set_background_colour(
            smlt::Colour(1.0f, 1.0f, 1.0f, 1.0f - x)
        );
    }
}

void LogoParadeScene::load_next_image() {
    smlt::TextureFlags flags;
    flags.filter = smlt::TEXTURE_FILTER_BILINEAR;
    flags.mipmap = smlt::MIPMAP_GENERATE_COMPLETE;

    current_logo_ = overlay_->assets->new_texture_from_file(logos_.front(), flags);
    logos_.pop_front();

    image_ = overlay_->ui->new_widget_as_image(current_logo_);
    image_->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.0f));
    image_->set_anchor_point(0.5f, 0.5f);
    image_->move_to(window->width() * 0.5f, window->height() * 0.5f);
    image_->scale_to(ui_scale().to_float(), ui_scale().to_float(), 1.0f);

    counter_++;
}
