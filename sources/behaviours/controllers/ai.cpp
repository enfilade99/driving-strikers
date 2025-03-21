#include "../../scenes/game.h"
#include "ai.h"
#include "../sphere_car.h"

#define AI_DEBUG 0

struct AISettings {
    float max_time_between_thinking;
    float top_speed_estimate;
    float intersection_point_fuzz;
};

const static AISettings AI_SETTINGS [] = {
    {2.0f, 50.0f, 6.0f},  // Beginner
    {1.5f, 40.0f, 3.0f}, // Average
    {0.75f, 30.0f, 1.0f} // Expert
};


static smlt::Degrees angle_between(const smlt::Vec3& from, const smlt::Vec3& to) {
    float denominator = smlt::fast_sqrt(from.length_squared() * to.length_squared());
    if (denominator < smlt::EPSILON) {
        return smlt::Degrees();
    }

    float dot = smlt::clamp(smlt::fast_divide(from.dot(to), denominator), -1.0f, 1.0f);
    return smlt::Radians((float)std::acos(dot));
}

AIController::AIController(GameScene* game, smlt::ActorPtr car, smlt::ActorPtr ball, Strategy strategy, smlt::AABB &target_goal, int difficulty):
    game_(game),
    car_(car),
    ball_(ball),
    strategy_(strategy),
    target_goal_(target_goal),
    difficulty_(difficulty) {

    car_behaviour_ = car_->behaviour<SphereCarBehaviour>();
    ball_behaviour_ = ball_->behaviour<smlt::behaviours::RigidBody>();

    update_connection_ = smlt::get_app()->signal_update().connect(
        std::bind(&AIController::update, this, std::placeholders::_1)
    );

#if AI_DEBUG
    car_->stage->enable_debug();
#endif
}

AIController::~AIController() {
    if(update_connection_) {
        update_connection_.disconnect();
    }
}

float AIController::reverse() const {
    if(acc_ < 0.0f) {
        return std::abs(acc_);
    }

    return 0.0f;
}

const AISettings* AIController::settings() const {
    int d = difficulty_;
    d = std::min(d, 2);
    d = std::max(d, 0);
    return &AI_SETTINGS[d];
}

float AIController::acceleration() const {
    if(!enabled_) {
        return 0.0f;
    }

    if(acc_ > 0.0f) {
        return acc_;
    }

    return 0.0f;
}

float AIController::steer() const {
    if(!enabled_) {
        return 0.0f;
    }

    return steer_;
}

float AIController::jump() const {
    if(!enabled_) {
        return 0.0f;
    }

    // AI cars never jump, until we can figure out why they keep
    // flying into the air!
    return 0.0f;


//    /* OK the rules for jumping are thus:
//     *
//     * - Are we going to intercept the ball on the 2D plane?
//     * - Is the ball center above us?
//     */

//    const float JUMP_RANGE = 35.0f;
//    const float JUMP_RANGE_SQR = (JUMP_RANGE * JUMP_RANGE);
//    const float JUMP_SCALE = 1.0f / 50.0f;

//    if(expected_intersection_) {
//        auto ball_pos = ball_->absolute_position();

//        if((ball_pos.y - ball_->aabb().height()) > car_->absolute_position().y + 5.0f) {
//            float dist = expected_intersection_dir_.length_squared();
//            if(dist <= JUMP_RANGE_SQR) {
//                float height_diff = ball_pos.y - car_->absolute_position().y;
//                return (height_diff * JUMP_SCALE) > 0.1f ? 1.0f : 0.0f;
//            }
//        }
//    }

//    return 0.0f;
}

float AIController::boost() const {
    if(!enabled_) {
        return 0.0f;
    }

    /* We boost if we're trying to get to the ball, and it's suitably far away */
    if(expected_intersection_) {
        const float BOOST_RANGE = 50.0f;
        const float BOOST_RANGE_SQR = (BOOST_RANGE * BOOST_RANGE);
        if(expected_intersection_dir_.length_squared() > BOOST_RANGE_SQR) {
            return 1.0f;
        }
    }

    return 0.0f;
}

