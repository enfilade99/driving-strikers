#pragma once

#include <tuple>
#include <functional>
#include <cstddef>
#include <utility>

#include <simulant/simulant.h>
#include <simulant/utils/dreamcast.h>

#include "message_box_holder.h"
#include "../../constants.h"
#include "../cd_tracks.h"
#include "../../options.h"

extern smlt::PlayingSoundPtr MENU_MUSIC;
extern std::string ACTIVE_TRACK;

float menu_aspect();

bool touch_mode_override();

template<typename SceneType>
class ActionScene {
    SceneType* scene_ = nullptr;
    smlt::StagePtr* overlay_ = nullptr;
    smlt::ActorPtr sound_node_;
    smlt::SoundPtr confirmation_sound_;

    bool touch_mode_enabled_ = false;

public:
    ActionScene(SceneType* scene, smlt::StagePtr* overlay):
        scene_(scene),
        overlay_(overlay) {

        /* Create an escape axis if we don't have one */
        if(!scene_->input->axis_count("Escape")) {
            auto esc = scene_->input->new_axis("Escape");
            esc->set_positive_keyboard_key(smlt::KEYBOARD_CODE_ESCAPE);
        }

        auto& istate = smlt::get_app()->window->input_state;
        bool has_controller = istate->game_controller_count();
        bool has_keyboard = false;

        for(std::size_t i = 0; i < istate->keyboard_count(); ++i) {
            if(istate->keyboard_by_id((smlt::KeyboardID) i)->type == smlt::KEYBOARD_TYPE_PHYSICAL) {
                has_keyboard = true;
                break;
            }
        }

        touch_mode_enabled_ = touch_mode_override() || (!has_controller && !has_keyboard);
    }

    struct MenuAction {
        char button;
        unicode label;
        std::string axis;
        std::function<void ()> callback;
    };

    void set_menu_actions(const std::vector<MenuAction>& actions, const smlt::Colour* font_colour=nullptr) {
        const auto RED = smlt::Colour::from_bytes(143, 18, 0, 255);
        const auto GREEN = smlt::Colour::from_bytes(0, 143, 18, 255);
        const auto BLUE = smlt::Colour::from_bytes(0, 111, 196, 255);
        const auto YELLOW = smlt::Colour::from_bytes(216, 216, 18, 255);

#ifdef __DREAMCAST__
        const std::map<char, smlt::Colour> COLOURS = {
            {'Y', GREEN},
            {'A', RED},
            {'B', BLUE},
            {'X', YELLOW},
        };
#else
        const std::map<char, smlt::Colour> COLOURS = {
            {'A', GREEN},
            {'B', RED},
            {'X', BLUE},
            {'Y', YELLOW},
        };
#endif

        if(!(*overlay_)) {
            S_ERROR("No overlay!");
            return;
        }

        auto overlay = *overlay_;

        if(!sound_node_) {
            sound_node_ = overlay->new_actor();
            confirmation_sound_ = smlt::get_app()->shared_assets->find_sound("SFXConfirm");
        }

        if(action_buttons_) {
            action_buttons_->destroy();
            action_buttons_ = nullptr;
        }

        actions_ = actions;

        action_buttons_ = overlay->ui->new_widget_as_frame("");
        action_buttons_->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
        action_buttons_->set_background_colour(smlt::Colour::NONE);
        action_buttons_->set_foreground_colour(smlt::Colour::NONE);
        action_buttons_->set_border_colour(smlt::Colour::NONE);
        action_buttons_->set_space_between(12 * ui_scale());

        auto& istate = smlt::get_app()->window->input_state;
        bool has_controller = istate->game_controller_count();
        bool has_keyboard = false;

        for(std::size_t i = 0; i < istate->keyboard_count(); ++i) {
            if(istate->keyboard_by_id((smlt::KeyboardID) i)->type == smlt::KEYBOARD_TYPE_PHYSICAL) {
                has_keyboard = true;
                break;
            }
        }

        bool touch_screen = touch_mode_enabled_;

        for(auto& action: actions_) {
            smlt::ui::Frame* container = overlay->ui->new_widget_as_frame("");
            container->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
            container->set_background_colour(smlt::Colour::NONE);
            container->set_foreground_colour(smlt::Colour::NONE);
            container->set_border_colour(smlt::Colour::NONE);
            container->set_padding(0);
            container->set_space_between(4 * ui_scale());

            if(!touch_screen) {
                auto button_text = std::string(&action.button, 1);
                if(!has_controller) {
                    if(button_text == "A") {
                        button_text = "L/CTRL";
                    } else if(button_text == "B") {
                        button_text = "R/ALT";
                    }
                }

                smlt::ui::Label* button = overlay->ui->new_widget_as_label(button_text);
                button->resize((has_controller) ? 32 * ui_scale() : -1, 32 * ui_scale());
                button->set_border_width(0);
                button->set_border_colour(smlt::Colour::BLACK);
                button->set_text_alignment(smlt::ui::TEXT_ALIGNMENT_CENTER);

                button->set_border_radius(button->requested_width() / 2);
                if(has_controller && COLOURS.count(action.button)) {
                    button->set_background_colour(COLOURS.at(action.button));
                } else {
                    button->set_background_colour(smlt::Colour::GREY);
                    button->set_border_radius(8 * ui_scale());
                }

                button->set_text_colour(smlt::Colour::WHITE);

                button->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD);
                button->set_foreground_colour(smlt::Colour::NONE);
                button->set_anchor_point(0.5f, 0.5f);
                button->set_padding(0, 1, 0, 0);
                if(!has_controller && has_keyboard) {
                    button->set_padding(8, 8, 0, 0);
                }
                button->signal_clicked().connect(action.callback);
                container->pack_child(button);
            }

            smlt::ui::Label* label = overlay->ui->new_widget_as_label(action.label);
            label->set_anchor_point(0.5f, 0.5f);
            label->set_padding(6 * ui_scale());
            label->set_border_width(0);
            label->resize(-1, -1);
            label->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);

