#include <cstdlib>
#include "../dc99_debug.h"
#include "../options.h"
// DC99: prediction for online players.
//
// Without this, pressing left travels to the server, the car turns there, and the result travels back: an
// eighth of a second on broadband. Here the player's own car runs through the normal physics on their own
// console straight away. The ball and the other cars are simulated too, so everything is shown "now".
//
// The server still decides everything. Each snapshot says where things were at a server tick. We remember
// where we had them at that same moment, and the difference, brought forward to now, is worked in over the
// next tenth of a second or so.
#include "../behaviours/ball.h"
#include "../behaviours/sphere_car.h"
#include "game.h"

typedef netmsg::SnapshotMessage Snap;

static float wrap_angle(float a) {
    while(a > smlt::PI) a -= 2.0f * smlt::PI;
    while(a < -smlt::PI) a += 2.0f * smlt::PI;
    return a;
}

static smlt::Vec3 at_most(const smlt::Vec3& v, float max) {
    float l = v.length();
    return l > max ? v * (max / l) : v;
}

smlt::behaviours::impl::DynamicBody* GameScene::predicted_body(int i) const {
    return i ? cars_[i - 1]->behaviour<SphereCarBehaviour>()->sphere_body() : ball_->behaviour<BallBehaviour>()->body();
}

/* What our own car's controller reads: the same values, rounded the same way, as the server gets */
void GameScene::update_own_input(float dt) {
    auto axis = [&](const char* name) {
        return float(int8_t(smlt::clamp(input->axis_value(name) * 127.0f, -127.0f, 127.0f))) / 127.0f;
    };
    my_input_.ltrigger = axis("Controller0_LTrigger");
    my_input_.rtrigger = axis("Controller0_RTrigger");
    my_input_.x = axis("Controller0_Horizontal");
    my_input_.y = axis("Controller0_Vertical");
    my_input_.boost = axis("Controller0_Boost");
    my_input_.rc = get_options()->rc;

    /* "Pressed" lasts a single frame, so this has to be watched every frame, not only when we send */
    bool jump = input->axis_was_pressed("Controller0_Jump");

    if(dc99_driving()) {
        dc99_drive(dc99_drive_time, my_input_.x, my_input_.y, my_input_.boost);
        jump = false;
    }
#ifdef DC99_SERVER
    else {   /* The test player (dc99_server.cpp --dc99-join): goes for the ball, jumps and boosts now and then */
        static smlt::RandomGenerator rng;
        auto to_ball = ball_->absolute_position() - cars_[my_car_]->absolute_position();
        smlt::Vec2 dir(to_ball.x, to_ball.z);
        dir.normalize();
        my_input_.x = float(int8_t(dir.x * 127.0f)) / 127.0f;
        my_input_.y = float(int8_t(-dir.y * 127.0f)) / 127.0f;
        my_input_.boost = (tick_ % 400) < 60 ? 1.0f : 0.0f;
        static const bool rc = getenv("DC99_RC") != nullptr;
        if((my_input_.rc = rc)) {
            const auto right = cars_[my_car_]->right();
            const float side = right.x * dir.x + right.z * dir.y;
            const auto ahead = cars_[my_car_]->forward();
            my_input_.x = ahead.x * dir.x + ahead.z * dir.y < 0.0f ? (side < 0.0f ? -1.0f : 1.0f) : smlt::clamp(side * 2.0f, -1.0f, 1.0f);
            my_input_.y = 0.0f;
            my_input_.ltrigger = (tick_ % 300) < 40 ? 1.0f : 0.0f;
            my_input_.rtrigger = 1.0f - my_input_.ltrigger;
        }
        jump = rng.int_in_range(0, 150) == 1;
        static int again = 0;
        if(again && !--again) jump = true;
        else if(jump && rng.int_in_range(0, 1)) again = 18;
    }
#endif

    if(jump) {
        ++jumps_pressed_;
        my_input_.jump = 1.0f;
        my_input_.jump_time = 0.1f;
    } else if(my_input_.jump_time > 0.0f && (my_input_.jump_time -= dt) <= 0.0f) {
        my_input_.jump = 0.0f;
    }
}

