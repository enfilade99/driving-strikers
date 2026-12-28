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

#include <simulant/simulant.h>

#include "car.h"
#include "controllers/ai.h"
#include "../scenes/game.h"
#include "physics.h"

#define CAR_DEBUG 0
#define BOUNCE_RAYCAST 0

#if !BOUNCE_RAYCAST
struct Hit {
    smlt::Vec3 normal;
    smlt::Vec3 impact_point;
    float distance;
};

static bool is_normalized(const smlt::Vec3& dir) {
    float l = dir.length_squared();
    return l > 0.98f && l < 1.02f;
}

static smlt::optional<Hit> ray_cast(const smlt::Plane& p, const smlt::Ray& r, float max_length) {
    assert(is_normalized(r.dir));

    auto v = r.dir;
    auto origin = r.start;
    float d = p.n.dot(v);

    if (std::abs(d) > smlt::EPSILON)
    {
        float t = -smlt::fast_divide((p.n.dot(origin) + p.d), d);
        if (t >= 0) {
            Hit hit;
            hit.normal = p.n;
            hit.impact_point = r.start + (t * v);
            hit.distance = (hit.impact_point - r.start).length();
            if(hit.distance > max_length) {
                return smlt::optional<Hit>();
            } else {
                return smlt::optional<Hit>(hit);
            }
        }
    }

    return smlt::optional<Hit>();
}

#endif

void CarCollisionListener::on_collision_enter(const smlt::behaviours::Collision& collision) {
    static smlt::RandomGenerator rgen;

    auto is_car = collision.other_stage_node->has_behaviour<CarBehaviour>();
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
                playing_sound_->set_gain((use_horn) ? 0.25f : 0.15f);
            }
        }
    }
}


const static smlt::Quaternion DEGREES180 = smlt::Quaternion(smlt::Degrees(0), smlt::Degrees(180), smlt::Degrees(0));

CarBehaviour::CarBehaviour(smlt::Debug* debug,
    smlt::behaviours::RigidBodySimulation* physics, GameScene *game,
    smlt::MeshPtr body_mesh,
    smlt::MeshPtr wheel_mesh,
    CarController *controller, const CarProfile &profile):
    debug_(debug),
    physics_(physics),
    game_(game),
    listener_(this),
    controller_(controller),
    profile_(profile),
    body_mesh_(body_mesh),
    wheel_mesh_(wheel_mesh) {

    boost_charge_rate_ = smlt::fast_divide(1.0f, profile.boost_charge_seconds);
    boost_discharge_rate_ = smlt::fast_divide(1.0f, profile.boost_seconds);
}

void CarBehaviour::on_behaviour_removed(smlt::Organism *controllable) {
    if(rigid_body_) {
        rigid_body_->unregister_collision_listener(&listener_);
    }
}

