#include <cstdio>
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

#include "sphere_car.h"
#include "../scenes/game.h"
#include "physics.h"

enum WheelLocation : int {
    FRONT_LEFT,
    FRONT_RIGHT,
    REAR_LEFT,
    REAR_RIGHT,
};

SphereCarBehaviour::SphereCarBehaviour(smlt::Debug* debug, smlt::behaviours::RigidBodySimulation* physics, GameScene* game, smlt::MeshPtr body_mesh, smlt::MeshPtr wheel_mesh, CarController* controller, CarProfile* profile):
    debug_(debug), physics_(physics),
    game_(game), wheel_mesh_(wheel_mesh), controller_(controller), profile_(profile), listener_(this) {

    is_network_controlled_ = dynamic_cast<NullController*>(controller);
}

void SphereCarBehaviour::move_to(const smlt::Vec3& position) {
    ball_body_->move_to(position);
    car_body_->move_to(position);
}

void SphereCarBehaviour::rotate_to(const smlt::Quaternion& rotation) {
    car_body_->rotate_to(rotation);
}

void SphereCarBehaviour::CarCollisionListener::on_collision_enter(const smlt::behaviours::Collision& collision) {
    static smlt::RandomGenerator rgen;

    auto is_car = collision.other_stage_node->data->exists("car");
    if(is_car) {
        if(!playing_sound_ || !playing_sound_->is_playing()) {
            /* Play the horn sound occasionally on collision between cars */
            bool use_horn = rgen.int_in_range(0, 30) < 2;
            auto name = (use_horn) ? "Horn" : "Crash";
            auto sound = collision.this_stage_node->stage->assets->find_sound(name);
            smlt::Actor* actor = dynamic_cast<smlt::Actor*>(collision.this_stage_node);

            if(actor) {
                playing_sound_ = actor->play_sound(sound, smlt::AUDIO_REPEAT_NONE, smlt::DISTANCE_MODEL_POSITIONAL);
                playing_sound_->set_reference_distance(150.0f);
                playing_sound_->set_gain((use_horn) ? 0.5f : 0.15f);
            }
        }
    }
}

void SphereCarBehaviour::on_behaviour_added(smlt::Organism* controllable) {
    node_ = (smlt::Actor*) controllable;

    boost_ = node_->stage->assets->find_sound("Boost");
    assert(boost_);

    auto trail_script = node_->stage->assets->find_particle_script("Trail");
    trail_ = node_->stage->new_particle_system(trail_script);
    trail_->move_to(0, 0, node_->aabb().depth() * 0.5f);
    trail_->set_parent(node_);
    trail_->set_cullable(false);
    trail_->set_render_priority(smlt::RENDER_PRIORITY_ABSOLUTE_FOREGROUND);

    /* Physics init */
    float ball_diameter = profile_->box_depth;
    float ball_r = ball_diameter * 0.5f;
    sphere_radius_ = ball_r * 0.8f;

    auto material = smlt::behaviours::PhysicsMaterial();
    material.bounciness = 0.1f;
    material.friction = 0.6f;
    material.density = 1000.0f / ((4.0f / 3.0f) * smlt::PI * (sphere_radius_ * sphere_radius_ * sphere_radius_));

    ball_ = node_->stage->new_actor();
    ball_->data->stash(node_, "car");

    ball_body_ = ball_->new_behaviour<smlt::behaviours::RigidBody>(physics_);
    ball_body_->add_sphere_collider(
        sphere_radius_ * 2.0f,
        material, CAR_BODY_ROUND_KIND
    );
    ball_body_->move_to(node_->absolute_position());
    ball_body_->register_collision_listener(&listener_);


    auto dim = smlt::Vec3(
        profile_->box_width,
        profile_->box_height,
        profile_->box_depth
    );

    material = smlt::behaviours::PhysicsMaterial();
    material.bounciness = 0.0001f;
    material.friction = 0.4f;
    material.density = profile_->mass / (dim.x * dim.y * dim.z);

    car_body_ = node_->new_behaviour<smlt::behaviours::KinematicBody>(physics_);
    //car_body_->add_box_collider(dim, material, CAR_BODY_SQUARE_KIND);

    float voffset = 0.495f;
    wheel_height_ = -profile_->box_height * voffset;

    wheels_[FRONT_LEFT] = node_->stage->new_actor_with_mesh(wheel_mesh_);
    wheels_[FRONT_LEFT]->set_parent(node_);
    wheels_[FRONT_LEFT]->move_to(
        -profile_->wheel_separation * 0.5f,
        wheel_height_,
        -profile_->axel_separation * 0.5f
    );

    wheels_[FRONT_RIGHT] = node_->stage->new_actor_with_mesh(wheel_mesh_);
    wheels_[FRONT_RIGHT]->set_parent(node_);
    wheels_[FRONT_RIGHT]->move_to(
        profile_->wheel_separation * 0.5f,
        wheel_height_,
        -profile_->axel_separation * 0.5f
    );
    wheels_[FRONT_RIGHT]->rotate_y_by(smlt::Degrees(180.0f));

    wheels_[REAR_LEFT] = node_->stage->new_actor_with_mesh(wheel_mesh_);
    wheels_[REAR_LEFT]->set_parent(node_);
    wheels_[REAR_LEFT]->move_to(
        -profile_->wheel_separation * 0.5f,
        wheel_height_,
        profile_->axel_separation * 0.5f
    );

    wheels_[REAR_RIGHT] = node_->stage->new_actor_with_mesh(wheel_mesh_);
    wheels_[REAR_RIGHT]->set_parent(node_);
    wheels_[REAR_RIGHT]->move_to(
        profile_->wheel_separation * 0.5f,
        wheel_height_,
        profile_->axel_separation * 0.5f
    );
    wheels_[REAR_RIGHT]->rotate_y_by(smlt::Degrees(180.0f));
}