void GameScene::fixed_update(float dt) {
    if(dc99_driving() && ball_) {
        dc99_drive_time = status_ == GAME_STATUS_PLAYING && !game_halted_ ? dc99_drive_time + dt : -dt;
        const int me = is_client() ? my_car_ : 0;
        int n = is_client() || !config->dedicated ? 1 : config->car_count;
        for(int i = me; i < me + n; ++i) {
            if((tick_ % 2) || !cars_[i] || (is_client() && !predicting_)) continue;
            auto b = predicted_body(i + 1);
            auto v = b->linear_velocity(); auto p = b->position();
            printf("DC99DRV %d %d %.2f x %.1f z %.1f y %.1f v %.1f yaw %.2f todo %.2f %.1f\n", i, int(tick_), dc99_drive_time, p.x, p.z, p.y, v.length(),
                   Snap::yaw_of(cars_[i]->behaviour<SphereCarBehaviour>()->box_body()->rotation()),
                   predicted_[i + 1].todo_p.length(), predicted_[i + 1].todo_v.length());
        }
    }
#ifndef __DREAMCAST__
    {   /* DC99_BOUNDS=1: how far out does anything ever get? For stress tests of the server */
        static const bool on = getenv("DC99_BOUNDS") != nullptr;
        static float most[4] = {0, 0, 0, 0}; static int n = 0;
        if(on && !is_client() && ball_) {
            for(int i = 0; i <= int(config->car_count); ++i) {
                if((i && !cars_[i - 1])) continue;
                auto b = predicted_body(i);
                if(!b) continue;
                const auto q = b->position();
                if(!(std::abs(q.x) < 1e6f) || !(std::abs(q.y) < 1e6f) || !(std::abs(q.z) < 1e6f)) printf("DC99 BOUNDS broken number, thing %d\n", i);
                most[0] = std::max(most[0], std::abs(q.x)); most[1] = std::max(most[1], q.y);
                most[2] = std::max(most[2], std::abs(q.z)); most[3] = std::min(most[3], q.y);
            }
            if(++n % 1800 == 0) printf("DC99 BOUNDS x %.0f z %.0f high %.0f low %.1f\n", most[0], most[2], most[1], most[3]);
        }
    }
#endif
    if(is_client() && ball_) predict_step(dt);
#ifndef __DREAMCAST__
    if(is_client() && ball_ && predicting_ && getenv("DC99_SMOOTH")) {
        /* How do the other cars look? Shifts nobody drove, and hops by cars that are on the ground for the server */
        static float slid = 0, hop = 0, jolt = 0; static int hops = 0, n = 0; static bool up[8] = {};
        static smlt::Vec3 was[8], vel_was[8];
        for(int i = 1; i <= int(config->car_count); ++i) {
            if(!cars_[i - 1] || i - 1 == my_car_) continue;
            auto b = predicted_body(i);
            const auto pos = b->position(); const auto v = b->linear_velocity();
            const auto shown = (pos - was[i]) * (1.0f / dt);
            const float d = (pos - was[i]).length();
            if(d < 6.0f) {
                slid += ((shown - v) * dt).length();
                jolt += (shown - vel_was[i]).length();
            }
            vel_was[i] = shown; was[i] = pos;
            const float base = std::min(last_seen_.cars[i - 1].position.y, 4.3f);
            const bool down = last_seen_.cars[i - 1].position.y < 4.35f && server_down_[i] > 6;
            const float h = down ? pos.y - base : 0.0f;
            hop = std::max(hop, h);
            if(h > 0.25f && !up[i]) { ++hops; up[i] = true; } else if(h < 0.1f) up[i] = false;
        }
        static float bj = 0, bback = 0; static int bnow = 0; static smlt::Vec3 bw, bv;
        {   /* the ball: sudden changes, and moving against its own way */
            const auto pos = predicted_body(0)->position();
            const auto v = (pos - bw) * (1.0f / dt);
            if((pos - bw).length() < 12.0f) { bj += (v - bv).length(); if(v.dot(bv) < 0.0f) bback += (pos - bw).length(); }
            bv = v; bw = pos; bnow += ball_now_;
        }
        if(++n == 60) {
            if(!other_errs_) other_errs_ = 1;
            printf("DC99SMOOTH slid %.1f jolt %.0f hops %d highest %.2f guess %.2f %.1f\n", slid / 3, jolt / 3, hops, hop,
                   other_err_[0] / other_errs_, other_err_[1] / other_errs_ * 57.3f);
            other_err_[0] = other_err_[1] = 0; other_errs_ = 0;
            printf("DC99BALL jolt %.0f back %.1f now %d%%\n", bj, bback, bnow * 100 / 60); bj = bback = 0; bnow = 0;
            slid = hop = jolt = 0; hops = n = 0;
        }
    }
#endif
    ++tick_;
}

