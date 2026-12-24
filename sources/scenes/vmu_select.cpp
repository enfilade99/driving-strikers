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

#include "vmu_select.h"
#include "base/game_config_holder.h"
#include "../behaviours/car.h"
#include "../options.h"

bool use_language(const std::string& code);   /* language_select.cpp */

void VMUSelect::load_vmu(bool reset_hz) {
#ifdef __DREAMCAST__
    if(current_selection_ == -1) {
        return;
    }

    int c = current_selection_ % 4;
    int p = current_selection_ / 4;

    std::string letter;
    letter.push_back((char) 97 + c);

    get_options()->vmu_path = _F(
        "/vmu/{0}{1}/DRIVINGSTRIKERS"
    ).format(letter, p + 1);

    /* Load any existing options */
    if(!get_options()->reload(true)) {
        /* Save if there weren't any */
        get_options()->save();
    }

    if(reset_hz and get_options()->sixty_hz) {
        /* Set sixty_hz to false, save it, and then reload to trigger a video reset */
        get_options()->sixty_hz = false;
        get_options()->save();
        get_options()->reload(true);
    }
#endif
}

void VMUSelect::load() {
    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    build_widgets();

    set_menu_actions({
        MenuAction{'Y', _T("SKIP"), "Y", [&]() {
            scenes->activate("language_select");
        }},
        MenuAction{'A', _T("CONTINUE"), "Fire1", [&]() {
            if(current_selection_ == -1) return;
            load_vmu(false);
            /* DC99: straight to the menu if the language is known. B there still opens the flags */
            scenes->activate(use_language(get_options()->language) ? "menu" : "language_select");
        }},
        MenuAction{'B', _T("BACK"), "Fire2", [&]() {
            scenes->activate("title");
        }},
    });

    /* Force a VMU scan before display */
    rebuild_if_necessary(100.0f);
}

auto detect_vmu = [](int controller, int port) -> bool {
#ifdef __DREAMCAST__
    auto dev = maple_enum_dev(controller, port + 1);
    bool result = dev && dev->valid && dev->info.functions & MAPLE_FUNC_MEMCARD;
    return result;
#else
    return controller == 0 || (controller == 2 && port == 0);
#endif
};

auto detect_save_file = [](int controller, int port) -> bool {
    std::string letter;
    letter.push_back((char) 97 + controller);
    smlt::Path p = _F("/vmu/{0}{1}/DRIVINGSTRIKERS").format(letter, port + 1);

#ifdef __DREAMCAST__
    std::string ps = p.str();
    const char* pc = ps.c_str();
    /* FIXME: Perform some kind of corruption check? */
    file_t f = fs_open(pc, O_RDONLY);
    if(f == FILEHND_INVALID) return false;   /* DC99 */
    const size_t size = fs_total(f);
    fs_close(f);
    if(size != size_t(-1)) {
        S_INFO("Detected save file at: {0} with size {1}", p.str(), size);
        return true;
    } else {
        return false;
    }
#else
    return kfs::path::exists(p.str());
#endif
};

auto detect_space = [](int controller, int port) -> bool {
    /* If there's already a save file, then we're good */
    if(detect_save_file(controller, port)) {
        return true;
    }

#ifdef __DREAMCAST__
    auto dev = maple_enum_dev(controller, port + 1);
    if(dev && dev->valid && dev->info.functions & MAPLE_FUNC_MEMCARD) {
        return vmufs_free_blocks(dev) >= 2;  /* 1kb should be enough... */
    } else {
        return false;
    }
#else
    return controller == 0;
#endif
};

void VMUSelect::rebuild_if_necessary(float dt) {
    /* Rescan regularly to see if the vmus changed */
    time_since_last_scan_ += dt;
    if(time_since_last_scan_ > 1.0f) {
        time_since_last_scan_ = 0.0f;
        if(vmus_changed()) {
            rebuild_vmus();
        }
    }
}

void VMUSelect::update(float dt) {
    _S_UNUSED(dt);

    if(check_actions()) {
        return;
    }

    if(input->axis_was_pressed("X")) {
        /* Same as 'A', but resets the video refresh rate */
        load_vmu(true);
        scenes->activate("language_select");
        return;
    }

    rebuild_if_necessary(dt);

    /* Check to see if the current selection is valid */
    show_button('A', current_selection_ >= 0);

    /* We can't move anything if there are no vmus */
    if(current_selection_ < 0) {
        return;
    }

    auto old_selection = current_selection_;

    if(input->axis_was_pressed("Vertical")) {
        bool down = input->axis_value_hard("Vertical") < 0;
        if(down && current_selection_ < 4 && detect_vmu(current_selection_ % 4, 1) && detect_space(current_selection_ % 4, 1)) {
            current_selection_ += 4;
        } else if(!down && current_selection_ >= 4 && detect_vmu(current_selection_ % 4, 0) && detect_space(current_selection_ % 4, 0)) {
            current_selection_ -= 4;
        }
    }

    if(input->axis_was_pressed("Horizontal")) {
        bool left = input->axis_value_hard("Horizontal") < 0;
        if(left && current_selection_ != 0 && current_selection_ != 4) {
            bool detected = false;

            /* Go left skipping any undetected vmus */
            while(current_selection_ % 4 != 0) {
                current_selection_--;
                detected = detect_vmu(current_selection_ % 4, current_selection_ / 4);
                detected = detected && detect_space(current_selection_ % 4, current_selection_ / 4);

                if(detected) {
                    break;
                }
            }

            /* We got all the way left and didn't find anything, so revert back */
            if(!detected) {
                current_selection_ = old_selection;
            }
        } else if(!left && current_selection_ != 3 && current_selection_ != 7) {
            bool detected = false;

            /* Go right skipping any undetected vmus */
            while(current_selection_ % 4 != 3) {
                current_selection_++;
                detected = detect_vmu(current_selection_ % 4, current_selection_ / 4);
                detected = detected && detect_space(current_selection_ % 4, current_selection_ / 4);
                if(detected) {
                    break;
                }
            }

            /* We got all the way left and didn't find anything, so revert back */
            if(!detected) {
                current_selection_ = old_selection;
            }
        }
    }

    if(old_selection != current_selection_) {
        vmus_[current_selection_]->focus();
    }
}


