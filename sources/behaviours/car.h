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

#include <string>
#include <cstdint>
#include <memory>
#include <simulant/simulant.h>
#include "curves.h"
#include "../scenes/clubs.h"
#include "../networking/utils.h"
#include "../scenes/base/game_config_holder.h"
#include "../options.h"
#include "../dc99_debug.h"
#include "../misc/onscreen_controls.h"

namespace smlt {
namespace network {

class NetworkManager;

}
}

class GameScene;

enum Strategy {
    STRATEGY_NEUTRAL,
    STRATEGY_ATTACK,
    STRATEGY_DEFENSE
};


enum WheelPosition : int {
    WHEEL_FRONT_LEFT,
    WHEEL_FRONT_RIGHT,
    WHEEL_REAR_LEFT,
    WHEEL_REAR_RIGHT,
};

class CarController {
public:
    virtual ~CarController() {}
    virtual float acceleration() const = 0;
    virtual float steer() const = 0;
    virtual float jump() const = 0;
    virtual float boost() const = 0;

    /* Return a value between 0 and 1 depending on the reverse power */
    virtual float reverse() const = 0;

    virtual void set_enabled(bool value) {
        enabled_ = value;
    }

    /* DC99: steered like an RC car: left and right turn the car itself, and only while it rolls */
    virtual bool rc() const { return false; }

    /* DC99: where the stick is, right and up */
    virtual smlt::Vec2 stick() const { return smlt::Vec2(); }

    /* Do something when boost actually happens */
    virtual void on_boosting(bool, float) {}

protected:
    bool enabled_ = true;
};

class NullController : public CarController {
public:
    virtual float acceleration() const { return 0.0f; }
    virtual float steer() const { return 0.0f; }
    virtual float jump() const { return 0.0f; }
    virtual float boost() const { return 0.0f; }
    virtual float reverse() const { return 0.0f; }
};

/* DC99: another player's car, on our console: keeps going the way the server last said it was being driven */
class RemoteController : public NullController {
public:
    float acceleration() const override { return enabled_ ? std::max(0.0f, throttle) : 0.0f; }
    float reverse() const override { return enabled_ ? std::max(0.0f, -throttle) : 0.0f; }
    float boost() const override { return enabled_ && boosting ? 1.0f : 0.0f; }
    float throttle = 0.0f;
    bool boosting = false;
};

/** Turns the car based on a local axis (e.g. steer left, turn left) */
class PlayerController : public CarController {
public:
    PlayerController(smlt::GameControllerIndex controller_index, smlt::InputManager* input, const std::string& input_prefix):
        input_(input),
        controller_index_(controller_index) {


        v_axis_ = input_prefix + "Vertical";
        h_axis_ = input_prefix + "Horizontal";
        l_axis_ = input_prefix + "LTrigger";
        r_axis_ = input_prefix + "RTrigger";
        j_axis_ = input_prefix + "Jump";
        b_axis_ = input_prefix + "Boost";
    }

    float reverse() const override {
        if(!enabled_) {
            return 0.0f;
        }

        return input_->axis_value(l_axis_);
    }

    float acceleration() const override {
        if(!enabled_) {
            return 0.0f;
        }

        float pos = input_->axis_value(r_axis_);
        float neg = input_->axis_value(l_axis_);
        auto v = pos - neg;
        return v;
    }

    float steer() const override {
        if(!enabled_) {
            return 0.0f;
        }

        return input_->axis_value(h_axis_);
    }

    float jump() const override {
        if(!enabled_) {
            return 0.0f;
        }

        return input_->axis_was_pressed(j_axis_);
    }

    float boost() const override {
        if(!enabled_) {
            return 0.0f;
        }

        float result = input_->axis_value(b_axis_);
        return result;
    }

private:
    smlt::InputManager* input_ = nullptr;
    smlt::GameControllerIndex controller_index_ = smlt::GameControllerIndex(0);

    std::string v_axis_;
    std::string h_axis_;
    std::string j_axis_;
    std::string b_axis_;
    std::string l_axis_;
    std::string r_axis_;
};

/** Turns the car based on the global axis (e.g. steer left, go left) */
class PlayerControllerGlobal : public CarController {
public:
    PlayerControllerGlobal(smlt::GameControllerIndex controller_index, smlt::InputManager* input, const std::string& input_prefix):
        input_(input),
        controller_index_(controller_index) {

        v_axis_ = input_prefix + "Vertical";
        h_axis_ = input_prefix + "Horizontal";
        l_axis_ = input_prefix + "LTrigger";
        r_axis_ = input_prefix + "RTrigger";
        j_axis_ = input_prefix + "Jump";
        b_axis_ = input_prefix + "Boost";

        do_rumble_ = get_options()->rumble_enabled;
    }

