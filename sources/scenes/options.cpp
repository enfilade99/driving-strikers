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

#include "options.h"
#include "../options.h"
#include "version.h"
#include "../constants.h"
#include "../input.h"

void OptionsScene::load() {
    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    build_widgets();

    S_INFO("Widgets built");

    set_menu_actions({
        MenuAction{'A', _T("CHANGE"), "Fire1", std::bind(&OptionsScene::on_change, this)},
        MenuAction{'B', _T("SAVE"), "Fire2", std::bind(&OptionsScene::back_up, this)}
    });

    S_INFO("Reading options\n");

    auto opts = get_options();

    name_chooser_->packed_children().back()->set_text(opts->player_name);
    game_length_chooser_->packed_children().back()->set_text(_T("3 MINUTES"));


    if(mode_aspect_chooser_) {
        mode_aspect_chooser_->packed_children().back()->set_text(opts->widescreen ? _T("ON") : _T("OFF"));
    }

    sfx_confirm_ = app->shared_assets->find_sound("SFXConfirm");
    sfx_navigate_ = app->shared_assets->find_sound("SFXNavigate");

    S_INFO("Loaded scene");
}

void OptionsScene::back_up() {
    if(!actions_disabled_){
        save();
        scenes->activate("menu");
    }
}

void OptionsScene::update_bba_options() {
    if(!bba_method_) {
        return;
    }

#ifdef __DREAMCAST__
    /* Hide most of the bba boxes if the method is DHCP */
    auto focused = name_chooser_->focused_in_chain();
    auto text = bba_method_->packed_children().back()->text();
    if(focused == bba_method_) {
        bool visible = text == _T("STATIC");

        if(visible) {
            bba_method_->set_focus_next(bba_ip_);
        } else {
            bba_method_->set_focus_next(nullptr);
        }

        bba_dns_->set_visible(visible);
        bba_gateway_->set_visible(visible);
        bba_ip_->set_visible(visible);
        bba_subnet_->set_visible(visible);
    }
#endif
}

void OptionsScene::change_video_mode(bool sixty) {
#ifdef __DREAMCAST__
    if(sixty) {
        vid_set_mode(DM_640x480_NTSC_IL, PM_RGB565);
    } else {
        vid_set_mode(DM_640x480_PAL_IL, PM_RGB565);
    }
#endif
}

void OptionsScene::on_change() {
    auto focused = dynamic_cast<smlt::ui::Frame*>(name_chooser_->focused_in_chain().operator smlt::ui::Widget *());

    if(!focused) {
        return;
    }

    if(focused == name_chooser_) {
        if(!keyboard_->is_visible()) {
            keyboard_->set_visible(true);
            keyboard_->cursor_to_char('1');
            keyboard_->set_text(focused->packed_children().back()->text());
        }
    } else {
        if(focused->data->exists("choices")) {
            auto choices = focused->data->get<std::vector<unicode>>("choices");
            auto child = focused->packed_children().back();
            auto text = child->text();
            auto index = std::distance(choices.begin(), std::find(choices.begin(), choices.end(), text));
            index = (index + 1) % choices.size();
            text = choices.at(index);
            const auto was = child->text();
            child->set_text(text);

            /* DC99: one button can't do two things, so the other action gets the one that came free */
            for(auto& row: button_choosers_) {
                if(row != focused) continue;
                for(auto& other: button_choosers_) {
                    if(other != row && other->packed_children().back()->text() == text) other->packed_children().back()->set_text(was);
                }
            }
            if(focused == control_chooser_) name_gas_row();

            if(focused == mode_aspect_chooser_) {
                auto opts = get_options();
                opts->widescreen = text == _T("ON");
                update_cameras();
            }

            if(focused == hz_chooser_) {
                auto opts = get_options();
                opts->sixty_hz = text == _T("ON");
                change_video_mode(opts->sixty_hz);
            }
        }

        /* If we have bba options, then check if focused is one of those -
         * in which case fire up a keyboard for IP address entry */
        if(bba_method_ && ip_keyboard_) {
            message_box(
                _T("These settings are read only.\nPlease configure them with a browser\ndisc such as XDPv4 or PlanetWeb.")
            );
            /*
            if(focused == bba_ip_ || focused == bba_gateway_ || focused == bba_subnet_ || focused == bba_dns_) {
                if(ip_keyboard_->is_visible()) {
                    ip_keyboard_->activate();
                } else {
                    ip_keyboard_->set_visible(true);
                    ip_keyboard_->set_target(focused->packed_children().back());
                }
            }*/
        }

        update_bba_options();
    }

    sfx_confirm_sound_ = camera_->play_sound(sfx_confirm_);
}

