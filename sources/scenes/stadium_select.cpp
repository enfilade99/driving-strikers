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
#include "stadium_select.h"
#include "stadiums.h"
#include "new_game.h"

void StadiumSelect::load() {
    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    /* In case we unlocked the bonus stadium */
    get_options()->reload();

    stage_ = new_stage();
    persp_camera_ = stage_->new_camera();
    persp_camera_->set_perspective_projection(
        smlt::Degrees(45.0f), window->aspect_ratio(), 1.0f, 250.0f
    );
    persp_pipeline_ = compositor->render(stage_, persp_camera_);
    link_pipeline(persp_pipeline_);

    /* We need the config to know where to go next */
    assert(has_config());

    bool bonus_unlocked = get_options()->special_stage_unlocked;

    stadiums_ = load_stadiums(false, bonus_unlocked);

    /* Insert random stadium at the front so that it's the default */
    Stadium random;
    random.code = "RND";
    random.name = _T("Random");
    stadiums_.insert(stadiums_.begin(), random);

    if(!bonus_unlocked) {
        Stadium unlock;
        unlock.code = "UNL";
        unlock.name = "???";
        stadiums_.push_back(unlock);
    }

    carousel_ = generate_carousel(1.0f, -1.0f);

    auto chevron_right = smlt::get_app()->shared_assets->find_texture("chevron_right");
    auto chevron_left = smlt::get_app()->shared_assets->find_texture("chevron_left");

    right_chevron_ = overlay_->ui->new_widget_as_image(chevron_right);
    right_chevron_->scale_to(ui_scale().to_float(), ui_scale().to_float(),
                             1.0f);

    left_chevron_ = overlay_->ui->new_widget_as_image(chevron_left);
    left_chevron_->scale_to(ui_scale().to_float(), ui_scale().to_float(), 1.0f);

    auto vp_width = smlt::get_app()->window->height() * menu_aspect();
    auto rightx = (smlt::get_app()->window->width() / 2) + (vp_width / 2);
    auto leftx = (smlt::get_app()->window->width() / 2) - (vp_width / 2);

    auto right_pos = smlt::Vec2(
        rightx - (16 * ui_scale()),
        smlt::get_app()->window->height() / 2
    );

    auto left_pos = smlt::Vec2(
        leftx + (16 * ui_scale()),
        smlt::get_app()->window->height() / 2
    );

    left_chevron_->set_anchor_point(0.0f, 0.5f);
    left_chevron_->move_to(left_pos);

    right_chevron_->set_anchor_point(1.0f, 0.5f);
    right_chevron_->move_to(right_pos);


    set_menu_actions({
        MenuAction{'A', _T("NEXT"), "Fire1", std::bind(&StadiumSelect::select, this)},
        MenuAction{'B', _T("BACK"), "Fire2", std::bind(&StadiumSelect::back_up, this)},
    });

    show_button('Y', false);

    /* Header Team Select */
    header_ = overlay_->ui->new_widget_as_label(_T("STADIUM SELECT"));
    header_->set_font("Kanit", 50 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    header_->set_anchor_point(0.5f, 1.0f);
    header_->set_text_colour(smlt::Colour::WHITE);
    header_->move_to(smlt::Vec2(window->width() / 2, int(window->height() - (16 * ui_scale()))));

    /* We preload an ad now to give it time */
    NewGameScene::preload_ad();
}

smlt::ActorPtr StadiumSelect::generate_carousel(float ratio, float y_shift, const std::vector<Stadium>& exclude) {
    auto actor = stage_->new_actor();

    float width = 7.5f;

    int i = 0;

    auto section = (2.0f * smlt::PI) / (stadiums_.size() - exclude.size());

    carousel_stadiums_.clear();
    for(auto& stadium: stadiums_) {
        if(std::find(exclude.begin(), exclude.end(), stadium) != exclude.end()) {
            continue;
        }

        smlt::ui::Widget* title = stage_->ui->new_widget_as_label(stadium.name);
        title->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
        title->set_text_colour(smlt::Colour::WHITE);
        title->background_material()->set_cull_mode(smlt::CULL_MODE_BACK_FACE);
        title->border_material()->set_cull_mode(smlt::CULL_MODE_BACK_FACE);
        title->foreground_material()->set_cull_mode(smlt::CULL_MODE_BACK_FACE);
        title->scale_by(1.0f / ui_scale().to_float());

        std::string tex_name = _F("{0}_preview").format(stadium.code.str());
        auto tex = smlt::get_app()->shared_assets->find_texture(tex_name);
        assert(tex);

        smlt::cr_yield();

        float x = __builtin_cosf((section * i) + (smlt::PI * 0.5f)) * (width);
        float z = __builtin_sinf((section * i) + (smlt::PI * 0.5f)) * (-width);

        title->set_anchor_point(0.5f, 0.5f);
        title->move_to(x, 4.0f * ratio, -z);
        title->set_parent(actor);
        title->rotate_to(smlt::Quaternion::look_rotation(smlt::Vec3(x, 0, -z).normalized()));

        auto img = stage_->ui->new_widget_as_image(tex);
        img->set_parent(title);
        img->set_anchor_point(0.5f, 0.5f);
        img->move_to(0.0f, -3.50f * ratio, 0.0f);
        img->background_material()->set_cull_mode(smlt::CULL_MODE_BACK_FACE);
        img->foreground_material()->set_cull_mode(smlt::CULL_MODE_BACK_FACE);
        img->resize(128, 96);
        img->scale_by(ui_scale().to_float()); // Undo scaling by parent

        /* If we're in touch screen mode, make sure we activate whatever is
         * selected */
        if(touch_mode_enabled()) {
            img->signal_clicked().connect([=]() {
                if(i == carousel_selection_) {
                    select();
                } else {
                    carousel_selection_ = i;
                    target_rotation_ =
                        smlt::Quaternion(
                            smlt::Degrees(),
                            smlt::Degrees(360.0f * (carousel_selection_ / float(carousel_stadiums_.size()))),
                            smlt::Degrees()
                            );
                }
            });
        }

        ++i;
        stadium_widgets_[stadium.code.str()] = img;
        carousel_stadiums_.push_back(stadium);
    }

    actor->scale_to(-0.038f, 0.038f * ratio, 0.038f);
    actor->move_to(0, y_shift, -width * 3.0f);
    return actor;
}

static auto index_of = [](const std::vector<Stadium>& cs, const Stadium& c) -> int32_t {
    auto it = std::find(cs.begin(), cs.end(), c);
    if(it == cs.end()) {
        return -1;
    }

    return std::distance(cs.begin(), it);
};

void StadiumSelect::update(float dt) {
    if(update_transition(dt)) {
        return;
    }

    if(selected_widget_) {
        /* OK so we've already selected something, so let's flash the
         * thing! */
        flash_ += 20.0f * dt * flash_direction_;
        if(flash_ > 1.0f) {
            flash_ = 1.0f;
            flash_direction_ = -flash_direction_;
        } else if (flash_ < 0.0f) {
            flash_ = 0.0f;
            flash_direction_ = -flash_direction_;
        }

        selected_widget_->set_background_colour(smlt::Colour(1, 1, 1, flash_));
        return;
    }

    if(input->axis_was_pressed("Horizontal") || left_chevron_->is_pressed() || right_chevron_->is_pressed()) {
        auto v = input->axis_value_hard("Horizontal");

        if(left_chevron_->is_pressed()) {
            v = -1.0f;
            left_chevron_->force_release();
        }

        if(right_chevron_->is_pressed()) {
            v = 1.0f;
            right_chevron_->force_release();
        }

        v = smlt::clamp(v, -1.0f, 1.0f);

        auto ssize = int(carousel_stadiums_.size());
        carousel_selection_ = (carousel_selection_ + v) % ssize;
        if(carousel_selection_ < 0) {
            carousel_selection_ += ssize;
        }

        auto sound = smlt::get_app()->shared_assets->find_sound("SFXNavigate");
        if(sound) {
            camera_->play_sound(sound);
        }

        target_rotation_ =
            smlt::Quaternion(
                smlt::Degrees(),
                smlt::Degrees(360.0f * (carousel_selection_ / float(ssize))),
                smlt::Degrees()
            );
    }

    if(carousel_) {
        carousel_->rotate_to(
            carousel_->rotation().slerp(target_rotation_, std::min(1.0f, 16.0f * dt))
        );
    }

    check_actions();
}

void StadiumSelect::ready() {
    Stadium s = carousel_stadiums_[selected_stadium_];

    if(s.code == "UNL") {
        // Don't do anything if someone clicks the "Unlock" icon
        return;
    }

    if(s.code != "RND") {
        config->chosen_stadium = s;
    }

    transition_activate("new_game");
}

void StadiumSelect::select() {
    auto selected = carousel_stadiums_[carousel_selection_];

    /* Don't allow selection of the unlocked stadium */
    if(selected.code == "UNL") {
        auto sound = smlt::get_app()->shared_assets->find_sound("SFXNavigate");
        if(sound) {
            camera_->play_sound(sound);
        }
        return;
    }

    auto i = index_of(stadiums_, selected);;
    assert(i != -1);
    selected_stadium_ = i;

    auto sound = smlt::get_app()->shared_assets->find_sound("SFXConfirm");
    float duration = 0.35f;

#ifdef USE_VOICES
    duration = 2.0f;
    if(selected.code != "RND") {
        auto sound_name = selected.code.c_str();
        sound = smlt::get_app()->shared_assets->find_sound(sound_name);
    }    
#endif

    if(sound) {
        camera_->play_sound(sound);
    }

    selected_widget_ = stadium_widgets_.at(selected.code.str());
    next_ = smlt::cr_async([&]() {
        smlt::cr_yield_for(smlt::Seconds(duration));
        ready();
    });
}

void StadiumSelect::back_up() {
    transition_activate("menu");
}