void CarBehaviour::on_behaviour_added(smlt::Organism* controllable) {
    actor_ = dynamic_cast<smlt::Actor*>(controllable);
    actor_->set_mesh(body_mesh_);

    auto trail_script = actor_->stage->assets->find_particle_script("Trail");
    trail_ = actor_->stage->new_particle_system(trail_script);
    trail_->move_to(0, 0, body_mesh_->depth() * 0.5f);
    trail_->set_parent(actor_);
    trail_->set_cullable(false);
    trail_->set_render_priority(smlt::RENDER_PRIORITY_ABSOLUTE_FOREGROUND);

    auto dim = smlt::Vec3(
        profile_.box_width,
        profile_.box_height,
        profile_.box_depth
    );

    auto material = smlt::behaviours::PhysicsMaterial();
    material.bounciness = 0.0001f;
    material.friction = 0.4f;
    material.density = profile_.mass / (dim.x * dim.y * dim.z);

    float diameter = std::min(dim.x, dim.y);
    auto null_material = material;
    null_material.density = 0.0f;

    if(game_->config->type == GAME_TYPE_ONLINE_CLIENT || game_->config->type == GAME_TYPE_NETWORK_CLIENT) {
        rigid_body_ = actor_->new_behaviour<smlt::behaviours::KinematicBody>(physics_);
    } else {
        rigid_body_ = actor_->new_behaviour<smlt::behaviours::RigidBody>(physics_);
        //rigid_body_->set_angular_damping(0.2f);
        rigid_body_->add_box_collider(dim, material, CAR_BODY_SQUARE_KIND);
        rigid_body_->set_center_of_mass(rigid_body_->center_of_mass() + smlt::Vec3(0.0f, -1.2f, -0.3f));

        /* This is the stadium collider */
        smlt::Vec3 offset(0, 0, (dim.z - diameter) * 0.5f);
        rigid_body_->add_sphere_collider(diameter, null_material, CAR_BODY_ROUND_KIND, offset);
        rigid_body_->add_sphere_collider(diameter, null_material, CAR_BODY_ROUND_KIND, -offset);
    }

    rigid_body_->register_collision_listener(&listener_);

    const float voffset = 0.0;

    wheels_[WHEEL_FRONT_LEFT].position = smlt::Vec4(
        -profile_.wheel_separation * 0.5f,
        -profile_.box_height * voffset,
        -profile_.axel_separation * 0.5f,
        1.0f
    );

    wheels_[WHEEL_FRONT_RIGHT].position = smlt::Vec4(
        profile_.wheel_separation * 0.5f,
        -profile_.box_height * voffset,
        -profile_.axel_separation * 0.5f,
        1.0f
    );

    wheels_[WHEEL_REAR_LEFT].position = smlt::Vec4(
        -profile_.wheel_separation * 0.5f,
        -profile_.box_height * voffset,
        profile_.axel_separation * 0.5f,
        1.0f
    );

    wheels_[WHEEL_REAR_RIGHT].position = smlt::Vec4(
        profile_.wheel_separation * 0.5f,
        -profile_.box_height * voffset,
        profile_.axel_separation * 0.5f,
        1.0f
    );

    auto fl = wheels_[WHEEL_FRONT_LEFT].actor = actor_->stage->new_actor_with_mesh(wheel_mesh_);
    fl->set_parent(actor_);
    fl->move_to(wheels_[WHEEL_FRONT_LEFT].position.xyz());

    auto fr = wheels_[WHEEL_FRONT_RIGHT].actor = actor_->stage->new_actor_with_mesh(wheel_mesh_);
    fr->set_parent(actor_);
    fr->move_to(wheels_[WHEEL_FRONT_RIGHT].position.xyz());
    fr->rotate_to(DEGREES180);

    auto rl = wheels_[WHEEL_REAR_LEFT].actor = actor_->stage->new_actor_with_mesh(wheel_mesh_);
    rl->set_parent(actor_);
    rl->move_to(wheels_[WHEEL_REAR_LEFT].position.xyz());

    auto rr = wheels_[WHEEL_REAR_RIGHT].actor = actor_->stage->new_actor_with_mesh(wheel_mesh_);
    rr->set_parent(actor_);
    rr->move_to(wheels_[WHEEL_REAR_RIGHT].position.xyz());
    rr->rotate_to(DEGREES180);
}

void CarBehaviour::fixed_update(float dt) {
    /* Fire 4 downward rays, apply spring forces to */
    check_ground(dt);

    /* This positions the visual wheels relative to the suspension
     * compression */
    reposition_wheels();

    if(is_null_controller_) {
        return;
    }

    apply_steering();
    apply_friction(dt);
    apply_acceleration(dt);
    apply_jump();

    apply_stablisation(dt);
    apply_limits();

    check_flipped(dt);
}

void CarBehaviour::update(float dt) {
    /*
    auto debug = actor_->stage->enable_debug();
    debug->draw_point(rigid_body_->absolute_center_of_mass(), smlt::Colour::RED, 0.1f, false);
    debug->set_point_size(1.0f); */
}

void CarBehaviour::late_update(float dt) {
    jump_force_applied_ = false;
}

bool CarBehaviour::is_cpu_controlled() const {
    return dynamic_cast<AIController*>(controller_);
}

void CarBehaviour::enable_controller(bool value) {
    if(controller_) {
        controller_->set_enabled(value);
    }
}