void OptionsScene::activate() {
    initialize_music();
    update_bba_options();
}

void OptionsScene::update(float dt) {
    if(update_transition(dt)) {
        return;
    }

    actions_disabled_ = std::max(actions_disabled_ - dt, 0.0f);

    handle_message_box_input();

    if(is_message_box_active()) {
        return;
    }

    /* Hack: When the keyboard changes to being invisible, this
     * gives us a little time before the actions are enabled again! Otherwise
     * cancelling the keyboard immediately also activates "back" */
    if(keyboard_->is_visible()) {
        actions_disabled_ = 0.25f;
    }

    if(!actions_disabled_) {
        if(input->axis_was_pressed("Vertical")) {
            sfx_navigate_sound_ = camera_->play_sound(sfx_navigate_);
            if(input->axis_value_hard("Vertical") < 0) {
                name_chooser_->focused_in_chain()->focus_next_in_chain();
            } else {
                name_chooser_->focused_in_chain()->focus_previous_in_chain();
            }

            /* Reposition if we scroll too far */
            const int visible = 6;
            auto& children = main_frame_->packed_children();
            const int selected = std::distance(children.begin(), std::find(children.begin(), children.end(), name_chooser_->focused_in_chain()));
            y_scroll_ = std::max(0, selected - visible) * name_chooser_->height();

        } else {
            smlt::ui::Frame* frame = dynamic_cast<smlt::ui::Frame*>((smlt::ui::Widget*) name_chooser_->focused_in_chain());
            smlt::ui::ProgressBar* slider = dynamic_cast<smlt::ui::ProgressBar*>(frame->packed_children().back());
            if(slider && input->axis_was_pressed("Horizontal")) {
                auto v = slider->value();

                if(frame == deadzone_chooser_) {
                    v += input->axis_value("Horizontal") * 0.1;
                    v = smlt::clamp(v, 0.1f, 0.5f);
                    slider->set_value(v);
                    slider->set_text(_F("{0:.1}").format(v));
                } else if(frame == difficulty_chooser_) {
                    v += input->axis_value_hard("Horizontal");
                    v = smlt::clamp(v, 0.0f, 2.0f);
                    slider->set_value(v);
                    slider->set_text("");
                } else {
                    S_ERROR("Unknown slider");
                }
            }
        }

        check_actions();
    }

    /* Update frame position and fading */
    auto screen_margin = 96 * ui_scale();
    smlt::Vec3 desired_position(window->width() / 2, window->height() - screen_margin + y_scroll_, 0);
    main_frame_->move_to_absolute(main_frame_->absolute_position().lerp(desired_position, 5.0f * dt));

    /* Draw anything below the bottom of the screen in decreasing opacity */
    const float y_threshold = screen_margin;
    const float upper = (window->height() - (y_threshold));
    for(auto& child: main_frame_->packed_children()) {
        float y = child->absolute_position().y;
        if(y < y_threshold) {
            float t = y / y_threshold;
            for(auto& desc: child->each_descendent()) {
                if(auto w = dynamic_cast<smlt::ui::Widget*>(&desc)) {
                    w->set_opacity(smlt::clamp(t / 3.0f, 0.0f, 1.0f));
                }
            }
        } else if(y > upper) {
            float t = (y - upper) / y_threshold;
            for(auto& desc: child->each_descendent()) {
                if(auto w = dynamic_cast<smlt::ui::Widget*>(&desc)) {
                    w->set_opacity(smlt::clamp(1.0f - (t * 2.0f), 0.0f, 1.0f));
                }
            }
        } else {
            for(auto& desc: child->each_descendent()) {
                if(auto w = dynamic_cast<smlt::ui::Widget*>(&desc)) {
                    w->set_opacity(1.0f);
                }
            }
        }
    }
}

