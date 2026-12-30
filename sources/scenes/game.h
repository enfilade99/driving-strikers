/*
 * Copyright (C) 2025 Reality Jump and LD2K
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#ifdef STEAM
#include "steam_api.h"
#endif

#include <simulant/simulant.h>

#include "base/game_config_holder.h"
#include "../behaviours/car.h"
#include "game_lobby.h"
#include "base/message_box_holder.h"
#include "base/menu.h"

class CarController;

struct LevelState;

enum GameStatus {
    GAME_STATUS_KICKOFF,
    GAME_STATUS_RESTART,
    GAME_STATUS_PLAYING,
    GAME_STATUS_CELEBRATION,
    GAME_STATUS_FINISHED
};

struct MatchStats {
    uint16_t goals = 0;
    uint16_t shots = 0;  // Hits facing towards the opposing goal, in the opposing half
    uint16_t shots_on_target = 0; // Shots that were actually aiming to the goal
    float posession_time = 0.0f;  // Incremental timer starts when hitting the ball, stops when opposition get it
};

struct TeamInfo {
    smlt::LimitedString<32> name;
    MatchStats stats;

    smlt::AABB goal_bounds;
    smlt::AABB target_goal_bounds;
    smlt::Vec3 direction;  // Direction they are shooting (left or right)
};


enum TeleportMode {
    TELEPORT_MODE_OVERRIDE,
    TELEPORT_MODE_IF_NOT_TELEPORTING
};

class GameScene;

struct SnapshotBuffer {
    static constexpr std::size_t BUFFER_SIZE = 32;

    struct Entry {
        Entry() = default;
        Entry(float t, const netmsg::SnapshotMessage& msg):
            snapshot_time(t),
            msg(msg) {}

        float snapshot_time = 0;
        netmsg::SnapshotMessage msg;
    };

    bool empty() const { return count_ == 0; }

    GameScene* owner_ = nullptr;
    float packet_send_rate_ = 0.0f;

    SnapshotBuffer(GameScene* owner, float packet_send_rate):
        owner_(owner),
        packet_send_rate_(packet_send_rate) {}

    bool push(const netmsg::SnapshotMessage& msg);

    /* Given a game time, find the snapshot that we should be interpolating towards.
     * This snapshot will be 3x the packet send rate behind the specified game time
     * which is a buffer so we always have something to interpolate towards. If
     * there are no snapshots, this returns nullptr. If we hit the end of the buffer
     * this will return the most current snapshot */
    std::pair<const netmsg::SnapshotMessage*, const netmsg::SnapshotMessage*>
        target_snapshots(float game_time_in_seconds);

    smlt::optional<netmsg::SnapshotMessage> latest() const {
        if(!count_) {
            return smlt::optional<netmsg::SnapshotMessage>();
        }

        return entries_[current_].msg;
    }

    std::size_t count() const { return count_; }
    uint32_t dry = 0;   /* DC99: frames with no newer snapshot to move towards */

private:
    Entry entries_[BUFFER_SIZE];
    int current_ = -1;
    int count_ = 0;
};