void VMUSelect::unload() {

}

bool VMUSelect::vmus_changed() {
#ifdef __DREAMCAST__
    std::set<int> found;

    /* Detect connected vmus */
    int i = 0;
    for(int c = 0; c < 4; ++c) {
        for(int p = 0; p < 2; ++p) {
            auto dev = maple_enum_dev(c, p + 1);
            if(dev && dev->valid && dev->info.functions & MAPLE_FUNC_MEMCARD) {
                found.insert(i);
            }

            ++i;
        }
    }

    if(found == available_vmus_) {
        return false;
    }

    available_vmus_ = found;
#endif

    return true;
}

void VMUSelect::rebuild_vmus() {
    auto screen_margin = 32;
    auto hw = window->width() / 2;
    auto h = window->height();
    auto hh = h / 2;

    for(auto& vmu: vmus_) {
        if(vmu) {
            vmu->destroy();
            vmu = nullptr;
        }
    }

    for(auto& col: columns_) {
        if(col) {
            col->destroy();
            col = nullptr;
        }
    }

    int idx = 0;

    auto xgap = 8;
    auto width = (vmu_image_->width() * 4) + (xgap * 3);

    for(int j = 0; j < 2; ++j) {
        int yshift = (j == 1) ? -1 : 1;

        for(int i = 0; i < 4; ++i) {
            float xshift = (width * -0.5f) + xgap;
            float x = hw + xshift + ((vmu_image_->width() + xgap) * i);

            if(j == 0) {
                std::string letter;
                letter.push_back((char) 65 + i);
                columns_[i] = overlay_->ui->new_widget_as_label(letter);
                columns_[i]->set_font("Kanit", 30, smlt::FONT_WEIGHT_BOLD);
                columns_[i]->set_anchor_point(0.5f, 1.0f);
                columns_[i]->set_text_alignment(smlt::ui::TEXT_ALIGNMENT_LEFT);
                columns_[i]->move_to(x + (vmu_image_->width() * 0.5f), h - screen_margin - 64);
            }

            bool present = detect_vmu(i, j);

            if(present) {
                vmus_[idx] = overlay_->ui->new_widget_as_image(vmu_image_);
            } else {
                vmus_[idx] = overlay_->ui->new_widget_as_image(vmu_image_silhouette_);
            }

            if(idx > 0) {
                vmus_[idx]->set_focus_previous(vmus_[idx - 1]);
            }

            vmus_[idx]->set_anchor_point(0.0f, 0.5f);
            vmus_[idx]->move_to(
                x,
                hh + (yshift * ((vmu_image_->height() / 2) + 4)) - 32
            );
            vmus_[idx]->set_opacity(0.5f);
            vmus_[idx]->signal_focused().connect([=]() {
                vmus_[idx]->set_opacity(1.0f);
            });
            vmus_[idx]->signal_blurred().connect([=]() {
                vmus_[idx]->set_opacity(0.5f);
            });

            if(present) {
                if(detect_save_file(i, j)) {
                    auto icon = overlay_->ui->new_widget_as_image(vmu_icon_);
                    icon->set_anchor_point(0.5f, 0.5f);
                    icon->set_parent(vmus_[idx]);
                    icon->move_to(vmu_image_->width() / 2, 8);
                    icon->scale_to(1.5f, 0.75f, 1.0f);
                } else if(!detect_space(i, j)) {
                    auto icon = overlay_->ui->new_widget_as_image(vmu_no_space_);
                    icon->set_anchor_point(0.5f, 0.5f);
                    icon->set_parent(vmus_[idx]);
                    icon->set_opacity(0.5f);
                    icon->move_to(vmu_image_->width() / 2, 0);
                }
            }

            ++idx;
        }
    }

    current_selection_ = -1;

    /* Focus the first available vmu */
    for(int i = 0; i < 8; ++i) {
        int c = i % 4;
        int p = i / 4;
        if(detect_vmu(c, p) && detect_space(c, p)) {
            current_selection_ = i;
            vmus_[i]->focus();
            break;
        }
    }
}

void VMUSelect::build_widgets() {
    auto screen_margin = 32;
    auto hw = window->width() / 2;
    auto h = window->height();

    title_ = overlay_->ui->new_widget_as_label(_T("CHOOSE A MEMORY CARD"));
    title_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    title_->set_anchor_point(0.5f, 1.0f);
    title_->move_to(hw, h - screen_margin);

    vmu_image_ = smlt::get_app()->shared_assets->find_texture("vmu");
    vmu_image_silhouette_ = smlt::get_app()->shared_assets->find_texture("vmu-shadow");
    vmu_icon_ = smlt::get_app()->shared_assets->find_texture("vmu-icon");
    vmu_no_space_ = smlt::get_app()->shared_assets->find_texture("vmu-no-space");

    rebuild_vmus();
}