    void set_onscreen_controls(OnScreenControls* controls) {
        onscreen_controls_ = controls;
    }

    virtual float axis_value(const std::string& axis) const {
        if(dc99_driving()) {
            float x, y, b;
            dc99_drive(dc99_drive_time, x, y, b);
            return axis == h_axis_ ? x : axis == v_axis_ ? y : axis == b_axis_ ? b : 0.0f;
        }
        if(onscreen_controls_) {
            if(axis == v_axis_) {
                return onscreen_controls_->direction().y;
            } else if(axis == h_axis_) {
                return onscreen_controls_->direction().x;
            } else if(axis == b_axis_) {
                return onscreen_controls_->boost();
            } else if(axis == j_axis_) {
                return onscreen_controls_->jump();
            } else {
                return 0.0f;
            }
        }
        return input_->axis_value(axis);
    }

    virtual bool axis_was_pressed(const std::string& axis) const {
        return input_->axis_was_pressed(axis);
    }

    float reverse() const override {
        if(!enabled_) {
            return 0.0f;
        }

        return axis_value(l_axis_);
    }

    float acceleration() const override {
        if(!enabled_) {
            return 0.0f;
        }

#if 0
        /* Acc/break triggers */
        float pos = input_->axis_value(r_axis_);
        float neg = input_->axis_value(l_axis_);
        return pos - neg;
#else
        if(rc()) {
            return smlt::clamp(axis_value(r_axis_) - axis_value(l_axis_), -1.0f, 1.0f);
        }
        smlt::Vec2 v(axis_value(v_axis_), axis_value(h_axis_));
        v.limit(1.0f);
        return v.length() * (axis_value(l_axis_) > 0.1f ? -1.0f : 1.0f);
#endif
    }

    float steer() const override;
    bool rc() const override { return get_options()->rc; }
    smlt::Vec2 stick() const override { return enabled_ ? smlt::Vec2(axis_value(h_axis_), axis_value(v_axis_)) : smlt::Vec2(); }

    float jump() const override {
        if(!enabled_) {
            return 0.0f;
        }

        return axis_value(j_axis_);
    }

    float boost() const override {
        if(!enabled_) {
            return 0.0f;
        }

        /* Trigger or b button boosts */
        if(rc()) return axis_value(b_axis_);   /* the other one is the gas */
        float result = std::max(axis_value(b_axis_), axis_value(r_axis_));
        return result;
    }

    void on_boosting(bool is_boosting, float amount) override {
        auto c = smlt::get_app()->window->input_state->game_controller(controller_index_);
        if(c && do_rumble_) {
            if(is_boosting) {
                c->start_rumble(0.4f, 0.4f, smlt::Seconds(2.5f));
            } else {
                c->stop_rumble();
            }
        }
    }

    void set_rigid_body(smlt::behaviours::impl::DynamicBody* body) {
        body_ = body;
    }

    bool has_rigid_body() const {
        return body_;
    }

private:
    smlt::InputManager* input_ = nullptr;
    smlt::GameControllerIndex controller_index_ = smlt::GameControllerIndex(0);
    bool do_rumble_ = true;

    smlt::behaviours::impl::DynamicBody* body_ = nullptr;

    std::string v_axis_;
    std::string h_axis_;
    std::string j_axis_;
    std::string b_axis_;
    std::string l_axis_;
    std::string r_axis_;

    OnScreenControls* onscreen_controls_ = nullptr;
};



inline InterpolationCurve generate_steer_curve() {
    /* Generate a curve, X == velocity, Y == max steer amount (normalised) */
    InterpolationCurve result;
    result.add_stop(0, 1.5f);
    result.add_stop(0.5f * 0.5f, 1.0f);
    result.add_stop(5000.0f * 5000.0f, 1.0f);
    return result;
}

inline InterpolationCurve generate_friction_curve() {
    /* Generate a curve, X == velocity, Y == max steer amount (normalised) */
    InterpolationCurve result;
    result.add_stop(0.0f, 1.0f);
    result.add_stop(100.0f, 0.5f);
    return result;
}

struct CarProfile {
    /* Constant mass, changing this will affect everything so don't. 1000kg is a nice
     * round number, and nearly the weight of a mini cooper :) */
    float mass = 1000.0f;

    float wheel_radius = 0.8f;
    float suspension_length = 0.025f;
    float suspension_stiffness = 600.0f;
    float suspension_damping = 120.0f;

    float box_width = 4.0f;
    float box_height = 2.0f;
    float box_depth = 10.5f;

