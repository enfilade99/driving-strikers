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

#include "../options.h"
#include "language_select.h"


bool use_language(const std::string& code) {
    auto bin = smlt::get_app()->shared_assets->find_binary(code + "-arb");
    if(code.empty() || !bin) return false;
    smlt::get_app()->activate_language_from_arb_data(bin->data(), bin->data_size_in_bytes());
    return true;
}

void LanguageSelectScene::load() {
    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    set_menu_actions({
        MenuAction{'A', _T("SELECT"), "Fire1", [&]() {
            auto widget = first_widget_->focused_in_chain();
            if(widget && widget->data->exists("arb_name")) {
                std::string arb_name = widget->data->get<std::string>("arb_name");
                auto bin = smlt::get_app()->shared_assets->find_binary(arb_name);
                smlt::get_app()->activate_language_from_arb_data(
                    bin->data(),
                    bin->data_size_in_bytes()
                );

                /* DC99: saved when the menu opens */
                auto code = arb_name.substr(0, arb_name.size() - 4);
                if(get_options()->language != code) {
                    get_options()->language = code;
                    get_options()->unsaved = true;
                }

                scenes->activate("menu");
            } else {
                // FIXME: Play invalid sound
                S_ERROR("Invalid selection");
            }
        }}
#ifdef __DREAMCAST__
        #if !IS_DEMO_MODE || IS_NETDEMO_MODE
            , MenuAction{'B', _T("BACK"), "Fire2", [&]() {
                 scenes->activate("vmu_select");
             }}
        #endif
#else
       , MenuAction{'B', _T("BACK"), "Fire2", [&]() {
                      scenes->activate("title");
                  }}
#endif
    });

    int hw = window->width() / 2;

    title_ = overlay_->ui->new_widget_as_label("CHOOSE A LANGUAGE");
    title_->set_anchor_point(0.5f, 1.0f);
    title_->move_to(hw, window->height() - 32);
    title_->set_text_colour(smlt::Colour::WHITE);
    title_->set_border_colour(smlt::Colour::NONE);
    title_->set_font("Kanit", 50 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);


    const char* flags [] = {
        "uk",
        "spain",
        "france",
        "italy",
        "germany",
        "portugal",
        "brazil"
    };

    const char* codes [] = {
        "en-us",
        "es",
        "fr",
        "it",
        "de",
        "pt",
        "pt-br"
    };

    int count = sizeof(codes) / sizeof(const char*);

    int flag_w = 128;
    int flag_h = 64;

    if(window->height() > (480 * 2)) {
        flag_w *= 2;
        flag_h *= 2;
    }

    int border = 4;

    flag_w += (border * 2);
    flag_h += (border * 2);

    int padding = 64;
    int ypadding = 48;

    int offx = (window->width() / 2) - (((3 * flag_w) + (padding * 2)) / 2);
    int offy = (window->height() / 2) + (((3 * flag_h) + (ypadding)) / 2);

    for(int row = 0; row < 3; ++row) {
        for(int col = 0; col < 3; ++col) {
            int i = (row * 3) + col;

            if(i >= count) {
                break;
            }

            auto tex = smlt::get_app()->shared_assets->find_texture(codes[i]);
            auto widget = overlay_->ui->new_widget_as_image(tex);
            widget->resize(flag_w - (border * 2), flag_h - (border * 2));
            int x = offx + ((i % 3) * (widget->width() + padding));
            int y = offy - ((i / 3) * (widget->height() + ypadding));

            if(i >= 6) {
                x = offx + (1 * (widget->width() + padding));
            }

            widget->set_border_width(4);
            widget->signal_focused().connect([=]() {
                widget->set_border_colour(smlt::Colour::WHITE);
            });

            widget->signal_blurred().connect([=]() {
                widget->set_border_colour(smlt::Colour::NONE);
            });

            auto arb_name = _F("{0}-arb").format(codes[i]);

            if(smlt::get_app()->shared_assets->find_binary(arb_name)) {
                widget->data->stash(arb_name, "arb_name");
            } else {
                widget->set_opacity(0.25f);
            }

            if(i == 0) {
                first_widget_ = widget;
                widget->set_border_colour(smlt::Colour::WHITE);
            } else {
                widget->set_border_colour(smlt::Colour::NONE);
                widget->set_focus_previous(last_widget_);
                last_widget_->set_focus_next(widget);
            }

            widget->set_anchor_point(0.0f, 1.0f);
            widget->move_to(x, y);

            last_widget_ = widget;

            ++i;
        }
    }

    first_widget_->focus();
}

void LanguageSelectScene::activate() {
    initialize_music();
}

void LanguageSelectScene::deactivate() {

}

void LanguageSelectScene::update(float dt) {
    if(!is_active()) {
        return;
    }

    if(update_transition(dt)) {
        return;
    }

    check_actions();

    auto focus_next = [&]() {
        auto next = first_widget_->focused_in_chain()->next_in_focus_chain();
        if(next) {
            next->focus();
        } else {
            first_widget_->focus();
        }

        auto focused = first_widget_->focused_in_chain();
        show_button('A', focused->data->exists("arb_name"));
    };

    auto focus_prev = [&]() {
        auto prev = first_widget_->focused_in_chain()->previous_in_focus_chain();
        if(prev) {
            prev->focus();
        } else {
            last_widget_->focus();
        }

        auto focused = first_widget_->focused_in_chain();
        show_button('A', focused->data->exists("arb_name"));
    };

    auto focused_index = [&]() -> int {
        int j = 0;
        auto focused = first_widget_->focused_in_chain();
        while(focused->previous_in_focus_chain()) {
            ++j;
            focused = focused->previous_in_focus_chain();
        }

        return j;
    };

    auto focus = [&](int i) {
        if(i < 0) {
            i = 0;
        } else if(i > 6) {
            i = 6;
        }

        int j = focused_index();

        if(i == j) {
            return;
        }

        if(i < j) {
            while(focused_index() != i) {
                focus_prev();
            }
        } else {
            while(focused_index() != i) {
                focus_next();
            }
        }
    };

    const float sensitivity = 0.15f;

    if(input->axis_was_pressed("Horizontal")) {
        auto v = input->axis_value("Horizontal");
        if(v > sensitivity) {
            focus_next();
        } else if(v < -sensitivity) {
            focus_prev();
        }
    } else if(input->axis_was_pressed("Vertical")) {
        auto v = input->axis_value("Vertical");
        if(v > sensitivity) {
            int f = focused_index();
            if(f == 6) {
                focus(f - 2);  // Brazil special case
            } else {
                focus(f - 3);
            }
        } else if(v < -sensitivity) {
            focus(focused_index() + 3);
        }
    }
}