static int guess_mode() {
#ifndef __DREAMCAST__
    static const char* const test = getenv("DC99_GUESS");
    if(test) return atoi(test);
#endif
    return get_options()->online_guess;
}

bool GameScene::guessed(int i) const {
    const int mode = guess_mode();
    if(mode == 0) return true;
    return mode == 1 && (i == my_car_ + 1 || (i == 0 && ball_now_));
}

/* Only our own car is guessed: it is shown "now", everything else a little in the past, as it really was. We
 * can't hit a ball that's in the past, so it moves up to now when we're about to reach it, and eases back later */
void GameScene::choose_ball_time(float dt) {
    if(guess_mode() != 1 || !predicting_ || !cars_[my_car_]) { ball_now_ = false; ball_touch_ = 0.0f; return; }

    auto ball = predicted_body(0), car = predicted_body(my_car_ + 1);
    const auto to = ball->position() - car->position();
    const float dist = to.length();
    const float closing = dist > 0.1f ? (car->linear_velocity() - ball->linear_velocity()).dot(to) / dist : 0.0f;
    const float ahead = 0.5f + lead_ms_ * 0.001f;

    if(dist - std::max(0.0f, closing) * ahead < 14.0f) ball_touch_ = 0.35f;
    else ball_touch_ = std::max(0.0f, ball_touch_ - dt);

    const bool now = ball_touch_ > 0.0f;
    if(now && !ball_now_) {
        ball_now_ = true;
        snap_to(0, ball->position(), ball->linear_velocity(), 0.0f);    /* carry on from here, corrections do the rest */
    } else if(!now && ball_now_) {
        ball_now_ = false;
        ball_carry_ = smlt::Vec3(1e9f, 0, 0);                           /* apply_snapshot works out how far off it is */
    }
}