void SphereCarBehaviour::on_behaviour_removed(smlt::Organism* controllable) {
    ball_body_->unregister_collision_listener(&listener_);

    ball_->destroy();
    ball_ = nullptr;
}

void SphereCarBehaviour::apply_friction(float dt) {
    float drift = 0.5f;
    auto inv = car_body_->rotation().inversed();
    auto local_vel = inv * ball_body_->linear_velocity();
    local_vel.x *= 0.9f + (smlt::fast_divide(drift, 10.0f));
    if(is_grounded_) {
#if defined(DC99_SCREEN_LOG) || defined(DC99_PHYS_PROBE)
        static int fn = 0;
        if((++fn % 30) == 1) {
            auto q = car_body_->rotation(); auto v0 = ball_body_->linear_velocity();
            auto v1 = car_body_->rotation() * local_vel;
            printf("DC99FRIC q=(%.3f,%.3f,%.3f,%.3f) |q|2=%.4f inv=(%.3f,%.3f,%.3f,%.3f) v0=(%.1f,%.1f,%.1f) local=(%.1f,%.1f,%.1f) v1=(%.1f,%.1f,%.1f) fd=%.4f\n",
                   q.x, q.y, q.z, q.w, q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w, inv.x, inv.y, inv.z, inv.w,
                   v0.x, v0.y, v0.z, local_vel.x, local_vel.y, local_vel.z, v1.x, v1.y, v1.z, smlt::fast_divide(drift, 10.0f));
        }
#endif
        ball_body_->set_linear_velocity(car_body_->rotation() * local_vel);
    }
}

void SphereCarBehaviour::update(float dt) {
    apply_steering(dt);
    update_wheels(dt);
    update_tilt(dt);
}

void SphereCarBehaviour::apply_gravity(float dt) {

}

void SphereCarBehaviour::update_tilt(float dt) {

}

void SphereCarBehaviour::update_wheels(float dt) {
    int i = 0;
    for(auto& wheel: wheels_) {
        /* Simulate suspension if we're not grounded */
        auto pos = wheel->position();
        pos.y = wheel_height_ * (is_grounded_ ? 1.0f : 1.4f);
        wheel->move_to(pos);

        float turn = controller_->steer() * 60.0f;
        if(i == REAR_LEFT || i == REAR_RIGHT) {
            turn = 0.0f;
        }

        wheel_rotation_ += ball_body_->linear_velocity().project_onto_vec3(car_body_->forward()).length_squared() * dt;
        wheel->rotate_to(smlt::Quaternion(smlt::Degrees(wheel_rotation_), smlt::Degrees(-turn), smlt::Degrees()));

        ++i;
    }
}

