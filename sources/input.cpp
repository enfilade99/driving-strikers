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

#include "input.h"
#include "options.h"


void update_controller_deadzones(smlt::InputManager *input, float deadzone) {
    const char* axis_names[] = {
        "Controller0_Horizontal",
        "Controller1_Horizontal",
        "Controller2_Horizontal",
        "Controller3_Horizontal",
        "Controller0_Vertical",
        "Controller1_Vertical",
        "Controller2_Vertical",
        "Controller3_Vertical",
    };

    for(auto& axis_name: axis_names) {
        auto axies = input->axises(axis_name);
        for(auto& axis: axies) {
            if(axis->type() == smlt::AXIS_TYPE_JOYSTICK_AXIS) {
                axis->set_dead_zone(deadzone);
            }
        }
    }
}

void initialize_controller_axises(smlt::InputManager *input) {
    auto opts = get_options();

    /* We need to unbind mouse buttons from the Fire1 and Fire2 that
     * are default, otherwise it causes havoc when testing touchscreen mode */
    auto axises = input->axises("Fire1");
    for(auto& axis: axises) {
        if(axis->positive_mouse_button() > -1) {
            input->destroy_axis(axis);
        }
    }

    axises = input->axises("Fire2");
    for(auto& axis: axises) {
        if(axis->positive_mouse_button() > -1) {
            input->destroy_axis(axis);
        }
    }


    auto axis = input->new_axis("Y");
    axis->set_positive_joystick_button(smlt::JOYSTICK_BUTTON_Y);
    axis = input->new_axis("Y");
    axis->set_positive_keyboard_key(smlt::KEYBOARD_CODE_Y);

    auto X = input->new_axis("X");
    X->set_positive_joystick_button(smlt::JOYSTICK_BUTTON_X);
    X = input->new_axis("X");
    X->set_positive_keyboard_key(smlt::KEYBOARD_CODE_X);

    auto vglobal = input->new_axis("Vertical");
    vglobal->set_positive_joystick_button(smlt::JOYSTICK_BUTTON_DPAD_UP);
    vglobal->set_negative_joystick_button(smlt::JOYSTICK_BUTTON_DPAD_DOWN);
    vglobal->set_force(1000.0f);

    auto hglobal = input->new_axis("Horizontal");
    hglobal->set_positive_joystick_button(smlt::JOYSTICK_BUTTON_DPAD_RIGHT);
    hglobal->set_negative_joystick_button(smlt::JOYSTICK_BUTTON_DPAD_LEFT);
    hglobal->set_force(1000.0f);

    auto ltrigger = input->new_axis("LTrigger");
    auto lshoulder = input->new_axis("LTrigger");

    auto rtrigger = input->new_axis("RTrigger");
    auto rshoulder = input->new_axis("RTrigger");

    ltrigger->set_joystick_axis(smlt::JOYSTICK_AXIS_LTRIGGER);
    rtrigger->set_joystick_axis(smlt::JOYSTICK_AXIS_RTRIGGER);

    lshoulder->set_positive_joystick_button(smlt::JOYSTICK_BUTTON_LEFT_SHOULDER);
    rshoulder->set_positive_joystick_button(smlt::JOYSTICK_BUTTON_RIGHT_SHOULDER);

    for(uint_fast16_t i = 0; i < 4; ++i) {
        std::string input_prefix = _F("Controller{0}_").format(i);

        /* Build axises */
        auto vertical = input->new_axis(input_prefix + "Vertical");
        auto vhat = input->new_axis(input_prefix + "Vertical");

        auto horizontal = input->new_axis(input_prefix + "Horizontal");
        auto hhat = input->new_axis(input_prefix + "Horizontal");

        for(auto& axis: {vertical, vhat, horizontal, hhat}) {
            axis->set_joystick_source(smlt::GameControllerIndex(i));
        }

        vertical->set_joystick_axis(smlt::JOYSTICK_AXIS_Y);
        vertical->set_dead_zone(opts->dead_zone);
        vhat->set_positive_joystick_button(smlt::JOYSTICK_BUTTON_DPAD_UP);
        vhat->set_negative_joystick_button(smlt::JOYSTICK_BUTTON_DPAD_DOWN);
        vhat->set_force(1000.0f);

        horizontal->set_joystick_axis(smlt::JOYSTICK_AXIS_X);
        horizontal->set_dead_zone(opts->dead_zone);
        hhat->set_positive_joystick_button(smlt::JOYSTICK_BUTTON_DPAD_RIGHT);
        hhat->set_negative_joystick_button(smlt::JOYSTICK_BUTTON_DPAD_LEFT);
        hhat->set_force(1000.0f);

        // Keyboard also activates first controller
        if(i == 0) {
            auto vkey = input->new_axis(input_prefix + "Vertical");
            vkey->set_positive_keyboard_key(smlt::KEYBOARD_CODE_UP);
            vkey->set_negative_keyboard_key(smlt::KEYBOARD_CODE_DOWN);
            vkey->set_force(1000.0f);

            auto hkey = input->new_axis(input_prefix + "Horizontal");
            hkey->set_positive_keyboard_key(smlt::KEYBOARD_CODE_RIGHT);
            hkey->set_negative_keyboard_key(smlt::KEYBOARD_CODE_LEFT);
            hkey->set_force(1000.0f);

            // // These next few are global (non controller prefixed) for menus
            // auto kvertical = input->new_axis(vertical->name());
            // kvertical->set_positive_keyboard_key(smlt::KEYBOARD_CODE_W);
            // kvertical->set_negative_keyboard_key(smlt::KEYBOARD_CODE_S);

            // auto khorizontal = input->new_axis(horizontal->name());
            // khorizontal->set_positive_keyboard_key(smlt::KEYBOARD_CODE_D);
            // khorizontal->set_negative_keyboard_key(smlt::KEYBOARD_CODE_A);

            // auto kaccel = input->new_axis(rtrigger->name());
            // kaccel->set_positive_keyboard_key(smlt::KEYBOARD_CODE_SPACE);
        }
    }

    apply_button_map(input, opts->buttons);
}