class GameScene:
    public smlt::PhysicsScene<GameScene>,
    public GameConfigHolder,
    public MessageBoxHolder,
    public ActionScene<GameScene>,
    public smlt::EventListener {

    friend struct SnapshotBuffer;

#ifdef STEAM
    STEAM_CALLBACK(GameScene, on_steam_game_overlay_activated, GameOverlayActivated_t);
#endif

public:
    friend void post_load_holiday(LevelState*, GameScene* scene, smlt::StagePtr stage);
    friend void post_load_beach(LevelState*, GameScene* scene, smlt::StagePtr stage);
    friend void post_load_castle(LevelState* state, GameScene* scene, smlt::StagePtr stage);
    friend void update_city(LevelState* state, GameScene* scene, smlt::StagePtr stage, float dt);

    // Boilerplate
    GameScene(smlt::Window* window);

    ~GameScene() {
        map_update_connection_.disconnect();        
    }

    void on_mouse_down(const smlt::MouseEvent&) override;

    void load();
    void update(float dt);
    void activate();
    void deactivate();
    void unload();
    void setup_mesh(smlt::MeshPtr mesh,
        smlt::TextureFilter textureFilter = smlt::TextureFilter::TEXTURE_FILTER_BILINEAR,
        bool mipmap = true
    , bool light = false);
    void setup_mesh_alpha(smlt::MeshPtr mesh, smlt::BlendType blendType = smlt::BlendType::BLEND_ALPHA,
                          smlt::TextureFilter textureFilter = smlt::TextureFilter::TEXTURE_FILTER_BILINEAR,
                          bool mipmap = true);

    void setup_mesh_uv(smlt::MeshPtr mesh, const float u, const float v, const smlt::Vec2& offset = smlt::Vec2());

    void score_team_a();
    void score_team_b();

    TeamInfo* team(Team t) {
        return &teams_[t];
    }

    void show_pause_menu();
    void hide_pause_menu();

    struct Hit {
        smlt::Vec3 normal;
        smlt::Vec3 impact_point;
        float distance = std::numeric_limits<float>::max();
    };

    bool ray_cast(const smlt::Ray& ray, Hit* result, float max_length=std::numeric_limits<float>::max(), const smlt::Actor* ignore_car=nullptr);

    const smlt::ActorPtr car(uint8_t i) const {
        return cars_[i];
    }

private:
    struct MatchSummary {
        smlt::ui::Label* team_a_goals_ = nullptr;
        smlt::ui::Label* team_b_goals_ = nullptr;
        smlt::ui::Label* team_a_shots_ = nullptr;
        smlt::ui::Label* team_b_shots_ = nullptr;
        smlt::ui::Label* team_a_shots_on_target_ = nullptr;
        smlt::ui::Label* team_b_shots_on_target_ = nullptr;
        smlt::ui::Label* team_a_possession_ = nullptr;
        smlt::ui::Label* team_b_possession_ = nullptr;
    } match_summary_widgets_;

    CarConfig* find_my_car_config();

    void create_match_summary();
    void send_leaderboard_request();
    void await_leaderboard_request();

    void pause_all_behaviours();
    void resume_all_behaviours();

    Stadium stadium_info_;

    smlt::CameraPtr stage_camera_;
    smlt::PipelinePtr pipeline_;
    smlt::StagePtr stage_, overlay_;
    smlt::ActorPtr ball_;
    smlt::ActorPtr cars_[4];
    std::shared_ptr<CarController> controllers_[4];
    smlt::SoundPtr countdown_;
    smlt::SoundPtr music_;
    smlt::PlayingSoundPtr countdown_playing_;

    smlt::Promise<void> leaderboard_submission_;

    smlt::CameraPtr fly_cams_[3] = {nullptr};
    bool fly_cam_increasing_ = false;
    float time_since_flycam_change_ = 0.0f;
    float fly_cam_rotation_ = 1.0f;
    float fly_cam_rotation_offset_ = 0.0f;


    void create_fly_cams() {
        fly_cams_[0] = stage_->new_camera();
        fly_cams_[0]->set_perspective_projection(smlt::Degrees(60.0f), window->aspect_ratio(), 1.0f, 2000.0f);
        fly_cams_[0]->move_to(teams_[TEAM_B].goal_bounds.centre());
        fly_cams_[0]->look_at(teams_[TEAM_A].goal_bounds.centre());

        fly_cams_[1] = stage_->new_camera();
        fly_cams_[1]->set_perspective_projection(smlt::Degrees(60.0f), window->aspect_ratio(), 1.0f, 2000.0f);
        fly_cams_[1]->move_to(smlt::Vec3(0, 30, 100));
        fly_cams_[1]->look_at(smlt::Vec3());

        fly_cams_[2] = stage_->new_camera();
        fly_cams_[2]->set_perspective_projection(smlt::Degrees(60.0f), window->aspect_ratio(), 1.0f, 2000.0f);
        fly_cams_[2]->move_to(smlt::Vec3(-20, 20, 0));
        fly_cams_[2]->look_at(teams_[TEAM_B].goal_bounds.centre());
        update_fly_cams(3.0f);
    }

    void update_fly_cams(float dt);

    void end_fly_cams();


    smlt::ActorPtr propsPoster_;

    void setup_controllers();

    smlt::MeshPtr car_body_;
    smlt::MeshPtr car_wheel_;

    CarProfile profile_;
    void spawn_car(const CarConfig& config, Strategy strategy);
    int car_count_ = 0;

    smlt::MeshPtr goal_mesh_;
    TeamInfo teams_[TEAM_MAX];

    void update_score_label();
    smlt::ui::Label* score_label_;
    smlt::ui::Label* team_a_label_;
    smlt::ui::Label* team_b_label_;
    smlt::ui::Label* time_label_ = nullptr;
    smlt::ui::Label* title_ = nullptr;
    smlt::ui::Label* waiting_ = nullptr;

    void update_waiting_count();

    float time_remaining_in_seconds_ = 60 * 3;

    GameStatus status_ = GAME_STATUS_KICKOFF;

    void change_status(GameStatus new_status);

    bool game_halted_ = false;

    void on_goal_scored();
    bool on_game_finish();

    void explode_ball();
    void fling_cars();
    void reset_pitch(float teleport_delay=1.0f);

    bool teleport(smlt::ActorPtr actor,
        const smlt::Vec3& position,
        const smlt::Seconds& duration,
        TeleportMode mode=TELEPORT_MODE_OVERRIDE,
        const smlt::Quaternion *dir=nullptr,
        std::function<void ()> done_cb=std::function<void()>()
    );

    void update_teleports(float dt);

    void display_match_summary();
    void halt_game(bool value=true);

    void quit_match();

    smlt::Vec3 calc_starting_position(int car_index);
    smlt::ui::Frame* match_summary_ = nullptr;

    smlt::ui::Label* goal_scored_text_ = nullptr;

    smlt::ui::Image* countdown_image_ = nullptr;

    smlt::ui::ProgressBar* fps_monitor_ = nullptr;
    smlt::ui::Label* fps_label_ = nullptr;
    smlt::ui::Label* fps_label2_ = nullptr;
    enum { DC99_PROF_LINES = 11 };
    smlt::ui::Label* prof_label_[DC99_PROF_LINES] = {};
    int prof_ticks_ = 0;   /* DC99: numeric fps + worst frame */
    float fps_window_ = 0.0f, fps_worst_ = 0.0f; int fps_frames_ = 0;

    std::shared_ptr<int> scene_alive_check_ = std::make_shared<int>(1);

    uint16_t snapshot_counter_ = 0;
    uint16_t client_input_counter_ = 0;
    uint16_t last_received_client_inputs_[4] = {
        0, 0, 0, 0
    };

    float time_since_last_snapshot_broadcast_ = 0.0f;
    float time_since_last_input_broadcast_ = 0.0f;

    /* This is a timer updated only by the host which records the
     * the time of the snapshot in seconds relative to the game
     * activation */
    float snapshot_time_ = 0.0f;
    float playback_delay_ = 3.0f / 22.0f;   /* DC99 */
    static const int ARRIVALS = 66;            /* 3 seconds' worth */
    float arrival_offset_[ARRIVALS];
    int arrivals_ = 0;
    float play_clock_ = 0.0f, play_offset_ = -100.0f;
    void update_playback(float dt);

    /* DC99: prediction. See game_prediction.cpp */
    struct Predicted {
        struct Past { smlt::Vec3 raw, fix_v, fix_s; float yaw = 0, fix_yaw = 0; };
        static const int PAST = 64;
        Past past[PAST];                   /* by tick */
        smlt::Vec3 fix_p, fix_v, fix_s;    /* corrections so far: position, speed, and speed over time */
        smlt::Vec3 todo_p, todo_v;         /* corrections still to be made */
        float fix_yaw = 0, todo_yaw = 0, yaw_rate = 0, yaw_fade = 0;
        float worst_error = 0, last_up = 0; /* last_up: rising or falling speed in the snapshot before */
    };
    Predicted predicted_[5];               /* the ball, then the cars */
    netmsg::SnapshotMessage last_seen_;
    bool have_last_seen_ = false;
    bool predicting_ = false;

    /* DC99: what do we work out ourselves instead of waiting for the server? (options->online_guess) */
    bool guessed(int i) const;
    void choose_ball_time(float dt);
    bool ball_now_ = false;         /* only our own car guessed: the ball joins it when we're about to touch it */
    float ball_touch_ = 0.0f;
    smlt::Vec3 ball_carry_;         /* easing back to where the server showed it */
    bool synced_ = false;
    float tick_offset_ = 0.0f;             /* our tick minus the server's for the same moment of our input */
    float lead_ms_ = 0.0f;
    int server_down_[5] = {0, 0, 0, 0, 0};   /* snapshots in a row this car was on the ground */
    float other_err_[2] = {0, 0}; int other_errs_ = 0;   /* stress tests only */
    float pushed_ = 0.0f;       /* how much the server changed our car's speed, this second */
    uint16_t tick_ = 0;
    uint16_t input_sent_tick_[128] = {0};
    uint16_t input_received_tick_[4] = {0};
    int my_car_ = 0;
    void update_own_input(float dt);
    smlt::ui::ProgressBar* boost_bar_ = nullptr;
    int boost_shown_ = -1;
    void update_boost_bar();
    void reconcile(const netmsg::SnapshotMessage& msg);
    void predict_step(float dt);
    void fixed_update(float dt) override;
    smlt::behaviours::impl::DynamicBody* predicted_body(int i) const;
    void snap_to(int i, const smlt::Vec3& pos, const smlt::Vec3& vel, float yaw);
    SnapshotBuffer snapshot_buffer_;

    /** Returns the time in seconds that this snapshot is from the start
     *  of the game. */
    float snapshot_time(const netmsg::SnapshotMessage &msg) const;

    void broadcast_snapshot_if_necessary(float dt);
    void broadcast_game_ready_if_necessary();
    void send_client_ready_if_necessary(float dt);
    void send_client_input_if_necessary(float dt);

    netmsg::SnapshotMessage generate_snapshot();

    void apply_snapshot(const netmsg::SnapshotMessage &prev,
                        const netmsg::SnapshotMessage &next,
                        const float snapshot_time);

    void handle_server_messages();
    void handle_client_messages();

    bool pause_menu_visible_ = false;
    bool game_paused_ = false;

    smlt::ui::Image* pause_button_ = nullptr;
    smlt::ui::Frame* pause_menu_ = nullptr;
    smlt::ui::Button* resume_item_ = nullptr;
    smlt::ui::Button* quit_item_ = nullptr;

    struct {
        bool active = false;
        float time_active = 0.0f;
    } countdown;

    void start_countdown();
    void update_countdown(float dt);

    struct {
        float time_active = 0.0f;
        std::queue<unicode> queue;
        smlt::optional<unicode> current;
    } notifications;

    void update_notifications(float dt);
    void display_notification(const unicode& msg);

    struct {
        bool active = false;
        float scale = 0.25f;
        float time_active = 0.0f;
    } goal_message;

    void start_goal_message();
    void update_goal_message(float dt);

    smlt::ui::Label* notification_item_ = nullptr;

    /* When this reaches the connected client count, then we know the game is
     * ready to play, and we can send the GameReadyMessage */
    std::set<uint16_t> ready_clients_;

    bool is_server() const {
        return config->type == GAME_TYPE_ONLINE_SERVER || config->type == GAME_TYPE_NETWORK_SERVER;
    }

    bool is_client() const {
        return config->type == GAME_TYPE_ONLINE_CLIENT || config->type == GAME_TYPE_NETWORK_CLIENT;
    }

    void prepare_server();
    void prepare_client();

    void on_client_disconnected(smlt::network::ClientID client_id, int16_t idx, const uint8_t* user_data, uint32_t len);
    void on_disconnected();

    uint16_t waiting_count() const;

    /* DC99: match server */
    bool update_dedicated(float dt);
    void send_match_finished(int copies);
    float dedicated_time_ = 0.0f;
    float dedicated_resend_ = 0.0f;
    bool dedicated_finished_ = false;

    /* DC99: connection readout */
    static const int INPUT_HISTORY = 128;
    uint64_t input_sent_us_[INPUT_HISTORY] = {0};
    uint8_t jumps_pressed_ = 0;
    struct {
        uint64_t last_arrival_us = 0;
        uint32_t last_packet = 0;
        uint32_t expected = 0, got = 0;
        uint16_t last_ack = 0;
        float window = 0, ping_ms = 0, worst_ping_ms = 0, worst_gap_ms = 0;
    } net_;
    void update_net_readout(float dt);

    /* DC99: a line that's too slow for everything we send builds up a queue, which shows as ping that
     * climbs and stays high. Then send half as much, both ways, until the queue is gone */
    struct {
        bool slow = false;
        float best_ms = 0.0f, since = 0.0f, hold = 3.0f;
    } line_;
    void watch_line(float dt);
    uint32_t snapshots_sent_ = 0;
    smlt::ui::Label* net_label_ = nullptr;
    void note_snapshot_arrival(const netmsg::SnapshotMessage& msg);

    smlt::sig::connection client_disconnected_conn_;
    smlt::sig::connection disconnected_conn_;

    /* Only used if we're a client in a network game */
    std::shared_ptr<PlayerControllerGlobal> client_controller_;

    struct ClientInput {
        float ltrigger = 0.0f;
        float rtrigger = 0.0f;
        float x = 0.0f;
        float y = 0.0f;
        float jump = 0.0f;
        float boost = 0.0f;
        bool slow_line = false;
        bool rc = false;          /* DC99: steers like an RC car */
        uint8_t jump_count = 0;   /* DC99 */
        float jump_time = 0.0f;
    };

public:
    class NetworkCarController : public PlayerControllerGlobal {
    public:
        NetworkCarController(smlt::GameControllerIndex controller_index, smlt::InputManager* input, const std::string& input_prefix, ClientInput* cinput):
            PlayerControllerGlobal(controller_index, input, input_prefix),
            client_input_(cinput) {}

        virtual float axis_value(const std::string& axis) const {
            if(smlt::ends_with(axis, "_Vertical")) {
                return client_input_->y;
            } else if(smlt::ends_with(axis, "_Horizontal")) {
                return client_input_->x;
            } else if(smlt::ends_with(axis, "_LTrigger")) {
                return client_input_->ltrigger;
            } else if(smlt::ends_with(axis, "_RTrigger")) {
                return client_input_->rtrigger;
            } else if(smlt::ends_with(axis, "_Jump")) {
                return client_input_->jump;
            } else {
                assert(smlt::ends_with(axis, "_Boost"));
                return client_input_->boost;
            }
        }

        bool rc() const override { return client_input_->rc; }

        virtual bool axis_was_pressed(const std::string& axis) const {
            if(smlt::ends_with(axis, "_Jump")) {
                return client_input_->jump > 0.0f;
            }

            return false;
        }

    private:
        ClientInput* client_input_ = nullptr;
    };

private:
    std::map<smlt::network::ClientID, ClientInput> client_inputs_;
    ClientInput sent_input_;                               /* DC99: what the server heard last */
    ClientInput my_input_;                                 /* DC99 */
    std::shared_ptr<NetworkCarController> my_controller_;
    smlt::sig::connection map_update_connection_;

    enum TeleportState {
        TELEPORT_STATE_READY,
        TELEPORT_STATE_TELEPORTING,
        TELEPORT_STATE_DONE,
        TELEPORT_STATE_CANCELLED
    };

    struct TeleportInfo {
        smlt::ActorPtr actor;
        smlt::Vec3 destination;
        TeleportState state = TELEPORT_STATE_READY;
        float time_left = 0.0f;
        bool has_direction = false;
        smlt::Quaternion direction;
        std::function<void ()> done_cb;
    };

    std::list<TeleportInfo> teleport_states_;

    void pause_camera_follow();
    void pause_camera_movement();
    void resume_camera_follow();

    void relay_sound_effect(netmsg::SoundEffectSource source, smlt::SoundPtr sound);
    void play_relayed_sound_effect(netmsg::SoundEffect effect, netmsg::SoundEffectSource source);
    std::list<smlt::sig::connection> sound_connections_;

    /* Potentially 4 connected screens */
    smlt::Screen* screens_[4] = {0};
    void update_screens(float dt);
    float time_since_last_screen_update_ = 0.0f;

    struct VMUFrame {
        uint8_t data[(48 * 32) / 8];
    };

    VMUFrame vmu_shown_[4] = {};   /* DC99 */

    smlt::ui::Label* camera_label_ = nullptr;
    void update_camera_label();

    int leave_in_ = 0;      /* frames until leave_match(), so the LOADING text gets drawn first */
    void leave_match();
    float congratulate_in_ = 0.0f;  /* seconds, 0 = not */

    std::shared_ptr<LevelState> level_state_;

    smlt::ActorPtr ball_explode_ring_;
    float ball_scale_ = 0.0f;

    void activate_ball_ring();

    void update_ball_ring(float dt);

    struct EdgeIndicator {
        smlt::ui::Widget* indicator;
        smlt::ActorPtr car;
    };

    smlt::LimitedVector<EdgeIndicator, 4> edge_indicators_;
    void build_edge_indicators();
    void update_edge_indicators();
    void destroy_edge_indicators();

    float time_till_auto_kickoff_ = 10.0f;

    std::shared_ptr<OnScreenControls> onscreen_controls_;
    smlt::sig::connection focus_signal_;
    smlt::PlayingSoundPtr music_playing_;
};

void enable_stat_bar();