void AIController::update(float dt) {
    if(!enabled_) {
        return;
    }

    /* AI has two modes, attack and defense.
     * - Attack. Tries to get behind the ball, with the target
     * being either the goal, or another attacking player depending
     * on distance to the target goal. If the ball is in the own half
     * will position somewhere north/south on the opposite teams
     * side to maximise the chances of scoring if the ball comes back.
     * - Defense. Tries to get between the ball and the goal in their
     * own half, and hit the ball to the opposite end, or to another
     * player that is closer to the opposite end. */

    smlt::Vec3 desired_direction;

    if(strategy_ == STRATEGY_ATTACK) {
        desired_direction = update_attack(dt);
    } else if(strategy_ == STRATEGY_DEFENSE) {
        desired_direction = update_defense(dt);
    }

    /* Emergency unsticking code */
    if(reverse_timer_ > 0.0f) {
        reverse_timer_ -= dt;
        acc_ = -1.0f;
        steer_ = reverse_dir_;
        return;
    } else {
        reverse_dir_ = 0.0f;
        reverse_timer_ = 0.0f;
    }

    if(smlt::almost_equal(desired_direction.length(), 0.0f)) {
        acc_ = 0.0f;
        steer_ = 0.0f;
    } else {
        auto ndir = desired_direction.normalized();
        steer_ = car_->right().dot(ndir);

        acc_ = smlt::clamp((car_->forward().dot(ndir) + 1.0f) * 0.5f, 0.1f, 1.0f);

        if(expected_intersection_) {
            /* Slow down if we know where we're going */
            float d = (current_target_point_ - car_->absolute_position()).length();
            if(d > 0.0f) {
                const float SLOW_RADIUS = 1.0f / 20.0f;
                acc_ *= smlt::clamp(d * SLOW_RADIUS, 0.0f, 1.0f);
            }
        }

        assert(!std::isnan(steer_));
    }
}