void SphereCarBehaviour::fixed_update(float dt) {
    check_ground(dt);

    /* DC99: the retail disc runs this whole function twice for every physics step (its engine called it twice),
     * and the game was tuned that way: twice the push, twice the grip, and boost that drains and fills twice as
     * fast. Newer engines call it once, which left the cars at well under half their retail acceleration.
     * Measured in the retail disc's memory: 80 of push where one call gives 40, 160 when boosting.
     * Jumping stays single: retail blocked the second one. */
    for(int i = 0; i < 2; ++i) {
        apply_acceleration(dt);
        apply_friction(dt);
        apply_gravity(dt);
    }
    apply_jump(dt);

    car_body_->move_to(ball_body_->position() + smlt::Vec3(0, (-sphere_radius_) + (profile_->box_height), 0));
#ifdef DC99_SCREEN_LOG
    {   /* DC99 physics probe: one line per second for the first car created */
        static SphereCarBehaviour* first = nullptr; static int n = 0;
        if(!first) first = this;
        if(first == this && (++n % 60) == 0) {
            auto p = ball_body_->position(); auto v = ball_body_->linear_velocity();
            printf("DC99PHYS dt=%.4f r=%.2f mass=%.2f pos=(%.1f,%.1f,%.1f) vel=(%.1f,%.1f,%.1f) grounded=%d\n",
                   dt, sphere_radius_, ball_body_->mass(), p.x, p.y, p.z, v.x, v.y, v.z, (int) is_grounded_);
        }
    }
#endif
}

void SphereCarBehaviour::late_update(float dt) {
}

void SphereCarBehaviour::set_controller(CarController* controller) {
    controller_ = controller;
    is_null_controller_ = bool(dynamic_cast<NullController*>(controller));
    is_network_controlled_ = is_null_controller_;
}

void SphereCarBehaviour::apply_steering(float dt) {
    float vel_mag = car_body_->linear_velocity().length_squared();
    float s = controller_->steer();

    if(controller_->rc()) {
        /* DC99: wheels turn a car only while it rolls, and the other way round when it rolls backwards */
        const float rolling = ball_body_->linear_velocity().dot(car_body_->forward());
        s *= 0.8f * smlt::clamp(rolling * (1.0f / 14.0f), -1.0f, 1.0f);
    }

    float degrees = (
        s *
        profile_->max_steer.value *
        profile_->max_steer_curve.value_y(vel_mag)
    );

    float torque = (smlt::fast_divide(degrees, profile_->max_steer.value)) * profile_->steer_coeff;

    smlt::Quaternion q(smlt::Degrees(), smlt::Degrees(-torque * dt), smlt::Degrees());
    car_body_->rotate_to(car_body_->rotation() * q);
    //car_body_->add_torque(smlt::Vec3::POSITIVE_Y * (-torque * ball_body_->mass()));
}

void SphereCarBehaviour::apply_acceleration(float dt) {
    auto boost = controller_->boost();
    if(is_network_controlled_) {   /* DC99: the server keeps track of their boost */
        boost_level_ = 1.0f;
        boost_exhausted_ = false;
    }

    /* If we've stopped boosting, then we disable the boost exhausted flag */
    if(boost < smlt::EPSILON && boost_exhausted_) {
        boost_exhausted_ = false;
    }

    if(boost_level_ <= 0.0f) {
        boost_level_ = 0.0f;
        boost_exhausted_ = true;
    }

    /* We don't allow boosting until the player stops boosting for at least
     * a frame! */
    if(boost_exhausted_) {
        boost = 0.0f;
    }

    bool is_boosting = boost >= 0.1f && boost_level_ > 0.0f;

    /* If we're a client, and we have a null controller is_network_controlled
     * will be true, and boost trails will be handled in apply_snapshot, and not
     * here */
    if(!is_network_controlled_) {
        /* Only emit particles if boosting is enabled */
        trail_->set_emitters_active(is_boosting);
    }

    /* You can boost in the air! */
    if(!is_grounded_ && !is_boosting) {
        was_boosting_last_frame_ = is_boosting;
        return;
    }

    auto f = car_body_->forward();

    /* Limit boosting in the air */
    auto bm = (is_grounded_) ? profile_->boost_multiplier : profile_->boost_multiplier * 0.5f;
    /* DC99: a half-pressed trigger used to push less than no boost at all */
    auto boost_multiplier = !is_boosting ? 1.0f : is_grounded_ ? 1.0f + (bm - 1.0f) * boost : bm * boost;
    auto acc = controller_->acceleration();

    if(is_boosting) {
        // Enable full acceleration
        acc = 1.0f;
        if(boost_level_ > 0.0f) {
            boost_level_ -= boost_discharge_rate_ * dt;
        } else {
            boost_level_ = 0.0f;
        }
    }

    controller_->on_boosting(is_boosting, boost_level_);

    /* If we're reversing, but not accelerating, then use the reverse value
     * for acceleration */
    float reversing = controller_->reverse();
    if(smlt::almost_equal(acc, 0.0f)) {
        if(!smlt::almost_equal(reversing, 0.0f)) {
            acc = -reversing;
        } else {
            /* We're not accelerating, and not reversing, so
             * add drag */
            ball_body_->add_acceleration_force(ball_body_->linear_velocity() * -0.9f);
        }
    }

    ball_body_->add_acceleration_force(
        profile_->acceleration * f * acc * boost_multiplier * 0.4f
    );

    /* Give the car a boost if we just started boosting */
    if(!is_network_controlled_ && !was_boosting_last_frame_ && is_boosting && ball_body_->linear_velocity().length_squared() < 70.0f) {
        ball_body_->set_linear_velocity(car_body_->forward() * 70.0f);
    }

#ifndef __DREAMCAST__
    /* FIXME: Disabled because I'm assuming this is hitting framerate.
     * Completely untested assumption. */
    if(is_boosting) {
        if(!boost_sound_ || !boost_sound_->is_playing()) {
            boost_sound_ =
                node_->play_sound(boost_, smlt::AUDIO_REPEAT_FOREVER);
        }
    } else if(boost_sound_ && boost_sound_->is_playing()) {
        boost_sound_->stop();
        boost_sound_ = smlt::PlayingSoundPtr();
    }
#endif

    was_boosting_last_frame_ = is_boosting;
    if(!is_boosting && is_grounded_) {
        // Recharge if not boosting and we're grounded
        boost_level_ += boost_charge_rate_ * dt;
        boost_level_ = std::min(boost_level_, 1.0f);
    }
}

