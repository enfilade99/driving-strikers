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

#include <simulant/simulant.h>

#include "../scenes/base/game_config_holder.h"

class CarController;
class GameScene;
class CarProfile;

class SphereCarBehaviour:
    public smlt::Behaviour,
    public smlt::RefCounted<SphereCarBehaviour> {

public:
    SphereCarBehaviour(
        smlt::Debug* debug,
        smlt::behaviours::RigidBodySimulation* physics,
        GameScene* game,
        smlt::MeshPtr body_mesh,
        smlt::MeshPtr wheel_mesh,
        CarController* controller,
        CarProfile* profile);

    void move_to(const smlt::Vec3& position);
    void rotate_to(const smlt::Quaternion& rotation);

    void on_behaviour_added(smlt::Organism* controllable) override;

    void on_behaviour_removed(smlt::Organism *controllable) override;

    void update(float dt) override;
    void fixed_update(float dt) override;
    void late_update(float dt) override;

    void set_controller(CarController* controller);

    const char* name() const override {
        return "Car";
    }

    float speed() const {
        return ball_body_->linear_velocity().length();
    }

    float boost_level() const {
        return boost_level_;
    }

    smlt::behaviours::impl::DynamicBody* sphere_body() const {
        return ball_body_;
    }

    smlt::behaviours::impl::DynamicBody* box_body() const {
        return car_body_;
    }

    bool is_cpu_controlled() const;

    void enable_controller(bool value=true);

    bool was_boosting_last_frame() const {
        return was_boosting_last_frame_;
    }

    smlt::ParticleSystemPtr boost_trail() const {
        return trail_;
    }

    smlt::sig::signal<void (smlt::ActorPtr)>& signal_flipped() { return signal_flipped_; }

    void set_team(Team team) { team_ = team; }
    Team team() const { return team_; }

    void stop_moving();

    float sphere_radius() const {
        return sphere_radius_;
    }

private:
    smlt::ActorPtr node_;
    smlt::Debug* debug_ = nullptr;
    smlt::behaviours::RigidBodySimulation* physics_ = nullptr;
    smlt::behaviours::RigidBody* ball_body_ = nullptr;
    smlt::behaviours::KinematicBody* car_body_ = nullptr;
    GameScene* game_ = nullptr;
    smlt::MeshPtr wheel_mesh_;
    CarController* controller_ = nullptr;
    bool is_null_controller_ = false;
    bool is_network_controlled_ = false;
    CarProfile* profile_ = nullptr;
    float sphere_radius_ = 0.0f;

    /* This is the ball that collides with the stadium */
    smlt::ActorPtr ball_;

    void apply_steering(float dt);
    void apply_acceleration(float dt);
    void check_ground(float dt);
    void apply_friction(float dt);
    void apply_jump(float dt);
    void apply_gravity(float dt);
    void update_wheels(float dt);
    void update_tilt(float dt);

    smlt::ParticleSystemPtr trail_;

    bool is_grounded_ = false;
    float jump_cooldown_ = 0.0f;   /* DC99: seconds until another jump is allowed */
    bool jump_held_ = false;       /* DC99: for the second jump, in the air */
    bool can_jump_again_ = false;
    float boost_charge_rate_ = 1.0f;
    float boost_discharge_rate_ = 0.5f;
    float boost_level_ = 1.0f;
    bool was_boosting_last_frame_ = false;
    bool boost_exhausted_ = false;

    /* Driving Strikers specific code */
    Team team_ = TEAM_A;

    smlt::sig::signal<void (smlt::ActorPtr)> signal_flipped_;
    float time_flipped_ = 0.0f;

    smlt::ActorPtr wheels_[4];

    /* We use this to simulate suspension when the car is in the air */
    float wheel_height_ = 0.0f;
    float wheel_rotation_ = 0.0f;

    class CarCollisionListener : public smlt::behaviours::CollisionListener {
    public:
        CarCollisionListener(SphereCarBehaviour* behaviour):
            behaviour_(behaviour) {}

        void on_collision_enter(const smlt::behaviours::Collision& collision) override;

    private:
        SphereCarBehaviour* behaviour_ = nullptr;
        smlt::PlayingSoundPtr playing_sound_;
    };

    CarCollisionListener listener_;
    smlt::PlayingSoundPtr boost_sound_;
    smlt::SoundPtr boost_;
};