smlt::Vec3 AIController::update_attack(float dt) {
    static smlt::RandomGenerator rgen(time(NULL));

    time_till_next_position_rethink_ = std::max(time_till_next_position_rethink_ - dt, 0.0f);

    struct Line {
        smlt::Vec3 p0;
        smlt::Vec3 p1;
    };

    /* Are we stuck? If so, initiate unsticking! */
    if(!car_behaviour_) {
        car_behaviour_ = car_->behaviour<SphereCarBehaviour>();
    }

    auto body = car_behaviour_;
    if(body && body->speed() < 5.0f) {
        low_velocity_timer_ += dt;

        /* Stuck for a second? Then reverse! */
        if(low_velocity_timer_ > 1.0f) {
            reverse_dir_ = rgen.int_in_range(-0.5, 0.5);
            reverse_timer_ = 1.0f;
            low_velocity_timer_ = 0.0f;
            return smlt::Vec3();
        }
    } else {
        low_velocity_timer_ = 0.0f;
    }

    auto b = ball_behaviour_;
    auto ball_pos = ball_->absolute_position();

    auto calc_intersection_point = [=](const smlt::Vec3& bp, const smlt::Vec3 bv, const smlt::Vec3& cp, float cspeed) -> smlt::optional<smlt::Vec3> {
        float car_speed = settings()->top_speed_estimate;

        auto relative_position = cp - bp;
        smlt::Radians theta = angle_between(relative_position, bv);

        float a = bv.length_squared() - (car_speed * car_speed);
        float b = -2.0f * std::cos(theta.value) * relative_position.length() * bv.length();
        float c = relative_position.length_squared();

        assert(!std::isnan(a));
        assert(!std::isnan(b));
        assert(!std::isnan(c));

        float t;
        if(std::abs(a) < smlt::EPSILON) {
            assert(b != 0.0f);
            t = -c / (2.0f * b);
            assert(!std::isnan(t));
        } else {
            float b2 = b * b;
            float ac4 = 4.0f * a * c;
            float x = b2 - ac4;
            if(x >= 0.0f) {
                float delta = smlt::fast_sqrt(x);
                assert(a != 0.0f);

                t = -(b + delta) / (2.0f * a);
                assert(!std::isnan(t));
            } else {
                return smlt::optional<smlt::Vec3>();
            }
        }

        return smlt::optional<smlt::Vec3>(
            bp + (bv * t)
        );
    };

#if AI_DEBUG
    auto debug = car_->stage->debug.get();

    debug->draw_line(ball_path.p0, ball_path.p1, smlt::Colour::BLUE, 0.1f, false);
#endif

    auto find_wingman = [=]() -> smlt::ActorPtr {
        Team our_team = TEAM_INVALID;

        /* Find our team. FIXME: needlessly slow */
        for(int i = 0; i < 4; ++i) {
            auto& cfg = game_->config->car_configs[i];
            auto& car = game_->car(i);
            if(car && car == car_) {
                our_team = cfg.team;
                break;
            }
        }

        /* Find our wingman (if any) */
        for(int i = 0; i < 4; ++i) {
            auto& cfg = game_->config->car_configs[i];
            auto& car = game_->car(i);
            if(car && (car != car_) && (cfg.team == our_team)) {
                return car;
            }
        }

        return smlt::ActorPtr();
    };

    /* We chase the ball if it's between us, and the opposition's goal */

    auto wingman = find_wingman();

    auto ball_x = ball_->absolute_position().x;
    auto car_x = car_->absolute_position().x;

    bool chase_ball = (
        (((target_goal_.centre().x < ball_x) && (ball_x < car_x)) ||
        (((target_goal_.centre().x > ball_x) && (ball_x > car_x))))
    );

    /* But we don't chase the ball if our team-mate can get there first */
    if(wingman) {
        auto their_dist = (wingman->absolute_position() - ball_->absolute_position()).length_squared();
        auto our_dist = (car_->absolute_position() - ball_->absolute_position()).length_squared();
        chase_ball = chase_ball && (our_dist < their_dist);
    }

    if(chase_ball) {
        // We can attack, the ball is travelling between us, and the target goal
        /* We can intercept. Car speed is actually about 45, but we allow for slower turning etc. */
        const float max_speed = settings()->top_speed_estimate;

        expected_intersection_ = calc_intersection_point(
            ball_->absolute_position(), b->linear_velocity(),
            car_->absolute_position(), max_speed
        );

        /* Add a little randomness to our intersection point to make things
             * a little bit less exact */
        const float fuzz = settings()->intersection_point_fuzz;
        float rx = rgen.float_in_range(-fuzz, fuzz);
        float rz = rgen.float_in_range(-fuzz, fuzz);

        if(expected_intersection_) {
            current_target_point_ = expected_intersection_.value();

#if AI_DEBUG
            smlt::Colour colours [] = {
                smlt::Colour::TURQUOISE,
                smlt::Colour::GREEN,
                smlt::Colour::RED,
                smlt::Colour::YELLOW,
                smlt::Colour::PURPLE
            };

            debug->set_point_size(3.0f);
            debug->draw_point(current_target_point_, colours[(uintptr_t)((smlt::Actor*) car_) % 5], 0.1f, false);
#endif

            current_target_point_ += smlt::Vec3(rx, 0, rz);

            auto ret = expected_intersection_dir_ = (current_target_point_ - car_->absolute_position());
            ret.y = 0.0f;
            ret.normalize();

            assert(!std::isnan(ret.x));
            return ret;
        } else {
            current_target_point_ = ball_pos;
            current_target_point_ += smlt::Vec3(rx, 0, rz);

            expected_intersection_dir_ = (current_target_point_ - car_->absolute_position());
            auto ret = expected_intersection_dir_;
            ret.y = 0.0f;
            ret.normalize();
            return ret;
        }

    } else {
        expected_intersection_ = smlt::optional<smlt::Vec3>();

        /* Find a place between the ball, and our own goal */

        if(time_till_next_position_rethink_ <= 0.0f) {
            // FIXME: Hackily flip the target goal across the X axis
            auto our_goal = target_goal_;

            auto min = our_goal.min();
            auto max = our_goal.max();

            min.x *= -1.0f;
            max.x *= -1.0f;
            our_goal.set_min_max(min, max);

            /* By default, we allow cars to enter the goal slightly */
            auto goal_front = our_goal.centre();
            if(difficulty_ < 1) {
                /* In beginner mode though, we don't do that because it blocks the goal too much */
                goal_front += ((ball_pos.x < our_goal.centre().x) ? smlt::Vec3(-our_goal.width() / 2, 0, 0) : smlt::Vec3(our_goal.width() / 2, 0, 0));
            }

            smlt::RandomGenerator rgen(time(NULL));
            smlt::Vec3 new_pos = ball_pos + ((goal_front - ball_pos) * rgen.float_in_range(0.25f, 0.8f));
            current_target_ = new_pos;
            time_till_next_position_rethink_ = rgen.float_in_range(
                settings()->max_time_between_thinking - 0.5f,
                settings()->max_time_between_thinking
            );
        }

        auto ret = (current_target_ - car_->absolute_position());
        ret.y = 0.0f;
        ret.normalize();
        assert(!std::isnan(ret.x));
        return ret;
    }

    return smlt::Vec3();
}

smlt::Vec3 AIController::update_defense(float dt) {
    return smlt::Vec3::LEFT;
}