    float axel_separation = 7.0f;  // Distance between axels (front/back)
    float wheel_separation = 3.5f; // Distance between wheels (left/right)

    float acceleration = 100.0f;
    float boost_multiplier = 2.0f;
    float boost_seconds = 2.5f;
    float boost_charge_seconds = 5.0f;

    smlt::Degrees max_steer = smlt::Degrees(85.0f);
    InterpolationCurve max_steer_curve = generate_steer_curve();
    float steer_coeff = 200.0f;

    float friction = 0.85f;
    InterpolationCurve lateral_friction_curve = generate_friction_curve();

    float downforce = 30.0f;
    float rollforce = 1000.0f;
    float max_suspension_force = 1200.0f;

    float jump_strength = 2500.0f;
    float max_linear_velocity = 85.0f;
};

class CarBehaviour;

class CarCollisionListener : public smlt::behaviours::CollisionListener {
public:
    CarCollisionListener(CarBehaviour* behaviour):
        behaviour_(behaviour) {}

    void on_collision_enter(const smlt::behaviours::Collision& collision) override;

private:
    CarBehaviour* behaviour_ = nullptr;
    smlt::PlayingSoundPtr playing_sound_;
};

class CarBehaviour:
    public smlt::Behaviour,
    public smlt::RefCounted<CarBehaviour> {

public:
    CarBehaviour(
        smlt::Debug* debug,
        smlt::behaviours::RigidBodySimulation* physics,
        GameScene* game,
        smlt::MeshPtr body_mesh,
        smlt::MeshPtr wheel_mesh,
        CarController* controller,
        const CarProfile& profile=CarProfile()
    );

    void on_behaviour_added(smlt::Organism* controllable) override;
    void on_behaviour_removed(smlt::Organism *controllable) override;

    void fixed_update(float dt) override;
    void update(float dt) override;
    void late_update(float dt) override;

    void set_controller(CarController* controller) {
        controller_ = controller;
        is_null_controller_ = bool(dynamic_cast<NullController*>(controller));
    }

    const char* name() const override {
        return "Car";
    }

    float speed() const {
        return rigid_body_->linear_velocity().length();
    }

    float boost_level() const {
        return boost_level_;
    }

    smlt::behaviours::impl::DynamicBody* body() const {
        return rigid_body_;
    }

    bool is_cpu_controlled() const;

    void enable_controller(bool value=true);

    bool was_boosting_last_frame() const {
        return was_boosting_last_frame_;
    }

    smlt::ParticleSystemPtr boost_trail() const {
        return trail_;
    }

private:
    bool is_null_controller_ = false;
    smlt::Debug* debug_ = nullptr;
    smlt::behaviours::RigidBodySimulation* physics_ = nullptr;
    GameScene* game_;

    CarCollisionListener listener_;

    CarController* controller_;
    CarProfile profile_;

    smlt::ActorPtr actor_;
    smlt::MeshPtr body_mesh_;
    smlt::MeshPtr wheel_mesh_;
    smlt::behaviours::impl::DynamicBody* rigid_body_ = nullptr;

    smlt::ParticleSystemPtr trail_;

    /* Wheel positions relative to the actor */
    struct WheelData {
        float previous_suspension_length = 1.0f;
        smlt::Vec4 position;
        smlt::ActorPtr actor;

        float compression;
        smlt::Vec3 last_transformed_position;
        smlt::Vec3 last_hit_normal;
        smlt::Vec3 last_impact_point;
        bool is_grounded;

        smlt::Vec3 forward = smlt::Vec3::FORWARD;
    };

    WheelData wheels_[4];

    bool is_grounded_ = false;
    bool jump_force_applied_ = false;
    std::size_t grounded_wheel_count_ = 0;

    float boost_charge_rate_ = 0.0f;
    float boost_discharge_rate_ = 0.0f;
    float boost_level_ = 1.0f;
    bool was_boosting_last_frame_ = false;
    bool boost_exhausted_ = false;

    void check_ground(float dt);
    void reposition_wheels();

    void apply_steering();
    void apply_acceleration(float dt);
    void apply_friction(float dt);

    void apply_stablisation(float dt);
    void apply_jump();
    void apply_limits();

    smlt::sig::signal<void (smlt::ActorPtr)> signal_flipped_;
    float time_flipped_ = 0.0f;

    void check_flipped(float dt);

    /* Driving Strikers specific code */
    Team team_ = TEAM_A;

public:
    smlt::sig::signal<void (smlt::ActorPtr)>& signal_flipped() { return signal_flipped_; }

    void set_team(Team team) { team_ = team; }
    Team team() const { return team_; }
};