void OptionsScene::build_widgets() {
    auto opts = get_options();

    auto screen_margin = 96 * ui_scale();
    auto hw = window->width() / 2;

    selector_ = menu_texture("selector");

    title_ = overlay_->ui->new_widget_as_label(_T("OPTIONS"));
    title_->set_anchor_point(0.5f, 1.0f);
    title_->move_to(hw, window->height() - screen_margin + (64 * ui_scale()));
    title_->set_text_colour(smlt::Colour::WHITE);
    title_->set_border_colour(smlt::Colour::NONE);
    title_->set_font("Kanit", 50 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);

    main_frame_ = overlay_->ui->new_widget_as_frame("");
    main_frame_->set_background_colour(smlt::Colour::NONE);
    main_frame_->set_foreground_colour(smlt::Colour::NONE);
    main_frame_->set_border_colour(smlt::Colour::NONE);
    main_frame_->set_padding(4 * ui_scale());
    main_frame_->set_space_between(4 * ui_scale());

    push_chooser(&name_chooser_, _T("NAME"), "");
    push_slider(&difficulty_chooser_, _T("DIFFICULTY"), opts->difficulty, 0.0f, 2.0f, false);
    /* DC99 */
    push_chooser(&control_chooser_, _T("STEERING"), opts->rc ? _T("RC CAR") : _T("POINT"));
    control_chooser_->data->stash(std::vector<unicode>{_T("POINT"), _T("RC CAR")}, "choices");
    static const char* const ACTIONS[] = {"JUMP", "BOOST", "GAS", "REVERSE"};
    for(int i = 0; i < 4; ++i) {
        push_chooser(&button_choosers_[i], _T(ACTIONS[i]), std::string(1, opts->buttons[i]));
        button_choosers_[i]->data->stash(std::vector<unicode>{"A", "B", "X", "Y", "L", "R"}, "choices");
    }
    name_gas_row();
    push_slider(&deadzone_chooser_, _T("DEADZONE"), opts->dead_zone);
    push_chooser(&game_length_chooser_, _T("LENGTH"), _T("3 MINUTES"));
    push_chooser(&rumble_chooser_, _T("RUMBLE"), (opts->rumble_enabled) ? _T("ON") : _T("OFF"));


#ifdef __DREAMCAST__
    S_INFO("About to load DC specific opts");

    /* Widescreen (anamorphic) */
    push_chooser(&mode_aspect_chooser_, _T("WIDESCREEN"), _T("OFF"));
    mode_aspect_chooser_->data->stash(std::vector<unicode>{
        _T("OFF"), _T("ON")
    }, "choices");

    int region = flashrom_get_region();
    int cable = vid_check_cable();

    if(region == FLASHROM_REGION_EUROPE && cable != CT_VGA) {
        bool pal = vid_mode->flags & VID_PAL;
        push_chooser(&hz_chooser_, _T("60hz"), pal ? _T("OFF") : _T("ON"));
        hz_chooser_->data->stash(std::vector<unicode>{
              _T("OFF"), _T("ON")
        }, "choices");
    }

    /* Enable bba options if we (assume) a bba */
    if(net_default_dev && (strcmp(net_default_dev->name, "bba") == 0 || strcmp(net_default_dev->name, "la") == 0)) {
        flashrom_ispcfg_t cfg;

        unicode method = "DHCP";
        std::string ip = "";
        std::string subnet = "255.255.255.0";
        std::string gateway = "";
        std::string dns = "";

        if(flashrom_get_ispcfg(&cfg) >= 0 && (cfg.valid_fields & FLASHROM_ISP_IP)) {
            method = (cfg.method == 0) ? _T("DHCP") : _T("STATIC");
            ip = _F("{0}.{1}.{2}.{3}").format((uint16_t) cfg.ip[0], (uint16_t) cfg.ip[1], (uint16_t) cfg.ip[2], (uint16_t) cfg.ip[3]);
            subnet = _F("{0}.{1}.{2}.{3}").format((uint16_t) cfg.nm[0], (uint16_t) cfg.nm[1], (uint16_t) cfg.nm[2], (uint16_t) cfg.nm[3]);
            gateway = _F("{0}.{1}.{2}.{3}").format((uint16_t) cfg.gw[0], (uint16_t) cfg.gw[1], (uint16_t) cfg.gw[2], (uint16_t) cfg.gw[3]);
            dns = _F("{0}.{1}.{2}.{3}").format((uint16_t) cfg.dns[0][0], (uint16_t) cfg.dns[0][1], (uint16_t) cfg.dns[0][2], (uint16_t) cfg.dns[0][3]);
        }

        push_chooser(&bba_method_, _T("LAN METHOD"), method);
        push_chooser(&bba_ip_, _T("LAN IP ADDRESS"), ip);
        push_chooser(&bba_subnet_, _T("LAN SUBNET MASK"), subnet);
        push_chooser(&bba_gateway_, _T("LAN GATEWAY"), gateway);
        push_chooser(&bba_dns_, _T("LAN DNS ADDRESS"), dns);

        // bba_method_->data->stash(std::vector<unicode>{
        //     _T("DHCP"), _T("STATIC")
        // }, "choices");

        update_bba_options();
    }

/*
    ip_keyboard_ = overlay_->ui->new_widget_as_keyboard();
    ip_keyboard_->set_background_colour(smlt::Colour(0.1f, 0.1f, 0.1f, 0.5f));
    ip_keyboard_->set_border_colour(smlt::Colour::NONE);
    ip_keyboard_->set_anchor_point(0.5f, 1.0f);
    ip_keyboard_->set_keyboard_integration_enabled(true);
    ip_keyboard_->move_to(hw, window->height() - 64);
    ip_keyboard_->set_visible(false);*/
#else
    push_chooser(&mode_fullscreen_, _T("FULLSCREEN"), opts->fullscreen ? _T("ON") : _T("OFF"));
    push_chooser(&mode_resolution_, _T("VIDEO MODE"), _T("AUTO"));

    mode_fullscreen_->data->stash(std::vector<unicode>{
        _T("ON"), _T("OFF")
    }, "choices");

    std::vector<unicode> resolutions = {
        _T("AUTO"),
        _T("640 x 480"),
        _T("1280 x 720"),
        _T("1280 x 960"),
        _T("1600 x 900"),
        _T("1920 x 1080"),
    };

    mode_resolution_->data->stash(resolutions, "choices");

#endif

    main_frame_->set_anchor_point(0.5f, 1.0f);
    main_frame_->move_to(hw, window->height() - screen_margin);


    game_length_chooser_->data->stash(std::vector<unicode>{
        _T("3 MINUTES"), _T("5 MINUTES"), _T("7 MINUTES"), _T("10 MINUTES")
    }, "choices");

    rumble_chooser_->data->stash(std::vector<unicode>{
        _T("ON"), _T("OFF")
    }, "choices");


    for (auto &widget : {name_chooser_,
                         difficulty_chooser_,
                         deadzone_chooser_,
                         game_length_chooser_,
                         rumble_chooser_,
                         mode_aspect_chooser_,
                         hz_chooser_,
                         bba_method_,
                         bba_ip_,
                         bba_subnet_,
                         bba_gateway_,
                         bba_dns_,
                         mode_resolution_,
                         mode_fullscreen_,
                         https_chooser_,
                         upnp_chooser_,
                         control_chooser_,
                         button_choosers_[0], button_choosers_[1], button_choosers_[2], button_choosers_[3]}) {
        if (!widget) {
            continue;
        }

//        auto child = widget->packed_children().back();
//        if(widget->data->exists("choices")) {
//            child->set_text(unicode(widget->data->get<std::vector<unicode>>("choices").front()).upper());
//        }

        widget->signal_focused().connect([=]() {
            widget->set_background_image(selector_);
            widget->set_background_colour(smlt::Colour::WHITE);
        });

        widget->signal_blurred().connect([=]() {
            widget->set_background_colour(smlt::Colour::NONE);
        });
    }

    update_bba_options();

    name_chooser_->focus();

    keyboard_ = overlay_->ui->new_widget_as_keyboard(smlt::ui::KEYBOARD_MODE_UPPERCASE);
    keyboard_->set_anchor_point(0.5f, 0.0f);
    keyboard_->set_keyboard_integration_enabled(true);
    keyboard_->move_to(hw, 64 * ui_scale());
    keyboard_->set_visible(false);
    keyboard_->signal_done().connect([&](const unicode& text) {
        auto entry = name_chooser_->packed_children().back();
        keyboard_->set_visible(false);

        // Truncate to 16 characters, disallow spaces
        entry->set_text(text.replace(" ", "_").substr(0, 16));
    });

    keyboard_->signal_cancelled().connect([=]() {
        keyboard_->set_visible(false);
    });

    version_ = overlay_->ui->new_widget_as_label(get_game_version());
    version_->set_anchor_point(0.0f, 0.0f);
    version_->set_font("Kanit", 20 * ui_scale());
    version_->move_to(32 * ui_scale(), 20 * ui_scale());
}