void CarBehaviour::check_ground(float dt) {
    smlt::Mat4 trans;
    smlt::Mat4 rot(rigid_body_->rotation());
    auto pos = rigid_body_->position();


    trans[12] = pos.x;
    trans[13] = pos.y;
    trans[14] = pos.z;
    auto transform = trans * rot;

    auto dir = -rigid_body_->up();

    int intersection_count = 0;

    float wheel_diameter = profile_.wheel_radius * 2.0f;
    float stiffness = profile_.suspension_stiffness;
    float length = profile_.suspension_length + (profile_.box_height * 0.475f);

    for(std::size_t i = 0; i < 4; ++i) {
        auto start = (transform * wheels_[i].position).xyz();
        float ray_length = wheel_diameter + length;

#if CAR_DEBUG
        debug_->draw_ray(start, dir * ray_length, smlt::Colour::PURPLE, 0.1f, false);
#endif

#if BOUNCE_RAYCAST
        auto hit = physics_->ray_cast(start, dir, ray_length);
#else
        smlt::Ray ray(start, dir);
        auto hit = ray_cast(smlt::Plane(smlt::Vec3::UP, 0.0f), ray, ray_length);
#endif
        if(hit && hit.value().normal.dot(-dir) > 0.75f) {
            auto result = hit.value();

            ++intersection_count;

            auto current_length = (result.distance - wheel_diameter);
            auto previous_length = wheels_[i].previous_suspension_length;

            float c = std::max(0.0f, length - current_length);
            float l = std::max(0.0f, previous_length - current_length);
            float impulse_force = stiffness * c + profile_.suspension_damping * smlt::fast_divide(l, dt);
            impulse_force = std::min(impulse_force, profile_.max_suspension_force);

            /* Apply lifting force */
            rigid_body_->add_impulse_at_position(-dir * impulse_force, start); //result.impact_point);

            wheels_[i].previous_suspension_length = current_length;
            wheels_[i].last_hit_normal = result.normal;
            wheels_[i].is_grounded = true;
            wheels_[i].last_transformed_position = start;
            wheels_[i].last_impact_point = result.impact_point;

            /* Compression ratio. 0.0f fully compressed, 1.0f fully extended */
            wheels_[i].compression = smlt::fast_divide(current_length, length);
            wheels_[i].compression = smlt::clamp(wheels_[i].compression, 0.0f, 1.0f);

#if CAR_DEBUG
            fprintf(stderr, "%f\n", wheels_[i].compression);
#endif

        } else {
            /* Suspension must be at full stretch */
            wheels_[i].previous_suspension_length = profile_.suspension_length;
            wheels_[i].is_grounded = false;
            wheels_[i].compression = 1.0f;
        }
    }

#if CAR_DEBUG
    fprintf(stderr, "%d\n", intersection_count);
#endif
    grounded_wheel_count_ = intersection_count;
    is_grounded_ = intersection_count >= 3;
}

void CarBehaviour::reposition_wheels() {
    wheels_[WHEEL_FRONT_LEFT].actor->move_to(
        wheels_[WHEEL_FRONT_LEFT].position.xyz() +
        smlt::Vec3(0.0f, -(wheels_[WHEEL_FRONT_LEFT].previous_suspension_length + profile_.wheel_radius), 0.0f)
    );

    wheels_[WHEEL_FRONT_RIGHT].actor->move_to(
        wheels_[WHEEL_FRONT_RIGHT].position.xyz() +
        smlt::Vec3(0.0f, -(wheels_[WHEEL_FRONT_RIGHT].previous_suspension_length + profile_.wheel_radius), 0.0f)
    );

    wheels_[WHEEL_REAR_LEFT].actor->move_to(
        wheels_[WHEEL_REAR_LEFT].position.xyz() +
        smlt::Vec3(0.0f, -(wheels_[WHEEL_REAR_LEFT].previous_suspension_length + profile_.wheel_radius), 0.0f)
    );

    wheels_[WHEEL_REAR_RIGHT].actor->move_to(
        wheels_[WHEEL_REAR_RIGHT].position.xyz() +
        smlt::Vec3(0.0f, -(wheels_[WHEEL_REAR_RIGHT].previous_suspension_length + profile_.wheel_radius), 0.0f)
    );
}

