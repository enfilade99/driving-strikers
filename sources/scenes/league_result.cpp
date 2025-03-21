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

#include "league_result.h"
#include "base/game_config_holder.h"
#include "../behaviours/car.h"


void LeagueResult::load() {
    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    persp_stage_ = new_stage();
    persp_camera_ = persp_stage_->new_camera();
    persp_pipeline_ = compositor->render(persp_stage_, persp_camera_);
    //persp_pipeline_->set_priority(smlt::RENDER_PRIORITY_FOREGROUND);
    link_pipeline(persp_pipeline_);

    smlt::MeshLoadOptions opts;
#ifdef __DREAMCAST__
    opts.override_texture_extension = ".dtex";
#endif

    bool read_blocked = smlt::get_app()->vfs->read_blocking_enabled();

    /* We can disable read-blocking because we're always going to be starting
     * a new CD track here */
    if(read_blocked) {
        smlt::get_app()->vfs->disable_read_blocking();
    }

    auto car_body = persp_stage_->assets->new_mesh_from_file("assets/models/celica/celica.dcm");
    auto car_wheel = persp_stage_->assets->new_mesh_from_file("assets/models/celica/celica-wheel.dcm");

    assert(car_body);
    assert(car_wheel);

    if(!config) {
        set_config(GameConfig());
    }

    result_ = calculate_position(config.get());
    result_ = std::max(result_, 1);

    /* Unlock the bonus stage */
    if(result_ <= 1) {
        get_options()->special_stage_unlocked = true;
        get_options()->save();
    }

    build_widgets();

    if(result_ <= 3) {
        scr_[0] = persp_stage_->assets->new_particle_script_from_file("assets/particles/fireworks_red.spart");
        scr_[1] = persp_stage_->assets->new_particle_script_from_file("assets/particles/fireworks_blue.spart");
        scr_[2] = persp_stage_->assets->new_particle_script_from_file("assets/particles/fireworks_yellow.spart");

        for(int i = 0; i < 10; ++i) {
            ps_.push_back(Firework{rgen_.float_in_range(0.5, 2.5f), nullptr});
        }
    }

    if(read_blocked) {
        smlt::get_app()->vfs->enable_read_blocking();
    }

    set_menu_actions({
        MenuAction{'A', _T("CONTINUE"), "Fire1", [&]() { scenes->activate("credits"); }}
    });

    /* We initialize the theme music on the league results after loading all the
     * assets */
    initialize_music("Music[Theme]");

    auto sound = smlt::get_app()->shared_assets->find_sound("Congratulations");
    if(sound) {
        camera_->play_sound(sound);
    }
}

void LeagueResult::update(float dt) {
    if(update_transition(dt)) {
        return;
    }

    check_actions();

    int i = 0;
    for(auto& entry: ps_) {
        if(!entry.ps) {
            entry.time_till_next -= dt;
            if(entry.time_till_next <= 0.0f) {
                auto ps = persp_stage_->new_particle_system(scr_[rgen_.int_in_range(0, 2)]);
                ps->move_to(rgen_.float_in_range(-6, 6), rgen_.float_in_range(-4, 4), -18);
                ps->set_destroy_on_completion(true);
                ps->signal_destroyed().connect([this, i] {
                    ps_[i].time_till_next = rgen_.float_in_range(0.5, 2.5f);
                    ps_[i].ps = nullptr;
                });
                ps->scale_by(rgen_.float_in_range(0.5, 1.5));

                entry.ps = ps;
            }
        }
        ++i;
    }
}

int LeagueResult::calculate_position(GameConfig* config) {
    return config->calculate_league_position();
}

void LeagueResult::unload() {

}

void LeagueResult::build_widgets() {
    auto screen_margin = 64 * ui_scale();
    auto hw = window->width() / 2;
    auto hh = window->height() / 2;

    assert(config);

    if(result_ <= 3) {
        title_ = overlay_->ui->new_widget_as_label(
            _T("CONGRATULATIONS! YOU'RE ") + _F("#{0}").format(result_)
        );
    } else {
        title_ = overlay_->ui->new_widget_as_label(_T("BAD LUCK!"));
    }

    title_->set_anchor_point(0.5f, 0.5f);
    title_->move_to(hw, hh);
    title_->set_text_colour(smlt::Colour::WHITE);
    title_->set_border_colour(smlt::Colour::NONE);
    title_->set_font("Kanit", smlt::ui::Px(50 * ui_scale()), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);

    if(result_ == 1) {
        subtitle_ = overlay_->ui->new_widget_as_label(_T("You unlocked Sky High Hoops!"));
        subtitle_->set_anchor_point(0.5f, 0.0f);
        subtitle_->move_to(hw, screen_margin + (64 * ui_scale()));
        subtitle_->set_text_colour(smlt::Colour::WHITE);
        subtitle_->set_border_colour(smlt::Colour::NONE);
        subtitle_->set_font("Kanit", smlt::ui::Px(30 * ui_scale()), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    }
}