/* DC99: which button does what. The letters are for jump, boost, gas and reverse, for every controller */
void apply_button_map(smlt::InputManager* input, const std::string& buttons) {
    static const char* const ACTIONS[] = {"Jump", "Boost", "RTrigger", "LTrigger"};
    for(uint_fast16_t i = 0; i < 4; ++i) {
        for(int a = 0; a < 4; ++a) {
            const std::string name = _F("Controller{0}_").format(i) + ACTIONS[a];
            input->destroy_axises(name);

            auto add = [&]() {
                auto axis = input->new_axis(name);
                axis->set_joystick_source(smlt::GameControllerIndex(i));
                /* On or off. By default a button climbs to full over a third of a second, and fades as slowly */
                axis->set_force(1000.0f);
                axis->set_return_speed(1000.0f);
                return axis;
            };

            switch(buttons[a]) {
                case 'A': add()->set_positive_joystick_button(smlt::JOYSTICK_BUTTON_A); break;
                case 'B': add()->set_positive_joystick_button(smlt::JOYSTICK_BUTTON_B); break;
                case 'X': add()->set_positive_joystick_button(smlt::JOYSTICK_BUTTON_X); break;
                case 'Y': add()->set_positive_joystick_button(smlt::JOYSTICK_BUTTON_Y); break;
                case 'L':
                    add()->set_joystick_axis(smlt::JOYSTICK_AXIS_LTRIGGER);
                    add()->set_positive_joystick_button(smlt::JOYSTICK_BUTTON_LEFT_SHOULDER);
                    break;
                default:
                    add()->set_joystick_axis(smlt::JOYSTICK_AXIS_RTRIGGER);
                    add()->set_positive_joystick_button(smlt::JOYSTICK_BUTTON_RIGHT_SHOULDER);
                    break;
            }
        }
    }

    input->new_axis("Controller0_Jump")->set_positive_keyboard_key(smlt::KEYBOARD_CODE_LCTRL);
    input->new_axis("Controller0_Boost")->set_positive_keyboard_key(smlt::KEYBOARD_CODE_RALT);
}