void CarBehaviour::apply_steering() {
    float vel_mag = rigid_body_->linear_velocity().length_squared();

    float s = controller_->steer();

    float degrees = (
        s *
        profile_.max_steer.value *
        profile_.max_steer_curve.value_y(vel_mag)
    );

    auto f = rigid_body_->forward();
    auto wf = (
        f * smlt::Quaternion(rigid_body_->up(), smlt::Degrees(smlt::clamp(-degrees, -45, 45)))
    ).normalized();

    auto rot = f.rotation_to(wf);

    wheels_[WHEEL_FRONT_LEFT].forward = wf;
    wheels_[WHEEL_FRONT_RIGHT].forward = wf;
    wheels_[WHEEL_REAR_LEFT].forward = f;
    wheels_[WHEEL_REAR_RIGHT].forward = f;

    wheels_[WHEEL_FRONT_LEFT].actor->rotate_to(rot);
    wheels_[WHEEL_FRONT_RIGHT].actor->rotate_to(rot * DEGREES180);

    float torque = (smlt::fast_divide(degrees, profile_.max_steer.value)) * profile_.steer_coeff;
    if(!is_grounded_) {
        torque *= 0.25f;
    }

    rigid_body_->add_torque(rigid_body_->up() * (-torque * rigid_body_->mass()));
}

void CarBehaviour::apply_acceleration(float dt) {
    auto boost = controller_->boost();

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

    if(!is_boosting && is_grounded_) {
        // Recharge if not boosting and we're grounded
        boost_level_ += boost_charge_rate_ * dt;
        boost_level_ = std::min(boost_level_, 1.0f);
    }

    /* Only emit particles if boosting is enabled */
    trail_->set_emitters_active(is_boosting);

    /* You can boost in the air! */
    if(!is_grounded_ && !is_boosting) {
        was_boosting_last_frame_ = is_boosting;
        return;
    }

    auto f = (is_grounded_) ? smlt::Plane(smlt::Vec3::POSITIVE_Y, 0).project(rigid_body_->forward()) : rigid_body_->forward();

    /* Limit boosting in the air */
    auto bm = (is_grounded_) ? profile_.boost_multiplier : profile_.boost_multiplier * 0.5f;
    auto boost_multiplier = (is_boosting) ? bm * boost : 1.0f;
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

    /* If we're reversing, but not accelerating, then use the reverse value
     * for acceleration */
    float reversing = controller_->reverse();
    if(smlt::almost_equal(acc, 0.0f) && !smlt::almost_equal(reversing, 0.0f)) {
        acc = -reversing;
    }

    rigid_body_->add_acceleration_force(
        profile_.acceleration * f * acc * boost_multiplier
    );

    was_boosting_last_frame_ = is_boosting;
}

void CarBehaviour::apply_friction(float dt) {
    if(!is_grounded_) {
        /* If we're in the air, we still apply air drag, although reduced */
        auto vel = rigid_body_->linear_velocity();
        rigid_body_->add_acceleration_force(-vel * profile_.friction * 0.3f);
        rigid_body_->add_torque(rigid_body_->angular_velocity() * -0.5f * dt);
        return;
    }

    for(auto& wheel: wheels_) {
        if(!wheel.is_grounded) {
            continue;
        }

        auto vel = rigid_body_->linear_velocity_at(wheel.last_impact_point);
        vel = smlt::Plane(rigid_body_->up(), 0).project(vel);

        //float bearing = (1.0f / grounded_wheel_count_) * wheel.compression; // FIXME: this correct?

        auto right_vector = wheel.forward.cross(rigid_body_->up());

        auto forward_strength = std::abs(wheel.forward.dot(vel));
        auto side_strength = std::abs(right_vector.dot(vel));

        float ratio = smlt::fast_divide(side_strength, (side_strength + forward_strength));
        float friction = profile_.lateral_friction_curve.value_y(ratio);

        auto final_force = -vel * friction * profile_.friction;
        auto force_position = wheel.last_transformed_position;// + ((profile_.box_height * 0.75f) * rigid_body_->up());

#if CAR_DEBUG
        debug_->draw_ray(force_position, final_force, smlt::Colour::YELLOW, 0.001f, false);
#endif

        rigid_body_->add_acceleration_force_at_position(
            final_force,
            force_position
        );
    }
}

