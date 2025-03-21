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

#include "ball.h"
#include "sphere_car.h"
#include "shadow_caster.h"
#include "../scenes/game.h"
#include "physics.h"


BallBehaviour::BallBehaviour(
    smlt::Debug* debug,
    smlt::behaviours::RigidBodySimulation* physics,
    GameScene* game,
    smlt::MeshPtr ball_mesh
):
    debug_(debug),
    physics_(physics),
    game_(game),
    ball_mesh_(ball_mesh),
    listener_(this, ball_mesh_->asset_manager().find_sound("Ball")) {
}

BallBehaviour::~BallBehaviour() {

}

void BallBehaviour::on_behaviour_removed(smlt::Organism *controllable) {
    if(rigid_body_) {
        rigid_body_->unregister_collision_listener(&listener_);
    }
}

void BallBehaviour::on_behaviour_added(smlt::Organism* controllable) {
    actor_ = dynamic_cast<smlt::Actor*>(controllable);
    actor_->set_mesh(ball_mesh_);

    const float mass = 0.8f;
    const float diameter = ball_mesh_->aabb().max_dimension();

    auto material = smlt::behaviours::PhysicsMaterial();
    material.bounciness = 0.5f;
    material.friction = 0.6f;
    material.density = mass / diameter;

    if(game_->config->type == GAME_TYPE_ONLINE_CLIENT || game_->config->type == GAME_TYPE_NETWORK_CLIENT) {
        rigid_body_ = actor_->new_behaviour<smlt::behaviours::KinematicBody>(physics_);
    } else {
        rigid_body_ = actor_->new_behaviour<smlt::behaviours::RigidBody>(physics_);
        rigid_body_->add_sphere_collider(diameter, material, BALL_KIND);
        rigid_body_->register_collision_listener(&listener_);
    }

    auto shadow_tex = actor_->stage->assets->find_texture("BallShadow");
    assert(shadow_tex);

    actor_->new_behaviour<ShadowCaster>(physics_, SHADOW_MODE_SIMPLE, shadow_tex, 0.0f, diameter, diameter);
}

void BallBehaviour::update(float dt) {
    auto pos = actor_->absolute_position();
    auto in_team_a_goal = game_->team(TEAM_A)->goal_bounds.contains_point(pos);
    auto in_team_b_goal = game_->team(TEAM_B)->goal_bounds.contains_point(pos);

    if(!was_in_goal_) {
        if(in_team_a_goal) {
            game_->score_team_b();
        } else if(in_team_b_goal) {
            game_->score_team_a();
        }
    }

    was_in_goal_ = (in_team_a_goal || in_team_b_goal);
}


void BallCollisionListener::on_collision_enter(const smlt::behaviours::Collision &collision) {
    auto is_car = collision.other_stage_node && collision.other_stage_node->data->exists("car");
    if(is_car) {
        if(!playing_sound_ || !playing_sound_->is_playing()) {
            auto actor = dynamic_cast<smlt::Actor*>(collision.other_stage_node);
            if(actor) {
                playing_sound_ = actor->play_sound(sound_, smlt::AUDIO_REPEAT_NONE, smlt::DISTANCE_MODEL_POSITIONAL);
                playing_sound_->set_reference_distance(150.0f);
                playing_sound_->set_gain(0.5f);
            }
        }

        /* We add an additional impulse to the ball */
        auto car_node = collision.other_stage_node->data->get<smlt::ActorPtr>("car");
        auto car = car_node->behaviour<SphereCarBehaviour>();
        auto f = car->box_body()->forward();
        auto v = collision.this_body->position() - car->sphere_body()->position();
        auto n = v;
        n.z *= 0.35f;
        n = (n - 0.35f * n.dot(f) * f).normalized();

        smlt::behaviours::impl::DynamicBody* this_body = dynamic_cast<smlt::behaviours::impl::DynamicBody*>(collision.this_body);
        this_body->add_acceleration_force(n * v.length() * 0.75f);

        /* Update MatchStats! */
        auto team = car->team();
        behaviour_->last_hit_team_ = team;

        auto t = behaviour_->game_->team(team);

        bool in_opposing_half = (
            ((t->direction.x > 0) && this_body->position().x > 0) ||
            ((t->direction.x < 0) && this_body->position().x < 0));

        auto goal_dir = (t->target_goal_bounds.centre() - this_body->position()).normalized();
        float goal_dot = n.dot(goal_dir);

        /* If the direction was broadly in the same direction that the
         * team is shooting, and we're in the opposing half, then it's a shot. */
        if(in_opposing_half && goal_dot > 0.75f) {
            t->stats.shots++;

            if(goal_dot > 0.9f) {
                t->stats.shots_on_target++;
            }
        }
    }
}