/* Once per physics step: work in part of the outstanding corrections, then remember where things are */
void GameScene::predict_step(float dt) {
    /* Smooth hides jitter better, direct follows the server more closely. Changed with Y while paused */
    static const float SPEEDS[] = {5.0f, 9.0f, 16.0f};
    float speed = SPEEDS[get_options()->online_feel];
#ifndef __DREAMCAST__
    static const char* const test = getenv("DC99_FEEL");
    if(test) speed = atof(test);
#endif
    const float all_part = std::min(1.0f, dt * speed);

    for(int i = 0; i <= int(config->car_count); ++i) {
        if(i && !cars_[i - 1]) continue;
        auto& p = predicted_[i];
        auto body = predicted_body(i);
        if(!body) continue;
        const float part = i == 0 && guess_mode() == 1 ? all_part * 0.35f : all_part;    /* catching up, not jumping */

        const bool guess = predicting_ && guessed(i);
        if(guess) {
            if(dc99_driving() && i == my_car_ + 1) {   /* how hard is our own car being pushed about? */
                static float sum_p = 0, sum_v = 0, sum_a = 0, most_v = 0, most_a = 0; static int n = 0;
                const float a = std::abs(p.todo_yaw * part), v = (p.todo_v * part).length();
                sum_p += (p.todo_p * part).length(); sum_v += v; sum_a += a;
                most_v = std::max(most_v, v); most_a = std::max(most_a, a);
                if(++n == 60) {
                    printf("DC99COR pos %.2f speed %.2f turn %.1f most %.2f %.2f\n", sum_p, sum_v, sum_a * 57.3f, most_v, most_a * 57.3f);
                    sum_p = sum_v = sum_a = most_v = most_a = 0; n = 0;
                }
            }
            if(i == my_car_ + 1) pushed_ += (p.todo_v * part).length();
            const auto dp = p.todo_p * part;
            const auto dv = p.todo_v * part;
            if(dp.length_squared() > 0.000001f) {
                body->move_to(body->position() + dp);
                p.fix_p += dp;
                p.todo_p -= dp;
            }
            if(dv.length_squared() > 0.0001f) {
                body->set_linear_velocity(body->linear_velocity() + dv);
                p.fix_v += dv;
                p.todo_v -= dv;
            }
            p.fix_s += p.fix_v * dt;
        }

        auto& past = p.past[tick_ % Predicted::PAST];
        past.raw = body->position() - p.fix_p;
        past.fix_v = p.fix_v;
        past.fix_s = p.fix_s;

        if(i) {
            auto box = cars_[i - 1]->behaviour<SphereCarBehaviour>()->box_body();
            float yaw = Snap::yaw_of(box->rotation());
            if(guess) {
                const float turn = p.todo_yaw * part + p.yaw_rate * dt;
                p.todo_yaw -= p.todo_yaw * part;
                p.fix_yaw += turn;
                p.yaw_rate -= p.yaw_rate * std::min(1.0f, p.yaw_fade * dt);
                yaw = wrap_angle(yaw + turn);
                if(turn != 0.0f) box->rotate_to(Snap::from_yaw(yaw));
            }
            past.yaw = yaw;
            past.fix_yaw = p.fix_yaw;
        }
    }
}

/* Too far out, or teleported: no use sliding there */
void GameScene::snap_to(int i, const smlt::Vec3& pos, const smlt::Vec3& vel, float yaw) {
    auto& p = predicted_[i];
    auto body = predicted_body(i);
    body->move_to(pos);
    body->set_linear_velocity(vel);
    if(i) cars_[i - 1]->behaviour<SphereCarBehaviour>()->box_body()->rotate_to(Snap::from_yaw(yaw));

    p.fix_p = p.fix_v = p.fix_s = p.todo_p = p.todo_v = smlt::Vec3();
    p.fix_yaw = p.todo_yaw = p.yaw_rate = 0.0f;

    /* Rewrite the past as if we had been right all along */
    for(int n = 0; n < Predicted::PAST; ++n) {
        auto& past = p.past[uint16_t(tick_ - 1 - n) % Predicted::PAST];
        past.raw = pos - vel * (float(n) / 60.0f);
        past.fix_v = past.fix_s = smlt::Vec3();
        past.yaw = yaw;
        past.fix_yaw = 0.0f;
    }
}