            if(touch_screen) {
                label->signal_clicked().connect(action.callback);
            }

            if(font_colour) {
                label->set_text_colour(*font_colour);
            }

            container->pack_child(label);

            buttons_[action.button] = container;
            action_buttons_->pack_child(container);
        }

        action_buttons_->set_anchor_point(1.0f, 0.0f);

        auto vp_width = smlt::get_app()->window->height() * menu_aspect();
        auto rightx = (smlt::get_app()->window->width() / 2) + (vp_width / 2);
        action_buttons_->move_to(rightx - (32 * ui_scale()), 16 * ui_scale());
    }

    bool touch_mode_enabled() const {
        return touch_mode_enabled_;
    }

    bool button_is_visible(char btn) const {
        auto it = buttons_.find(btn);
        if(it->second->is_visible()) {
            return true;
        }

        return false;
    }

    void hide_buttons() {
        for(auto& btn: buttons_) {
            show_button(btn.first, false);
        }
    }

    void show_buttons() {
        for(auto& btn: buttons_) {
            show_button(btn.first, true);
        }
    }

    bool show_button(char btn, bool value=true) {
        auto it = buttons_.find(btn);
        if(it != buttons_.end()) {
            it->second->set_visible(value);
            return true;
        }

        return false;
    }

    bool check_actions() {
        if(!scene_->is_active() || !scene_->is_loaded()) {
            return false;
        }

        for(auto& action: actions_) {
            bool pressed = scene_->input->axis_was_pressed(action.axis);
            /* We treat B to always mean the same as escape */
            if(action.axis == "Fire2" && scene_->input->axis_was_pressed("Escape")) {
                pressed = true;
            }

            if(pressed && buttons_[action.button]->is_visible()) {
                sound_node_->play_sound(
                    confirmation_sound_,
                    smlt::AUDIO_REPEAT_NONE,
                    smlt::DISTANCE_MODEL_AMBIENT
                );
                action.callback();
                return true;
            }
        }

        return false;
    }

protected:
    std::vector<MenuAction> actions_;
    std::map<char, smlt::ui::Frame*> buttons_;
    smlt::ui::Frame* action_buttons_  = nullptr;
};


void load_menu_assets_1();
void load_menu_assets_2();
void load_menu_assets_3();
void load_menu_assets(bool read_block_finalize=true);
void unload_menu_assets();

/* DC99: find it, or load it now if it isn't there */
smlt::TexturePtr menu_texture(const std::string& name);
smlt::SoundPtr menu_sound(const std::string& name);
smlt::MeshPtr menu_mesh(const std::string& name);

