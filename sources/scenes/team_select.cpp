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
#include "team_select.h"
#include "clubs.h"

void TeamSelect::load() {
    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    stage_ = new_stage();
    persp_camera_ = stage_->new_camera();
    persp_camera_->set_perspective_projection(
        smlt::Degrees(45.0f), window->aspect_ratio(), 1.0f, 250.0f
    );
    persp_pipeline_ = compositor->render(stage_, persp_camera_);
    link_pipeline(persp_pipeline_);

    /* We need the config to know where to go next */
    assert(has_config());

    clubs_ = load_clubs();
    carousel_ = generate_carousel(1.0f, (config->type == GAME_TYPE_LEAGUE) ? -1.0f : 0.0f);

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

    auto hw = window->width() / 2;

    if(config->type == GAME_TYPE_MATCH) {
        qtex_ = smlt::get_app()->shared_assets->find_texture("question");
        assert(qtex_);

        lhs_ = overlay_->ui->new_widget_as_image(qtex_);

        auto vs = overlay_->ui->new_widget_as_label(_T("VS"));
        vs->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD);

        rhs_ = overlay_->ui->new_widget_as_image(qtex_);

        lhs_->set_anchor_point(1.0f, 0.0f);
        lhs_->move_to(hw - (48  * ui_scale()), 96 * ui_scale());
        lhs_->resize(64 * ui_scale(), 64 * ui_scale());

        vs->set_anchor_point(0.5f, 0.0f);
        vs->move_to(hw, 96 * ui_scale());

        rhs_->set_anchor_point(0.0f, 0.0f);
        rhs_->move_to(hw + (48 * ui_scale()), 96 * ui_scale());
        rhs_->resize(64 * ui_scale(), 64 * ui_scale());
    }

    set_menu_actions({
        MenuAction{'A', _T("SELECT"), "Fire1", std::bind(&TeamSelect::select, this)},
        MenuAction{'B', _T("BACK"), "Fire2", std::bind(&TeamSelect::back_up, this)},
    });

    show_button('Y', false);

    if(touch_mode_enabled()) {
        show_button('A', false);
    }
}

smlt::ActorPtr TeamSelect::generate_carousel(float ratio, float y_shift, const std::vector<Club>& exclude) {
    auto actor = stage_->new_actor();

    float width = 6.0f;

    int i = 0;

    auto section = (2.0f * smlt::PI) / (clubs_.size() - exclude.size());

    club_widgets_.clear();
    carousel_clubs_.clear();
    selected_widget_ = nullptr;

    for(auto& club: clubs_) {
        if(std::find(exclude.begin(), exclude.end(), club) != exclude.end()) {
            continue;
        }

        smlt::ui::Widget* title = nullptr;

        std::string logo_name = _F("{0}_logo").format(club.initials.str());
        auto logo = smlt::get_app()->shared_assets->find_texture(logo_name);
        assert(logo);

        title = stage_->ui->new_widget_as_image(logo);
        title->scale_by(0.25f);
        title->background_material()->set_cull_mode(smlt::CULL_MODE_BACK_FACE);
        title->foreground_material()->set_cull_mode(smlt::CULL_MODE_BACK_FACE);

        std::string tex_name = _F("{0}_shield").format(club.initials.str());
        auto tex = smlt::get_app()->shared_assets->find_texture(tex_name);
        assert(tex);

        smlt::cr_yield();

        float x = __builtin_cosf((section * i) + (smlt::PI * 0.5f)) * (width);
        float z = __builtin_sinf((section * i) + (smlt::PI * 0.5f)) * (-width);

        title->set_anchor_point(0.5f, 0.5f);
        title->move_to(x, 2.7f * ratio, -z);
        title->set_parent(actor);
        title->rotate_to(smlt::Quaternion::look_rotation(smlt::Vec3(x, 0, -z).normalized()));

        smlt::ui::Image* img = stage_->ui->new_widget_as_image(tex);
        img->set_parent(title);
        img->set_anchor_point(0.5f, 0.5f);
        img->move_to(0.0f, -2.60f * ratio, 0.0f);
        img->background_material()->set_cull_mode(smlt::CULL_MODE_BACK_FACE);
        img->foreground_material()->set_cull_mode(smlt::CULL_MODE_BACK_FACE);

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
                            smlt::Degrees(360.0f * (carousel_selection_ / float(carousel_clubs_.size()))),
                            smlt::Degrees()
                        );
                }
            });
        }

        ++i;
        club_widgets_[club.initials.str()] = img;
        carousel_clubs_.push_back(club);
    }

    actor->scale_to(-0.038f, 0.038f * ratio, 0.038f);
    actor->move_to(0, y_shift, -width * 3.0f);
    return actor;
}

auto index_of = [](const std::vector<Club>& cs, const Club& c) -> int32_t {
    auto it = std::find(cs.begin(), cs.end(), c);
    if(it == cs.end()) {
        return -1;
    }

    return std::distance(cs.begin(), it);
};