void CarBehaviour::apply_jump() {
    if(!is_grounded_) {
        return;
    }

    float j = controller_->jump();

    if(std::abs(j) > 0.01f && !jump_force_applied_) {
        rigid_body_->add_acceleration_force(rigid_body_->up() * profile_.jump_strength);
        jump_force_applied_ = true;
    }
}

void CarBehaviour::check_flipped(float dt) {
    bool flipped = rigid_body_->linear_velocity().length_squared() < 0.001f && !is_grounded_;
    bool lost = rigid_body_->position().y < -25.0f;

    if(flipped || lost) {
        time_flipped_ += dt;
        if(time_flipped_ > 0.5f) {
            signal_flipped_(actor_);
            time_flipped_ = 0.0f;
        }
    } else {
        time_flipped_ = 0.0f;
    }
}

void CarBehaviour::apply_limits() {
    const float ls = rigid_body_->linear_velocity().length_squared();
    const float ms = profile_.max_linear_velocity * profile_.max_linear_velocity;
    if(ls > ms) {
        rigid_body_->set_linear_velocity(
            rigid_body_->linear_velocity().normalized() * profile_.max_linear_velocity
        );
    }
}

void CarBehaviour::apply_stablisation(float dt) {
    /* Add a downforce if we're not grounded, but we have a wheel on the ground */
    if(grounded_wheel_count_ >= 1) {
        rigid_body_->add_acceleration_force(
            -smlt::Vec3::UP * profile_.downforce
        );
    }

    return;

    /* Mid-air stablisation */
    if(!is_grounded_) {
        float d = rigid_body_->up().dot(smlt::Vec3::POSITIVE_Y);

        /* We're not upside down yet */

        /* We use the exponent of -10.0 to 0.0 (max). This will mean
         * the force_multiplier will be between ~0.0 and 1.0 */

        float exp_range = 10.0f;
        float exp_input = (d * exp_range) - exp_range;
        float force_multiplier = std::exp(exp_input) * profile_.rollforce;

        auto torque = rigid_body_->up().cross(smlt::Vec3::POSITIVE_Y) * force_multiplier;

        rigid_body_->add_torque(torque);
    }
}

float PlayerControllerGlobal::steer() const {
    if(!enabled_) {
        return 0.0f;
    }

    float h = axis_value(h_axis_);
    if(rc()) {
        /* Gentle around the middle, all of it at the edge */
        h = smlt::clamp(h, -1.0f, 1.0f);
        return h * (0.45f + 0.55f * std::abs(h));
    }

    float v = axis_value(v_axis_);
    smlt::Vec2 dir(h, -v);
    dir.limit(1.0f);

    if(smlt::almost_equal(dir.length_squared(), 0.0f)) {
        return 0.0f;
    }

    dir.normalize();

    smlt::Vec3 f = smlt::Plane(smlt::Vec3::POSITIVE_Y, 0).project(body_->right());
    constexpr auto ae = &smlt::almost_equal<float>;

    auto c = smlt::Vec2(f.x, f.z);

    if(body_) {
        float d = dir.dot(c);
        if(ae(d, 0.0f)) {
            if(ae(std::abs(c.x), 1.0f) && ae(std::abs(dir.y), 1.0f)) {
                d = 1.0f;
            }
            if(ae(std::abs(c.y), 1.0f) && ae(std::abs(dir.x), 1.0f)) {
                d = -1.0f;
            }
        }

        /* DC99: the check above needs exact numbers, and rounding often misses it. Then a car facing exactly
         * away from where the stick points never turned: nose against a wall, it stayed there for good */
        if(std::abs(d) < 0.02f) {
            const auto forward = body_->forward();
            if(forward.x * dir.x + forward.z * dir.y < 0.0f) {
                d = d < 0.0f ? -1.0f : 1.0f;
            }
        }

        float steer = smlt::clamp(d, -1.0f, 1.0f);
        return steer;
    } else {
        return 0.0f;
    }
}