void SphereCarBehaviour::check_ground(float dt) {
    float ray_length = sphere_radius_ * 1.01f;
    smlt::Ray ray = smlt::Ray(ball_body_->position(), smlt::Vec3::NEGATIVE_Y);

    GameScene::Hit hit;

    if(game_->ray_cast(ray, &hit, ray_length, node_)) {
        is_grounded_ = true;
    } else {
        is_grounded_ = false;
    }
}

void SphereCarBehaviour::apply_jump(float dt) {
    /* DC99: timed in game time. This used to be reset once per drawn frame, so a car
     * that still counted as "on the ground" on the next frame got a second push on
     * top of the first - and more often the higher the frame rate */
    const bool held = controller_->jump() > 0.01f;
    const bool pressed = held && !jump_held_;
    jump_held_ = held;

    if(jump_cooldown_ > 0.0f) jump_cooldown_ -= dt;

    if(!is_grounded_) {
        /* DC99: once per jump, a second one in the air. Stick centred: higher. Stick pushed: a dash that way */
        if(pressed && can_jump_again_) {
            can_jump_again_ = false;
            auto v = ball_body_->linear_velocity();
            const auto stick = controller_->stick();
            auto way = controller_->rc() ? car_body_->right() * stick.x + car_body_->forward() * stick.y
                                         : smlt::Vec3(stick.x, 0.0f, -stick.y);
            way.y = 0.0f;
            if(way.length_squared() > 0.16f) {
                way.normalize();
                v += way * 38.0f;
                const float flat = std::sqrt(v.x * v.x + v.z * v.z);
                if(flat > 115.0f) {     /* no faster than a car can go anyway */
                    v.x *= 115.0f / flat;
                    v.z *= 115.0f / flat;
                }
                v.y = std::max(v.y, 6.0f);
            } else {
                v.y = std::max(v.y, 0.0f) + 24.0f;
            }
            ball_body_->set_linear_velocity(v);
        }
        return;
    }

    if(jump_cooldown_ > 0.0f) {
        return;
    }
    can_jump_again_ = false;

    if(!held) {
        return;
    }

    /* A car already moving up (bounced off another one) only gets topped up */
    const float jump_speed = profile_->jump_strength * dt;
    const float wanted = std::min(jump_speed, 1.25f * jump_speed - ball_body_->linear_velocity().y);
    if(wanted > 0.0f) {
        ball_body_->add_acceleration_force(smlt::Vec3::POSITIVE_Y * (wanted / dt));
    }
    jump_cooldown_ = 0.25f;
    can_jump_again_ = true;
}


void SphereCarBehaviour::enable_controller(bool value) {
    if(controller_) {
        controller_->set_enabled(value);
    }
}

void SphereCarBehaviour::stop_moving() {
    ball_body_->set_linear_velocity(smlt::Vec3());
    ball_body_->set_angular_velocity(smlt::Vec3());
}
