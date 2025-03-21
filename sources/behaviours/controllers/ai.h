#pragma once

#include <simulant/simulant.h>

#include "../car.h"

class SphereCarBehaviour;
class GameScene;

struct AISettings;

class AIController : public CarController {

public:
    AIController(GameScene* game,
        smlt::ActorPtr car, smlt::ActorPtr ball,
        Strategy strategy, smlt::AABB& target_goal
    , int difficulty);

    ~AIController();

    float acceleration() const override;
    float steer() const override;
    float jump() const override;
    float boost() const override;
    float reverse() const override;

    const AISettings* settings() const;

private:
    GameScene* game_ = nullptr;
    smlt::ActorPtr car_;
    SphereCarBehaviour* car_behaviour_ = nullptr;
    smlt::ActorPtr ball_;
    smlt::behaviours::RigidBody* ball_behaviour_ = nullptr;

    smlt::sig::Connection update_connection_;

    void update(float dt);
    smlt::Vec3 update_attack(float dt);
    smlt::Vec3 update_defense(float dt);

    Strategy strategy_;
    smlt::AABB target_goal_;

    smlt::Vec3 current_target_point_;

    smlt::optional<smlt::Vec3> expected_intersection_;

    /* Only relevant if expected_intersection_ is truthy */
    smlt::Vec3 expected_intersection_dir_;

    float steer_ = 0.0f;
    float acc_ = 0.0f;

    float time_till_next_position_rethink_ = 0.0f;
    smlt::Vec3 current_target_;

    /* if this is greater than zero, then we're reversing and turning to unstick
     * ourselves */
    float reverse_timer_ = 0.0f;
    float reverse_dir_ = 0.0f;  /* Should be -1.0f or +1.0f */
    float low_velocity_timer_ = 0.0f; /* How long have we not been moving? */

    int difficulty_ = 0;
};