void TeamSelect::update(float dt) {
    if(update_transition(dt)) {
        return;
    }

    if(countdown_to_next_team_ > 0.0f) {
        countdown_to_next_team_ -= dt;

        if(countdown_to_next_team_ <= 0.0f) {
            carousel_->destroy();
            carousel_ = generate_carousel(1.0f, 0.0f, {clubs_[selected_club_[TEAM_A]]});

            current_choice_ = TEAM_B;

            carousel_selection_ = 0;
            target_rotation_ = smlt::Quaternion(
                smlt::Degrees(),
                smlt::Degrees(360.0f * (carousel_selection_ / float(carousel_clubs_.size()))),
                smlt::Degrees()
                );

            freeze_input_ = false;
            selected_widget_ = nullptr;
        }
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

    if(freeze_input_) {
        // Don't do anything else here if input is frozen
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

        auto ssize = int(carousel_clubs_.size());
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
                smlt::Degrees(360.0f * (carousel_selection_ / float(carousel_clubs_.size()))),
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

void TeamSelect::ready() {
    if(current_choice_ == TEAM_MAX) {
        if(config->type == GAME_TYPE_LEAGUE) {
            config->chosen_club = config->first_club;
            transition_activate("league_table");
        } else if(config->type == GAME_TYPE_CUP) {
            config->chosen_club = config->first_club;
            transition_activate("world_cup");
        } else {
            transition_activate("stadium_select");
        }
    }
}

void TeamSelect::select() {
    if(freeze_input_) {
        return;
    }

    auto play_sound_and_ready = [&](Club selected_club) {
#ifdef USE_VOICES
        auto sound = smlt::get_app()->shared_assets->find_sound(
            selected_club.initials.str()
        );
        float duration = 2.0f;
#else
        auto sound = smlt::get_app()->shared_assets->find_sound(
            "SFXConfirm"
        );
        float duration = 0.35f;
#endif
        if(sound) {
            camera_->play_sound(sound);
        }

        selected_widget_ = club_widgets_.at(selected_club.initials.str());

        next_ = smlt::cr_async([=]() {
            smlt::cr_yield_for(smlt::Seconds(duration));
            ready();
        });
    };

    if(current_choice_ < TEAM_MAX) {
        if(config->type == GAME_TYPE_MATCH && current_choice_ == TEAM_A) {
            auto selected_club = carousel_clubs_[carousel_selection_];
            selected_club_[TEAM_A] = index_of(clubs_, selected_club);

            if(lhs_) {
                auto shield_name = _F("{0}_shield").format(selected_club.initials.str());
                lhs_->set_background_image(
                    smlt::get_app()->shared_assets->find_texture(shield_name)
                );
            }

#ifdef USE_VOICES
            auto sound_name = selected_club.initials.str();
            float duration = 1.5f;
#else
            auto sound_name = "SFXConfirm";
            float duration = 0.15f;
#endif

            auto sound = smlt::get_app()->shared_assets->find_sound(
                sound_name
            );

            if(sound) {
                camera_->play_sound(sound);
            }

            freeze_input_ = true;
            countdown_to_next_team_ = duration;
            selected_widget_ = club_widgets_.at(selected_club.initials.str());
        } else {
            auto selected_club = carousel_clubs_[carousel_selection_];
            selected_club_[current_choice_] = index_of(clubs_, selected_club);

            if(rhs_) {
                auto shield_name = _F("{0}_shield").format(selected_club.initials.str());
                rhs_->set_background_image(
                    smlt::get_app()->shared_assets->find_texture(shield_name)
                );
            }

            config->first_club = clubs_[selected_club_[TEAM_A]];
            config->second_club = clubs_[selected_club_[TEAM_B]];  // Only used for quick match

            current_choice_ = TEAM_MAX;

            play_sound_and_ready(selected_club);
        }
    } else {
        auto selected_club = carousel_clubs_[carousel_selection_];
        play_sound_and_ready(selected_club);
    }
}

void TeamSelect::back_up() {
    if(freeze_input_) {
        return;
    }

    if(current_choice_ == TEAM_MAX) {
        show_button('Y', false);
        show_button('A', true);
        rhs_->set_background_image(qtex_);
        current_choice_ = TEAM_B;
    } else if(current_choice_ == TEAM_B) {
        lhs_->set_background_image(qtex_);
        current_choice_ = TEAM_A;

        carousel_->destroy();
        carousel_ = generate_carousel(1.0f, 0.0f);
        carousel_selection_ = 0;
        target_rotation_ = smlt::Quaternion(
            smlt::Degrees(),
            smlt::Degrees(360.0f * (carousel_selection_ / float(carousel_clubs_.size()))),
            smlt::Degrees()
        );
    } else {
        transition_activate("menu");
    }
}

void TeamSelect::unload() {

}