void GameScene::reconcile(const netmsg::SnapshotMessage& msg) {
    const Snap last = last_seen_;
    const int step = int16_t(msg.tick - last.tick);
    if(have_last_seen_ && step <= 0) return;      /* arrived out of order */
    const bool have_last = have_last_seen_ && step < 30;
    last_seen_ = msg;
    have_last_seen_ = true;

    if(!msg.input_ack || msg.ack_age > 60 || uint16_t(client_input_counter_ - msg.input_ack) >= INPUT_HISTORY) {
        return;   /* the server hasn't heard from us lately, nothing to line up with */
    }

    /* Our clock against the server's. Single packets jitter, so this moves slowly */
    const uint16_t ours = input_sent_tick_[msg.input_ack % INPUT_HISTORY] + msg.ack_age;
    const float sample = int16_t(ours - msg.tick);
    if(!synced_ || std::abs(sample - tick_offset_) > 8.0f) {
        tick_offset_ = sample;
        synced_ = true;
    } else {
        tick_offset_ += (sample - tick_offset_) * 0.08f;
    }

    /* How long ago, for us, was the moment this snapshot shows? */
    const float ago = std::max(0.0f, float(int16_t(uint16_t(tick_ - 1) - msg.tick)) - tick_offset_);
    if(!have_last || ago + step > Predicted::PAST - 3) return;

    const float lead = ago / 60.0f;
    lead_ms_ = lead * 1000.0f;

    const float step_time = step / 60.0f;

    auto past_at = [&](const Predicted& p, float ticks_ago) {
        const int n = int(ticks_ago);
        const float f = ticks_ago - n;
        const auto& a = p.past[uint16_t(tick_ - 1 - n) % Predicted::PAST];
        const auto& b = p.past[uint16_t(tick_ - 2 - n) % Predicted::PAST];
        Predicted::Past r;
        r.raw = a.raw + (b.raw - a.raw) * f;
        r.fix_v = a.fix_v + (b.fix_v - a.fix_v) * f;
        r.fix_s = a.fix_s + (b.fix_s - a.fix_s) * f;
        r.yaw = a.yaw + wrap_angle(b.yaw - a.yaw) * f;
        r.fix_yaw = a.fix_yaw + (b.fix_yaw - a.fix_yaw) * f;
        return r;
    };

    const bool starting = !predicting_;
    predicting_ = true;

    for(int i = 1; i <= int(config->car_count); ++i) {
        server_down_[i] = msg.cars[i - 1].position.y < 4.35f ? std::min(100, server_down_[i] + 1) : 0;
    }

    for(int i = 0; i <= int(config->car_count); ++i) {
        if((i && !cars_[i - 1]) || !guessed(i)) continue;      /* shown as it was, by apply_snapshot */
        auto& p = predicted_[i];
        const auto& now = i ? msg.cars[i - 1] : msg.ball;
        const auto& before = i ? last.cars[i - 1] : last.ball;
        const bool hidden = now.state & Snap::OBJECT_STATE_TELEPORTING;
        const bool was_hidden = before.state & Snap::OBJECT_STATE_TELEPORTING;
        const bool mine = (i - 1 == my_car_);

        /* On show? */
        auto actor = i ? cars_[i - 1] : ball_;
        actor->set_visible(!hidden);
        if(i) {
            if(actor->data->exists("Marker")) actor->data->get<smlt::ActorPtr>("Marker")->set_visible(!hidden);
            if(!mine) {
                cars_[i - 1]->behaviour<SphereCarBehaviour>()->boost_trail()->set_emitters_active(
                    now.state & Snap::OBJECT_STATE_BOOSTING);
            }
        }

        const float yaw = i ? Snap::yaw_of(now.rotation) : 0.0f;
        auto speed = (now.position - before.position) * (1.0f / step_time);
        const bool jumped = hidden || was_hidden || speed.length_squared() > 400.0f * 400.0f;
        if(jumped) speed = smlt::Vec3();

        const auto then = past_at(p, ago);
        const auto then_before = past_at(p, ago + step);

        /* How wrong were we at that moment, not counting what we have already put right since? */
        const auto off = now.position - (then.raw + p.fix_p);
        const auto off_speed = speed - (then.raw - then_before.raw) * (1.0f / step_time);

        if(starting || jumped || off.length_squared() > (i ? 30.0f * 30.0f : 50.0f * 50.0f)) {
            snap_to(i, now.position + speed * lead, speed, yaw);
            continue;
        }

        /* ...and what does that make it now? Changes of speed made since then have moved it already */
        const auto moved_since = (p.fix_s - then.fix_s) - then.fix_v * lead;
        p.todo_p = off + at_most(off_speed * lead, 12.0f) - moved_since;
        p.todo_v = (off_speed - (p.fix_v - then.fix_v)) * 0.7f;
        p.worst_error = std::max(p.worst_error, off.length());

        /* Up and down needs its own rules: the ground. Bringing a fall or a landing forward by the whole delay
         * put cars under the pitch, and the physics threw them out again: by modem they hopped about */
        if(i) {
            static const float GRAVITY = 50.0f;
            const float rest = cars_[i - 1]->behaviour<SphereCarBehaviour>()->sphere_radius();
            auto body = predicted_body(i);
            const float cur = body->position().y;
            const bool down_there = now.position.y < rest + 0.15f;
            const bool down_here = cur < rest + 0.15f;
            if(mine) {
                if(down_there && (down_here || then.raw.y + p.fix_p.y < rest + 0.15f)) {
                    p.todo_p.y = p.todo_v.y = 0.0f;
                }
            } else {
                /* Where is it on its way through the air now? */
                const bool falls = !down_there && (speed.y - p.last_up) / step_time < -0.5f * GRAVITY;
                const float g = falls ? GRAVITY : 0.0f;
                const float up = down_there ? 0.0f : speed.y - 0.5f * g * step_time;
                const float height = now.position.y + (up - 0.5f * g * lead) * lead;
                if(down_there || height <= rest) {
                    p.todo_p.y = down_here ? 0.0f : rest - cur;
                    p.todo_v.y = 0.0f;                                  /* gravity does the rest */
                } else {
                    p.todo_p.y = height - cur;
                    p.todo_v.y = up - g * lead - body->linear_velocity().y;
                }
            }
            p.last_up = down_there ? 0.0f : speed.y;
            if(cur + p.todo_p.y < rest) p.todo_p.y = std::max(0.0f, rest - cur);
        }

        if(p.todo_p.length_squared() < 0.02f) p.todo_p = smlt::Vec3();
        if(p.todo_v.length_squared() < 0.5f) p.todo_v = smlt::Vec3();

        if(mine) {
            p.todo_yaw = wrap_angle(yaw - then.yaw - (p.fix_yaw - then.fix_yaw));
            if(std::abs(p.todo_yaw) < 0.01f) p.todo_yaw = 0.0f;
        } else if(i) {
            /* Others keep turning the way they were turning */
            if(auto remote = dynamic_cast<RemoteController*>(controllers_[i - 1].get())) {
                remote->throttle = now.throttle;
                remote->boosting = now.state & Snap::OBJECT_STATE_BOOSTING;
            }
            p.yaw_rate = smlt::clamp(wrap_angle(yaw - Snap::yaw_of(before.rotation)) / step_time, -6.0f, 6.0f);
            const float cur = Snap::yaw_of(cars_[i - 1]->behaviour<SphereCarBehaviour>()->box_body()->rotation());
            /* A turn doesn't go on for ever: the further ahead, the less of it to count on */
#ifndef __DREAMCAST__
            static const float TURNS_FOR = getenv("DC99_TURN") ? atof(getenv("DC99_TURN")) : 0.4f;
            other_err_[0] += off.length(); other_err_[1] += std::abs(wrap_angle(yaw - then.yaw)); ++other_errs_;
#else
            static const float TURNS_FOR = 0.4f;
#endif
            const float left = std::exp(-lead / TURNS_FOR);
            p.todo_yaw = wrap_angle(yaw + p.yaw_rate * TURNS_FOR * (1.0f - left) - cur);
            p.yaw_rate *= left;
            p.yaw_fade = 1.0f / TURNS_FOR;
        }
    }
}