/* Without RC steering the stick is the gas, and that button is a second boost */
void OptionsScene::name_gas_row() {
    const bool rc = control_chooser_->packed_children().back()->text() == _T("RC CAR");
    button_choosers_[2]->packed_children().front()->set_text(rc ? _T("GAS") : _T("BOOST 2"));
}

bool OptionsScene::save() {
    S_INFO("Saving options...");

    auto opts = get_options();
    auto new_name = name_chooser_->packed_children().back()->text();
    if(new_name != opts->player_name) opts->name_chosen = true;
    opts->player_name = new_name;

    unicode game_length = game_length_chooser_->packed_children().back()->text();
    auto parts = game_length.split(" ", 1, false);
    if(parts.size() == 2) {
        int value = parts[0].to_int();
        opts->game_length_in_seconds = (value * 60);
    }


    opts->rc = control_chooser_->packed_children().back()->text() == _T("RC CAR");
    std::string buttons;
    for(auto& row: button_choosers_) buttons += row->packed_children().back()->text().encode();
    if(Options::good_buttons(buttons)) {
        opts->buttons = buttons;
        apply_button_map(input.get(), buttons);
    }

    if(mode_aspect_chooser_) {
        opts->widescreen = mode_aspect_chooser_->packed_children().back()->text() == _T("ON");
    } else {
        opts->widescreen = true;
    }

    if(mode_fullscreen_) {
        opts->fullscreen = mode_fullscreen_->packed_children().back()->text() == _T("ON");
    } else {
        opts->fullscreen = false;
    }

    if(hz_chooser_) {
        opts->sixty_hz = hz_chooser_->packed_children().back()->text() == _T("ON");
    } else {
        opts->sixty_hz = true;
    }

    opts->rumble_enabled = rumble_chooser_->packed_children().back()->text() == _T("ON");

    smlt::ui::Widget* w = deadzone_chooser_->packed_children().back();
    smlt::ui::ProgressBar* p = dynamic_cast<smlt::ui::ProgressBar*>(w);
    if(p) {
        opts->dead_zone = p->value();
        update_controller_deadzones(input.get(), opts->dead_zone);
    }

    w = difficulty_chooser_->packed_children().back();
    p = dynamic_cast<smlt::ui::ProgressBar*>(w);
    if(p) {
        opts->difficulty = smlt::clamp((int) p->value(), 0, 2);
    }

    return opts->save();
}