template<typename SceneType>
class Menu :
    public MessageBoxHolder,
    public ActionScene<SceneType>,
    public smlt::EventListener {

public:
    Menu(SceneType* scene):
        MessageBoxHolder(&scene->overlay_),
        ActionScene<SceneType>(scene, &scene->overlay_),
        scene_(scene) {

        scene_->window->register_event_listener(this);

        scene_->signal_deactivated().connect([&]() {
            cancel_message_box();
            scene_->window->unregister_event_listener(this);
        });

        focus_gain_conn_ = scene_->window->signal_focus_gained().connect([=]() {
            initialize_music(ACTIVE_TRACK);
        });

        focus_lost_conn_ = scene_->window->signal_focus_lost().connect([=]() {
            stop_music();
        });
    }

    virtual ~Menu() {
        focus_gain_conn_.disconnect();
        focus_lost_conn_.disconnect();
    }

protected:
    smlt::SceneBase* scene_ = nullptr;
    smlt::StagePtr overlay_;
    smlt::CameraPtr camera_;
    smlt::PipelinePtr pipeline_;

    smlt::StagePtr background_;
    smlt::CameraPtr background_camera_;
    smlt::PipelinePtr background_pipeline_;

    smlt::sig::Connection focus_gain_conn_;
    smlt::sig::Connection focus_lost_conn_;

    void update_cameras() {
    #ifdef __DREAMCAST__
        auto opts = get_options();
        int cam_width = (opts->widescreen) ? 854 : 640;
        int cam_height = 480;
        int cam_left = -(cam_width - smlt::get_app()->window->width()) / 2;
    #else
        int cam_width = smlt::get_app()->window->width();
        int cam_height = smlt::get_app()->window->height();
        int cam_left = 0;
    #endif

        background_camera_->set_orthographic_projection(cam_left, cam_left + cam_width, 0, cam_height);
        camera_->set_orthographic_projection(cam_left, cam_left + cam_width, 0, cam_height);
    }

    void create_cameras() {
    #ifdef __DREAMCAST__
        auto opts = get_options();
        int cam_width = (opts->widescreen) ? 854 : 640;
        int cam_height = 480;
        int cam_left = -(cam_width - smlt::get_app()->window->width()) / 2;
    #else
        int cam_width = smlt::get_app()->window->width();
        int cam_height = smlt::get_app()->window->height();
        int cam_left = 0;
    #endif

        background_camera_ = background_->new_camera_with_orthographic_projection(cam_left, cam_left + cam_width, 0, cam_height);
        camera_ = overlay_->new_camera_with_orthographic_projection(cam_left, cam_left + cam_width, 0, cam_height);
    }

    void initialize_menu(const std::string& background_name="Background[Menu]", bool load_all_assets=true) {
        // Backgrounds go full width, but are limited to 16:9 otherwise we start
        // losing detail top and bottom
        float aspect = scene_->window->aspect_ratio();
        aspect = std::min(aspect, 16.0f / 9.0f);

        auto bg_width = scene_->window->height() * aspect;
        auto bg_height = bg_width;

        if(load_all_assets) {
            load_menu_assets();
        }

        background_ = scene_->new_stage();
        overlay_ = scene_->new_stage();

        create_cameras();

        background_pipeline_ = scene_->compositor->render(background_, background_camera_);
        background_pipeline_->set_priority(-1);

        pipeline_ = scene_->compositor->render(overlay_, camera_);

        smlt::TextureFlags flags;
        flags.filter = smlt::TEXTURE_FILTER_BILINEAR;
        flags.mipmap = smlt::MIPMAP_GENERATE_NONE;

        if(!background_name.empty()) {
            auto background_tex = load_all_assets ? menu_texture(background_name) : smlt::get_app()->shared_assets->find_texture(background_name);
            if(!background_tex) {
                /* We have to load it anyway, this is probably the loading screen. We GC this one though. */
                background_tex =
                    smlt::get_app()->shared_assets->new_texture_from_file(
                        "assets/${RENDERER}/ui/menu_512.dtex", flags);
            }

            auto box_mesh = background_->assets->new_mesh(smlt::VertexSpecification::DEFAULT);
            auto mat = background_->assets->new_material_from_texture(background_tex);
            mat->set_depth_write_enabled(false);
            box_mesh->new_submesh_as_rectangle("mesh", mat, bg_width, bg_height);

            auto box = background_->new_actor_with_mesh(box_mesh);
            box->move_to(scene_->window->width() / 2, scene_->window->height() / 2);
        }

#ifdef __DREAMCAST__
        auto tex = smlt::get_app()->shared_assets->find_texture("vmu-lcd");
        if(!tex) {
            S_ERROR("Unable to locate the vmu-lcd texture");
        } else {
            auto data_maybe = smlt::utils::vmu_lcd_image_from_texture(tex, smlt::utils::VMU_IMAGE_GENERATION_MODE_ALPHA);
            if(data_maybe) {
                auto data = data_maybe.value();
                smlt::get_app()->window->each_screen([=](std::string, smlt::Screen* screen) {
                    screen->render(&data[0]);
                });
            }
        }
#endif

    }

    void stop_music() {
        if(MENU_MUSIC) {
            S_INFO("Stopping track: {0}", ACTIVE_TRACK);
            MENU_MUSIC->stop();            
        }

        ACTIVE_TRACK = "";
    }

    void initialize_music(const std::string& override="", bool repeat=true, bool stream=false, bool force=false) {
        if(smlt::get_app()->config->development.force_sound_driver == "null") {
            /* Do not play music if sound is force disabled */
            return;
        }

        std::string music_track = (override.empty()) ? "Music[Menu]" : override;

#ifdef __DREAMCAST__
        /* If nothing is playing, we force restart the CD */
        int status = 0;
        int type = 0;
        cdrom_get_status(&status, &type);
        if(status != CD_STATUS_PLAYING) {
            force = true;
        }
#endif

        if(!force && (ACTIVE_TRACK == music_track)) {
            S_INFO("Not restarting track: {0}", music_track);
            return;
        }

        if(MENU_MUSIC) {
            MENU_MUSIC->stop();
            ACTIVE_TRACK = "";
        }

        /* On Dreamcast we play CD audio tracks to save on memory */
#ifdef __DREAMCAST__
        int track = 0;
        if(music_track == "Music[Theme]") {
            track = CD_THEME;
        } else if(music_track == "Music[Menu]") {
            track = CD_TITLE;
        } else if(music_track == "Music[Lobby]") {
            track = CD_CONNECT;
        } else {
            S_ERROR("Unknown music track: {0}", music_track);
            return;
        }

        S_INFO("Playing track: {0}", track);
        cdrom_cdda_play(track, track, 13, CDDA_TRACKS);
#else
        smlt::SoundFlags flags;
        flags.stream_audio = stream;

        smlt::SoundPtr audio = smlt::get_app()->shared_assets->find_sound(music_track);
        assert(audio);

        MENU_MUSIC = smlt::get_app()->sound_driver->play_sound(
            audio, (repeat) ? smlt::AUDIO_REPEAT_FOREVER : smlt::AUDIO_REPEAT_NONE
        );
        MENU_MUSIC->set_gain(1.0f);
        assert(MENU_MUSIC->is_playing());
#endif

        S_INFO("Started new music track: {0}", music_track);
        ACTIVE_TRACK = music_track;
    }

    std::function<void ()> transition_callback_;
    float transition_opacity_ = 1.0f;

    /* Returns true if we are transitioning, false otherwise */
    bool update_transition(float dt) {
        if(!transition_callback_) {
            return false;
        }

        transition_opacity_ -= (dt * 8.0f);   /* DC99: was half a second */
        if(transition_opacity_ <= 0.0f) {
            transition_callback_();
            return true;
        }

        std::vector<smlt::ui::Widget*> widgets;

        for(auto& stage: scene_->each_stage()) {
            for(auto& node: stage->each_descendent()) {
                auto widget = dynamic_cast<smlt::ui::Widget*>(&node);
                if(widget) {
                    widgets.push_back(widget);
                }
            }
        }

        for(auto widget: widgets) {
            widget->set_opacity(transition_opacity_);
        }

        return true;
    }

    /* Fades out all the widgets, and then activates the specified scene */
    void transition_activate(const std::string& next) {
        if(transition_callback_) {
            return;  /* Already transitioning */
        }

        transition_callback_ = [=]() {
            smlt::SceneManager* mgr = smlt::get_app()->scenes.get();
            mgr->activate(next);
        };
        transition_opacity_ = 1.0f;
    }

    /* Fades out all the widgets, and then activates the specified scene */
    template<typename... Args>
    void transition_activate(const std::string& next, Args&& ...args) {
        if(transition_callback_) {
            return;  /* Already transitioning */
        }

        transition_callback_ = [=]() mutable {
            smlt::SceneManager* mgr = smlt::get_app()->scenes.get();
            mgr->activate(next, std::move(args)...);
        };

        transition_opacity_ = 1.0f;
    }    
};
