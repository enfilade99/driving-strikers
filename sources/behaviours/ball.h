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
#include "car.h"

class GameScene;

class BallBehaviour;

class BallCollisionListener : public smlt::behaviours::CollisionListener {
public:
    BallCollisionListener(BallBehaviour* behaviour, smlt::SoundPtr sound):
        behaviour_(behaviour),
        sound_(sound) {
    }

    void on_collision_enter(const smlt::behaviours::Collision& collision) override;

private:
    BallBehaviour* behaviour_ = nullptr;
    smlt::PlayingSoundPtr playing_sound_;
    smlt::SoundPtr sound_;
};

class BallBehaviour:
    public smlt::Behaviour,
    public smlt::RefCounted<BallBehaviour> {

    friend class BallCollisionListener;
public:
    BallBehaviour(
        smlt::Debug* debug,
        smlt::behaviours::RigidBodySimulation* physics,
        GameScene* game,
        smlt::MeshPtr ball_mesh
    );

    ~BallBehaviour();

    void on_behaviour_added(smlt::Organism* controllable) override;
    void on_behaviour_removed(smlt::Organism *controllable) override;

    void update(float dt) override;

    const char* name() const override {
        return "Ball";
    }

    Team last_hit() const {
        return last_hit_team_;
    }

    smlt::behaviours::impl::DynamicBody* body() {
        return rigid_body_;
    }
private:
    smlt::Debug* debug_ = nullptr;
    smlt::behaviours::RigidBodySimulation* physics_ = nullptr;
    GameScene* game_ = nullptr;
    smlt::MeshPtr ball_mesh_;
    smlt::ActorPtr actor_;
    smlt::behaviours::impl::DynamicBody* rigid_body_ = nullptr;

    bool was_in_goal_ = false;

    BallCollisionListener listener_;
    Team last_hit_team_ = TEAM_MAX;
};
