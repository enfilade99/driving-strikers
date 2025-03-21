#pragma once

#include <simulant/simulant.h>
#include <string>
#include "../../constants.h"

enum MessageBoxType {
    MESSAGE_BOX_TYPE_OK,
    MESSAGE_BOX_TYPE_OK_CANCEL,
    MESSAGE_BOX_TYPE_YES_NO,
    MESSAGE_BOX_TYPE_MODAL  /* No buttons, can only be closed programmatically */
};

enum MessageBoxResult {
    MESSAGE_BOX_RESULT_INVALID = 0,
    MESSAGE_BOX_RESULT_OK,
    MESSAGE_BOX_RESULT_CANCEL
};

class MessageBoxHolder {
public:
    MessageBoxHolder(smlt::StagePtr* overlay):
        overlay_ptr_(overlay) {}

    virtual ~MessageBoxHolder() {
        cancel_message_box();
    }

    /* Show a modal message box. is_message_box_active will return true while we wait for the promise */
    smlt::Promise<MessageBoxResult> message_box(const unicode& message, const unicode& title="", MessageBoxType type=MESSAGE_BOX_TYPE_OK) {
        if(is_message_box_active()) {
            cancel_message_box();
        }

        if(message_box_) {
            if(message_box_actions_) message_box_actions_->destroy();
            message_box_->destroy();
        }

        if(bg_) {
            bg_->destroy();
        }

        auto overlay_ = *overlay_ptr_;
        auto show_actions = (type == MESSAGE_BOX_TYPE_OK || type == MESSAGE_BOX_TYPE_OK_CANCEL || type == MESSAGE_BOX_TYPE_YES_NO);

        bg_ = overlay_->ui->new_widget_as_label("", smlt::get_app()->window->width(), smlt::get_app()->window->height());
        bg_->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.5f));

        int vp_width = smlt::get_app()->window->height() * (640.0f / 480.0f);
        int width = (vp_width / 2);

        message_box_ = overlay_->ui->new_widget_as_frame("");
        message_box_->set_space_between(8 * ui_scale());
        message_box_->set_padding(0 * ui_scale());
        message_box_->set_border_colour(smlt::Colour::NONE);
        message_box_->set_border_width(0);
        message_box_->set_background_colour(smlt::Colour::from_bytes(0, 0, 57, 252));
        message_box_->set_foreground_colour(smlt::Colour::NONE);

        message_box_text_ = overlay_->ui->new_widget_as_label(message);
        message_box_text_->resize(width, -1);
        message_box_text_->set_padding(4 * ui_scale());
        message_box_text_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD);
        message_box_text_->set_wrap_mode(smlt::ui::WRAP_MODE_WORD);
        message_box_->pack_child(message_box_text_);

        if(show_actions) {
            int button_width = (type == MESSAGE_BOX_TYPE_OK) ? message_box_->width() : message_box_->width() / 2;

            message_box_actions_ = overlay_->ui->new_widget_as_frame("");
            message_box_actions_->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
            message_box_actions_->set_space_between(0 * ui_scale());
            message_box_actions_->set_border_width(0);
            message_box_actions_->set_background_colour(smlt::Colour::NONE);
            message_box_actions_->set_foreground_colour(smlt::Colour::NONE);

            message_box_ok_ = overlay_->ui->new_widget_as_button((type == MESSAGE_BOX_TYPE_YES_NO) ? _T("YES") : _T("OK"));
            message_box_ok_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
            message_box_ok_->resize(button_width, -1);
            message_box_ok_->set_padding(2 * ui_scale());
            message_box_ok_->set_text_alignment(smlt::ui::TEXT_ALIGNMENT_CENTER);
            message_box_ok_->set_background_colour(smlt::Colour::NONE);
            message_box_ok_->set_foreground_colour(smlt::Colour::NONE);
            message_box_ok_->set_border_width(0);
            message_box_ok_->signal_clicked().connect([&]() { message_box_result_ = MESSAGE_BOX_RESULT_OK; });
            message_box_ok_->signal_focused().connect([&]() { message_box_ok_->set_background_colour(smlt::Colour(1.0f, 1.0f, 1.0f, 0.15f)); });
            message_box_ok_->signal_blurred().connect([&]() { message_box_ok_->set_background_colour(smlt::Colour::NONE); });
            message_box_actions_->pack_child(message_box_ok_);

            message_box_focused_ = message_box_ok_;

            if(type == MESSAGE_BOX_TYPE_OK_CANCEL || type == MESSAGE_BOX_TYPE_YES_NO) {
                message_box_cancel_ = overlay_->ui->new_widget_as_button((type == MESSAGE_BOX_TYPE_OK_CANCEL) ? _T("CANCEL") : _T("NO"));
                message_box_cancel_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
                message_box_cancel_->resize(button_width, -1);
                message_box_cancel_->set_padding(2 * ui_scale());
                message_box_cancel_->set_text_alignment(smlt::ui::TEXT_ALIGNMENT_CENTER);
                message_box_cancel_->set_background_colour(smlt::Colour::NONE);
                message_box_cancel_->set_border_width(0);
                message_box_cancel_->signal_clicked().connect([&]() { message_box_result_ = MESSAGE_BOX_RESULT_CANCEL; });
                message_box_cancel_->signal_focused().connect([&]() { message_box_cancel_->set_foreground_colour(smlt::Colour(1.0f, 1.0f, 1.0f, 0.15f)); });
                message_box_cancel_->signal_blurred().connect([&]() { message_box_cancel_->set_foreground_colour(smlt::Colour::NONE); });
                message_box_actions_->pack_child(message_box_cancel_);

                message_box_focused_->set_focus_next(message_box_cancel_);
            }

            message_box_->pack_child(message_box_actions_);
            message_box_ok_->set_visible(type == MESSAGE_BOX_TYPE_OK || type == MESSAGE_BOX_TYPE_OK_CANCEL || type == MESSAGE_BOX_TYPE_YES_NO);
            if(message_box_cancel_)  {
                message_box_cancel_->set_visible(type == MESSAGE_BOX_TYPE_OK_CANCEL || type == MESSAGE_BOX_TYPE_YES_NO);
            }
        } else {
            message_box_focused_ = nullptr;
            message_box_ok_ = nullptr;
            message_box_cancel_ = nullptr;
            message_box_actions_ = nullptr;
        }

        message_box_->set_anchor_point(0.5f, 0.5f);
        message_box_->move_to(smlt::get_app()->window->width() / 2, smlt::get_app()->window->height() / 2);
        message_box_->set_visible(true);
        message_box_result_ = MESSAGE_BOX_RESULT_INVALID;

        if(message_box_focused_) {
            message_box_focused_->focus();
        }

        message_box_promise_ = smlt::cr_async([&]() -> MessageBoxResult {
            while(message_box_result_ == MESSAGE_BOX_RESULT_INVALID) {
                smlt::cr_yield_for(smlt::Seconds(0.1f));
            }

            if(message_box_) {
                message_box_->set_visible(false);
                bg_->set_visible(false);
            }

            return message_box_result_;
        });

        return message_box_promise_;
    }

    bool is_message_box_active() const {
        bool initialized = message_box_promise_.is_initialized();
        return initialized && !message_box_promise_.is_ready();
    }

    void cancel_message_box() {
        if(!is_message_box_active()) {
            return;
        }

        message_box_result_ = MESSAGE_BOX_RESULT_CANCEL;

        smlt::cr_await(message_box_promise_);

        message_box_promise_ = smlt::Promise<MessageBoxResult>();
    }

    bool handle_message_box_input() {
        if(!is_message_box_active()) {
            return false;
        }

        auto input = smlt::get_app()->scenes->active_scene()->input.get();

        if(message_box_focused_ && input->axis_was_pressed("Horizontal")) {
            auto v = input->axis_value_hard("Horizontal");
            if(v < 0) {
                message_box_focused_->focus_previous_in_chain();
            } else {
                message_box_focused_->focus_next_in_chain();
            }

            // Bad cast, naughty!
            message_box_focused_ = (smlt::ui::Button*) ((smlt::ui::Widget*) message_box_focused_->focused_in_chain());
        }

        if(message_box_focused_ && input->axis_was_pressed("Fire1")) {
            message_box_focused_->click();
            return true;
        }

        return false;
    }
private:
    smlt::StagePtr* overlay_ptr_;

    smlt::ui::Label* bg_ = nullptr;

    smlt::ui::Frame* message_box_ = nullptr;
    smlt::ui::Label* message_box_text_ = nullptr;
    smlt::ui::Frame* message_box_actions_ = nullptr;
    smlt::ui::Button* message_box_ok_ = nullptr;
    smlt::ui::Button* message_box_cancel_ = nullptr;
    smlt::ui::Button* message_box_focused_ = nullptr;

    MessageBoxResult message_box_result_ = MESSAGE_BOX_RESULT_INVALID;
    smlt::Promise<MessageBoxResult> message_box_promise_;
};