void OptionsScene::push_chooser(smlt::ui::Frame **row, const unicode &lbl, const unicode &def) {
    auto screen_margin = 32 * ui_scale();
    auto label_width = smlt::ui::Px(((window->height() * 1.33333f) - (screen_margin * 2)) / 2);

    *row = overlay_->ui->new_widget_as_frame("");

    auto chooser = *row;
    chooser->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
    chooser->set_border_colour(smlt::Colour::NONE);
    chooser->set_background_colour(smlt::Colour::NONE);

    auto label = overlay_->ui->new_widget_as_label(lbl);
    label->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    label->set_text_alignment(smlt::ui::TEXT_ALIGNMENT_RIGHT);
    label->set_padding(smlt::ui::Px(0), smlt::ui::Px(screen_margin / 2), smlt::ui::Px(0), smlt::ui::Px(0));
    label->resize(label_width, -1);

    auto select = overlay_->ui->new_widget_as_label(def);
    select->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD);
    select->resize(label_width, -1);

    chooser->pack_child(label);
    chooser->pack_child(select);

    if(!main_frame_->packed_children().empty()) {
        chooser->set_focus_previous(main_frame_->packed_children().back());
    }

    for(auto& widget: chooser->packed_children()) {
        widget->set_text(widget->text().upper());
    }

    main_frame_->pack_child(chooser);
}


void OptionsScene::push_slider(smlt::ui::Frame **row, const unicode &lbl, const float &def, const float& min, const float& max, bool show_label) {
    auto screen_margin = 32 * ui_scale();
    auto label_width = smlt::ui::Px(((window->height() * 1.33333f) - (screen_margin * 2)) / 2);

    *row = overlay_->ui->new_widget_as_frame("");

    auto chooser = *row;
    chooser->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
    chooser->set_border_colour(smlt::Colour::NONE);
    chooser->set_background_colour(smlt::Colour::NONE);

    auto label = overlay_->ui->new_widget_as_label(lbl);
    label->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    label->set_text_alignment(smlt::ui::TEXT_ALIGNMENT_RIGHT);
    label->set_padding(smlt::ui::Px(0), smlt::ui::Px(screen_margin / 2), smlt::ui::Px(0), smlt::ui::Px(0));
    label->resize(label_width, -1);

    auto progress = overlay_->ui->new_widget_as_progress_bar(min, max, def);
    progress->resize(label_width - (screen_margin / 2), 15 * ui_scale());
    progress->set_padding(smlt::ui::Px(label_width / 4), smlt::ui::Px(label_width / 4), 0, 0);
    progress->set_border_width(0);
    if(show_label) {
        progress->set_text(_F("{0:.1}").format(def));
    } else {
        progress->set_text("");
    }
    progress->set_font("Kanit", 20 * ui_scale());

    chooser->pack_child(label);
    chooser->pack_child(progress);

    if(!main_frame_->packed_children().empty()) {
        chooser->set_focus_previous(main_frame_->packed_children().back());
    }

    for(auto& widget: chooser->packed_children()) {
        widget->set_text(widget->text().upper());
    }

    main_frame_->pack_child(chooser);
}

