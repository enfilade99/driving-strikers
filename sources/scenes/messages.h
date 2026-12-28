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
#include <cstdint>
#include <vector>
#include <string>

#include "../networking/common.h"

namespace netmsg {

enum Platform : uint8_t {
    PLATFORM_UNKNOWN,
    PLATFORM_LINUX,
    PLATFORM_WINDOWS,
    PLATFORM_APPLE,
    PLATFORM_RASPBERRY_PI,
    PLATFORM_ANDROID,
    PLATFORM_IOS,
    PLATFORM_DREAMCAST,
    PLATFORM_PSP,
    PLATFORM_PS2,
};

inline const char* platform_to_string(Platform p) {
    switch(p) {
        case PLATFORM_UNKNOWN: return "unknown";
        case PLATFORM_LINUX: return "linux";
        case PLATFORM_WINDOWS: return "windows";
        case PLATFORM_APPLE: return "apple";
        case PLATFORM_RASPBERRY_PI: return "raspberrypi";
        case PLATFORM_ANDROID: return "android";
        case PLATFORM_IOS: return "ios";
        case PLATFORM_DREAMCAST: return "dreamcast";
        case PLATFORM_PSP: return "psp";
        case PLATFORM_PS2: return "ps2";
    default:
        return "unknown";
    }
}


/* DC99: every platform we run on is little-endian, so packed structs go over the wire as they are.
 * Short packets give back a default message instead of reading past the end. */
template<typename T>
smlt::network::NetworkStream pack_struct(const T& msg) {
    const uint8_t* ptr = reinterpret_cast<const uint8_t*>(&msg);
    return smlt::network::NetworkStream(ptr, ptr + sizeof(T));
}

template<typename T>
T unpack_struct(const smlt::network::NetworkStream& stream) {
    T msg;
    if(stream.size() >= sizeof(T)) std::memcpy((void*) &msg, &stream[0], sizeof(T));
    return msg;
}

enum GameMessageID : uint8_t {
    GAME_CONFIG_MESSAGE_ID = 1,
    GAME_READY_MESSAGE_ID = 2,
    SNAPSHOT_MESSAGE_ID = 3,
    GAME_FINISHED_MESSAGE_ID = 4,
    CLIENT_READY_MESSAGE_ID = 5,
    CLIENT_CONFIG_MESSAGE_ID = 6,
    CLIENT_INPUT_MESSAGE_ID = 7,
    CLIENT_CHAT_MESSAGE_ID = 8,
    CLIENT_TEAM_CHANGE_MESSAGE_ID = 9,
    SOUND_EFFECT_MESSAGE_ID = 10,
    LOBBY_COMMAND_MESSAGE_ID = 11,  /* DC99: room leader -> match server */
};

#define MAX_CHAT_MESSAGES 7
#define MAX_CHAT_MESSAGE_LENGTH 64


/* Each message gets a generated ID. The messages are stored on the server and
 * broadcast to all clients when they are received. Clients ignore messages which they
 * already have */
struct __attribute__((__packed__)) ChatMessage {
    static const uint8_t MessageID = CLIENT_CHAT_MESSAGE_ID;

    uint32_t id = 0;
    uint64_t timestamp = 0;
    char user[32] = {0};
    char message[MAX_CHAT_MESSAGE_LENGTH] = {0};

    static smlt::network::NetworkStream serialize(const ChatMessage& msg) {
        const uint8_t* ptr = reinterpret_cast<const uint8_t*>(&msg);
        return smlt::network::NetworkStream(ptr, ptr + sizeof(ChatMessage));
    }

    static ChatMessage deserialize(const smlt::network::NetworkStream& stream) {
        return unpack_struct<ChatMessage>(stream);
    }
};

/* Sent from the client regularly to update the current input state */
struct __attribute__((__packed__)) ClientInputMessage {
    static const uint8_t MessageID = CLIENT_INPUT_MESSAGE_ID;

    uint16_t sequence = 0;
    int8_t ltrigger = 0;
    int8_t rtrigger = 0;
    int8_t x = 0;
    int8_t y = 0;
    uint8_t jump = 0;   /* DC99: number of jumps pressed so far, so a lost packet can't lose a jump */
    int8_t boost = 0;

    static smlt::network::NetworkStream serialize(const ClientInputMessage& msg) {
        const uint8_t* ptr = reinterpret_cast<const uint8_t*>(&msg);
        return smlt::network::NetworkStream(ptr, ptr + sizeof(ClientInputMessage));
    }

    static ClientInputMessage deserialize(const smlt::network::NetworkStream& stream) {
        return unpack_struct<ClientInputMessage>(stream);
    }
};

enum SoundEffect : uint8_t {
    SOUND_EFFECT_NONE,
    SOUND_EFFECT_HORN,
    SOUND_EFFECT_EXPLODE,
    SOUND_EFFECT_CRASH,
    SOUND_EFFECT_WHISTLE
};

enum SoundEffectSource : uint8_t {
    SOUND_EFFECT_SOURCE_NONE,
    SOUND_EFFECT_SOURCE_BALL,
    SOUND_EFFECT_SOURCE_CAR0,
    SOUND_EFFECT_SOURCE_CAR1,
    SOUND_EFFECT_SOURCE_CAR2,
    SOUND_EFFECT_SOURCE_CAR3
};

/* Sent by the host to tell clients to play a sound. The last
 * snapshot ID is also sent so that the sound can be discarded
 * if it's received far too late */
struct SoundEffectMessage {
    static const uint8_t MessageID = SOUND_EFFECT_MESSAGE_ID;

    uint16_t snapshot = 0;
    SoundEffectSource source = SOUND_EFFECT_SOURCE_NONE;
    SoundEffect effect = SOUND_EFFECT_NONE;

    static smlt::network::NetworkStream serialize(const SoundEffectMessage& msg) {
        smlt::network::NetworkStream ret(4);
        std::memcpy(&ret[0], &msg.snapshot, sizeof(uint8_t) * 4);
        return ret;
    }

    static SoundEffectMessage deserialize(const smlt::network::NetworkStream& stream) {
        SoundEffectMessage msg;
        if(stream.size() < 4) return msg;
        std::memcpy(&msg.snapshot, &stream[0], sizeof(uint16_t));
        msg.source = (SoundEffectSource) stream[2];
        msg.effect = (SoundEffect) stream[3];
        return msg;
    }
};


struct __attribute__((__packed__)) ClientConfigMessage {
    static const uint8_t MessageID = CLIENT_CONFIG_MESSAGE_ID;

    Platform platform = PLATFORM_UNKNOWN;

    static smlt::network::NetworkStream serialize(const ClientConfigMessage& msg) {
        const uint8_t* ptr = reinterpret_cast<const uint8_t*>(&msg);
        return smlt::network::NetworkStream(ptr, ptr + sizeof(ClientConfigMessage));
    }

    static ClientConfigMessage deserialize(const smlt::network::NetworkStream& stream) {
        return unpack_struct<ClientConfigMessage>(stream);
    }
};

struct __attribute__((__packed__)) GameConfigMessage {
    static const uint8_t MessageID = GAME_CONFIG_MESSAGE_ID;

    uint8_t stadium_name[32] = {'\0'};
    uint8_t home_team[3] = {'\0'};
    uint8_t away_team[3] = {'\0'};
    uint8_t public_game = 0;
    uint8_t player_count = 0;
    uint16_t game_time_in_seconds = 0;

    int8_t player_client_ids[4] = {0};

    uint8_t player_name0[32] = {'\0'};
    uint8_t player_name1[32] = {'\0'};
    uint8_t player_name2[32] = {'\0'};
    uint8_t player_name3[32] = {'\0'};

    Platform player_platform0 = PLATFORM_UNKNOWN;
    Platform player_platform1 = PLATFORM_UNKNOWN;
    Platform player_platform2 = PLATFORM_UNKNOWN;
    Platform player_platform3 = PLATFORM_UNKNOWN;

    uint8_t player_team0 = 0;  /* 0 == invalid, 1 == Home, 2 == Away */
    uint8_t player_team1 = 0;
    uint8_t player_team2 = 0;
    uint8_t player_team3 = 0;

    /* If this is one, this was the final configuration update
     * and we should start the game */
    uint8_t start_game = 0;
    uint8_t car_count = 4;

    /* DC99: 1 = a match server runs the game, so all four slots are players and the
     * first one (the leader) picks the settings */
    uint8_t dedicated = 0;

    static smlt::network::NetworkStream serialize(const GameConfigMessage& msg) { return pack_struct(msg); }
    static GameConfigMessage deserialize(const smlt::network::NetworkStream& stream) { return unpack_struct<GameConfigMessage>(stream); }
};

/* DC99: the room leader's choices */
struct __attribute__((__packed__)) LobbyCommandMessage {
    static const uint8_t MessageID = LOBBY_COMMAND_MESSAGE_ID;

    uint8_t stadium_name[32] = {'\0'};
    uint8_t home_team[3] = {'\0'};
    uint8_t away_team[3] = {'\0'};
    /* top four bits: match length in minutes, 0 = 3 (as sent by older discs) */
    uint8_t car_count = 4;
    uint8_t start_game = 0;

    static smlt::network::NetworkStream serialize(const LobbyCommandMessage& msg) { return pack_struct(msg); }
    static LobbyCommandMessage deserialize(const smlt::network::NetworkStream& stream) { return unpack_struct<LobbyCommandMessage>(stream); }
};

/* When sent from the server, this means all
 * players are accounted for. Clients should send
 * this once the game is loaded and ready to begin */
struct __attribute__((__packed__)) GameReadyMessage {
    static const uint8_t MessageID = GAME_READY_MESSAGE_ID;

    static smlt::network::NetworkStream serialize(const GameReadyMessage& msg) {
        return {'O', 'K'};
    }

    static GameReadyMessage deserialize(const smlt::network::NetworkStream& stream) {
        return GameReadyMessage();
    }
};

/* Sent by clients when they are loaded and ready to play */
struct __attribute__((__packed__)) ClientReadyMessage {
    static const uint8_t MessageID = CLIENT_READY_MESSAGE_ID;

    static smlt::network::NetworkStream serialize(const ClientReadyMessage& msg) {
        return {'O', 'K'};
    }

    static ClientReadyMessage deserialize(const smlt::network::NetworkStream& stream) {
        return ClientReadyMessage();
    }
};

struct __attribute__((__packed__)) ClientTeamChangeMessage {
    static const uint8_t MessageID = CLIENT_TEAM_CHANGE_MESSAGE_ID;

    uint8_t selected_team = 0;

    static smlt::network::NetworkStream serialize(const ClientTeamChangeMessage& msg) {
        const uint8_t* ptr = reinterpret_cast<const uint8_t*>(&msg.selected_team);
        return smlt::network::NetworkStream(ptr, ptr + 1);
    }

    static ClientTeamChangeMessage deserialize(const smlt::network::NetworkStream& stream) {
        ClientTeamChangeMessage ret;
        if(!stream.empty()) ret.selected_team = stream[0];
        return ret;
    }
};

/* Send from the host -> clients when the game finishes or
   the host quits */
struct __attribute__((__packed__)) GameFinishedMessage {
    static const uint8_t MessageID = GAME_FINISHED_MESSAGE_ID;

    uint8_t force_quit = 1;  // If 1, then go straight back to lobby without a match summary
    uint8_t team_a_goals = 0;
    uint8_t team_b_goals = 0;
    uint8_t team_a_shots = 0;
    uint8_t team_b_shots = 0;
    uint8_t team_a_shots_on_target = 0;
    uint8_t team_b_shots_on_target = 0;
    uint16_t team_a_possession_time = 0;
    uint16_t team_b_possession_time = 0;

    static smlt::network::NetworkStream serialize(const GameFinishedMessage& msg) {
        const uint8_t* ptr = reinterpret_cast<const uint8_t*>(&msg);
        return smlt::network::NetworkStream(ptr, ptr + sizeof(GameFinishedMessage));
    }

    static GameFinishedMessage deserialize(const smlt::network::NetworkStream& stream) {
        return unpack_struct<GameFinishedMessage>(stream);
    }
};

struct SnapshotMessage {
    static const uint8_t MessageID = SNAPSHOT_MESSAGE_ID;

    enum ObjectState : uint8_t {
        OBJECT_STATE_TELEPORTING = 1,
        OBJECT_STATE_BOOSTING = 2
    };

    struct Object {
        uint8_t state = 0;
        smlt::Vec3 position;
        smlt::Quaternion rotation;
        float throttle = 0.0f;      /* DC99: cars only, -1 to 1, so others can drive them on between snapshots */
    };

    uint16_t snapshot = 0;

    /* DC99: for prediction. Physics steps since the match loaded, and how many of them ago input_ack arrived */
    uint16_t tick = 0;
    uint8_t ack_age = 0;

    /* DC99: sent with every snapshot so nothing can drift or be missed */
    uint16_t input_ack = 0;     /* newest input packet the server has from this player (for ping) */
    uint8_t goals[2] = {0, 0};
    uint16_t seconds_left = 0;
    static const uint16_t NOT_STARTED = 0xFFFF;  /* in seconds_left while waiting for players */

    Object ball;
    Object cars[4];

    union UInt16Bytes {
        uint16_t i;
        uint8_t bytes[sizeof(uint16_t)];
    };

    static constexpr float YAW_SCALE = 32767.0f / 3.14159265f;

    /* The angle about the upright axis in radians, -PI to PI */
    static float yaw_of(const smlt::Quaternion& q) {
        float a = 2.0f * std::atan2(q.y, q.w);
        if(a > smlt::PI) a -= 2.0f * smlt::PI;
        if(a < -smlt::PI) a += 2.0f * smlt::PI;
        return a;
    }

    static smlt::Quaternion from_yaw(float a) {
        return smlt::Quaternion(0.0f, std::sin(a * 0.5f), 0.0f, std::cos(a * 0.5f));
    }

    static smlt::network::NetworkStream concat(const smlt::network::NetworkStream& s1, const smlt::network::NetworkStream& s2) {
        smlt::network::NetworkStream ret = s1;
        std::copy(s2.begin(), s2.end(), std::back_inserter(ret));
        return ret;
    }

    static smlt::network::NetworkStream serialize_float(const float& f) {
        assert(!std::isnan(f)); /* Don't serialize NaNs! */

        const uint8_t* ptr = (uint8_t*) &f;
        return smlt::network::NetworkStream(ptr, ptr + sizeof(float));
    }

    static smlt::network::NetworkStream serialize_uint16_t(const uint16_t& i) {
        const uint8_t* ptr = (uint8_t*) &i;
        return smlt::network::NetworkStream(ptr, ptr + sizeof(uint16_t));
    }

    static smlt::network::NetworkStream serialize_uint32_t(const uint32_t& i) {
        const uint8_t* ptr = (uint8_t*) &i;
        return smlt::network::NetworkStream(ptr, ptr + sizeof(uint32_t));
    }

    static smlt::network::NetworkStream serialize_vec3(const smlt::Vec3& v) {
        return concat(concat(serialize_float(v.x), serialize_float(v.y)), serialize_float(v.z));
    }

    static smlt::network::NetworkStream serialize_quaternion(const smlt::Quaternion& q) {
        /* Pack the smallest 3 components into 21 bytes (7 bits each) and use 3 bits to
         * store which component must be recalculated (0 == x, 1 == y, 2 == z, 3 == w)
         * the range is +/- 1.0f / sqrt(2) because that's the most one of the smallest components
         * of a normalized quaternion can be */

        auto to_seven_bits = [](float v) -> uint8_t {
            const float half_range = 1.0f / std::sqrt(2.0f);
            const float range = half_range * 2.0f;

            v += half_range; // Make positive
            v /= range;  // Normalize
            return smlt::clamp(float(127.0f) * v, 0, 127);
        };


        uint32_t output;  // We only use 3 bytes of this!

        auto s = q;
        auto abs_x = std::abs(s.x);
        auto abs_y = std::abs(s.y);
        auto abs_z = std::abs(s.z);
        auto abs_w = std::abs(s.w);

        auto negate = [](smlt::Quaternion& q) {
            q.x *= -1;
            q.y *= -1;
            q.z *= -1;
            q.w *= -1;
        };

        if(abs_x > abs_y && abs_x > abs_z && abs_x > abs_w) {
            // X is largest
            if(s.x < 0) negate(s);
            output = (to_seven_bits(s.y) << 14) | (to_seven_bits(s.z) << 7) | (to_seven_bits(s.w));
        } else if(abs_y > abs_x && abs_y > abs_z && abs_y > abs_w) {
            // Y is largest
            if(s.y < 0) negate(s);
            output = (1 << 21) | (to_seven_bits(s.x) << 14) | (to_seven_bits(s.z) << 7) | (to_seven_bits(s.w));
        } else if(abs_z > abs_x && abs_z > abs_y && abs_z > abs_w) {
            // Z is largest
            if(s.z < 0) negate(s);
            output = (2 << 21) | (to_seven_bits(s.x) << 14) | (to_seven_bits(s.y) << 7) | (to_seven_bits(s.w));
        } else {
            // W is largest
            if(s.w < 0) negate(s);
            output = (3 << 21) | (to_seven_bits(s.x) << 14) | (to_seven_bits(s.y) << 7) | (to_seven_bits(s.z));
        }

        smlt::network::NetworkStream result;
        result.push_back(((uint8_t*) &output)[0]);
        result.push_back(((uint8_t*) &output)[1]);
        result.push_back(((uint8_t*) &output)[2]);
        return result;
    }

    static smlt::network::NetworkStream serialize_object(const Object& o, bool is_car=false) {
        /* DC99: cars only ever turn about the upright axis, so they send that one angle in 2 bytes:
         * 500 times finer than the 3-byte rotation, and smaller */
        /* We serialize an object in the following way:
         * 2 bits of state
         * 18 bits per component of position xyz - bounded to -1024 and +1023
         * 4 bytes of rotation */

        auto pack_coordinate = [](float v) -> uint64_t {
            v = smlt::clamp(v, -1024.0f, 1023.0f);
            v += 1024.0f;  // range -1024 to +1023 => 0 - 2047
            return (v * (float(0x3FFFF) / 2047.0f));  // 262143 == highest number stored in 18 bits
        };

        uint64_t a = uint64_t(o.state) << 54;
        uint64_t b = pack_coordinate(o.position.x) << 36;
        uint64_t c = pack_coordinate(o.position.y) << 18;
        uint64_t d = pack_coordinate(o.position.z);

        struct Seven {
            uint64_t data : 56;
        };

        Seven state_and_position = {a | b | c | d};

        uint8_t* ptr = (uint8_t*) &state_and_position;
        if(is_car) {
            return concat(smlt::network::NetworkStream(ptr, ptr + 7), serialize_uint16_t(uint16_t(int16_t(yaw_of(o.rotation) * YAW_SCALE))));
        }
        return concat(
            smlt::network::NetworkStream(ptr, ptr + 7),
            serialize_quaternion(o.rotation)
        );
    }

    static smlt::network::NetworkStream serialize(const SnapshotMessage& msg) {
        auto ret = serialize_uint16_t(msg.snapshot);
        ret.reserve(64);
        ret = concat(ret, serialize_uint16_t(msg.input_ack));
        ret.push_back(msg.goals[0]);
        ret.push_back(msg.goals[1]);
        ret = concat(ret, serialize_uint16_t(msg.seconds_left));
        ret = concat(ret, serialize_uint16_t(msg.tick));
        ret.push_back(msg.ack_age);
        ret = concat(ret, serialize_object(msg.ball));
        for(auto& car: msg.cars) ret = concat(ret, serialize_object(car, true));
        auto four_bits = [](float t) { return uint8_t(int(smlt::clamp(t, -1.0f, 1.0f) * 7.0f + 8.5f)); };
        ret.push_back(four_bits(msg.cars[0].throttle) | (four_bits(msg.cars[1].throttle) << 4));
        ret.push_back(four_bits(msg.cars[2].throttle) | (four_bits(msg.cars[3].throttle) << 4));
        return ret;
    }

    static float deserialize_float(const uint8_t* buf) {
        float ret;
        std::memcpy(&ret, buf, sizeof(float));
        return ret;
    }

    static uint16_t deserialize_uint16_t(const uint8_t* buf) {
        uint16_t ret;
        std::memcpy(&ret, buf, sizeof(uint16_t));
        return ret;
    }

    static uint32_t deserialize_uint32_t(const uint8_t* buf) {
        uint32_t ret;
        std::memcpy(&ret, buf, sizeof(uint32_t));
        return ret;
    }

    static smlt::Vec3 deserialize_vec3(const uint8_t* buf) {
        return smlt::Vec3(
            deserialize_float(buf),
            deserialize_float(buf + sizeof(float)),
            deserialize_float(buf + sizeof(float) + sizeof(float))
        );
    }

    static smlt::Quaternion deserialize_quaternion(const uint8_t* buf) {        
        uint32_t value = 0;
        std::memcpy(&value, buf, 3);

        int largest = (value & 0xE00000) >> 21;
        uint8_t a = (value & 0x1FC000) >> 14;
        uint8_t b = (value & 0x3F80) >> 7;
        uint8_t c = (value & 0x7F);

        auto to_float = [](uint8_t bits) -> float {
            const float half_range = 1.0f / std::sqrt(2.0f);
            const float range = half_range * 2.0f;
            return ((float(bits) / 127.0f) * range) - half_range;
        };

        smlt::Quaternion ret;

        if(largest == 0) {
            ret.y = to_float(a);
            ret.z = to_float(b);
            ret.w = to_float(c);
            ret.x = std::sqrt(1.0f - (ret.y * ret.y) - (ret.z * ret.z) - (ret.w * ret.w));
        } else if(largest == 1) {
            ret.x = to_float(a);
            ret.z = to_float(b);
            ret.w = to_float(c);
            ret.y = std::sqrt(1.0f - (ret.x * ret.x) - (ret.z * ret.z) - (ret.w * ret.w));
        } else if(largest == 2) {
            ret.x = to_float(a);
            ret.y = to_float(b);
            ret.w = to_float(c);
            ret.z = std::sqrt(1.0f - (ret.x * ret.x) - (ret.y * ret.y) - (ret.w * ret.w));
        } else {
            ret.x = to_float(a);
            ret.y = to_float(b);
            ret.z = to_float(c);
            ret.w = std::sqrt(1.0f - (ret.x * ret.x) - (ret.y * ret.y) - (ret.z * ret.z));
        }

        ret.normalize();
        return ret;
    }

    static SnapshotMessage deserialize(const smlt::network::NetworkStream& stream) {
        /* FIXME! Ensure we don't access past the end of the stream! */
        S_DEBUG("Deserializing snapshot of {0} bytes", stream.size());

        static_assert(sizeof(float) == 4, "Unexpected float size");

        const auto obj_size = (sizeof(uint8_t) * 7) + (sizeof(uint8_t) * 3);
        auto expected_size = (sizeof(uint16_t) * 4) + 3 + obj_size + (obj_size - 1) * 4 + 2;

        if(stream.size() != expected_size) {
            S_ERROR("Wrong size for Message ({0}, expected: {1})", obj_size, expected_size);
            return SnapshotMessage();
        }

        SnapshotMessage msg;
        const uint8_t* buf = (uint8_t*) &stream[0];

        S_DEBUG("Deserializing snapshot id");
        msg.snapshot = deserialize_uint16_t(buf);
        msg.input_ack = deserialize_uint16_t(buf + 2);
        msg.goals[0] = buf[4];
        msg.goals[1] = buf[5];
        msg.seconds_left = deserialize_uint16_t(buf + 6);
        msg.tick = deserialize_uint16_t(buf + 8);
        msg.ack_age = buf[10];
        buf += 11;

        auto unpack = [&](Object& obj, bool is_car) {
            S_DEBUG("Deserializing object");

            struct __attribute__ ((aligned (8))) SevenOfEight {
                uint64_t data : 56;
            };

            SevenOfEight state_and_position;
            std::memcpy(&state_and_position, buf, 7);

            buf += 7;

            const float m = 2047.0f / float(0x3FFFF);

            obj.state = state_and_position.data >> 54;
            obj.position.x = (float((state_and_position.data & 0x3FFFF000000000) >> 36) * m) - 1024.0f;
            obj.position.y = (float((state_and_position.data & 0xFFFFC0000) >> 18) * m) - 1024.0f;
            obj.position.z = (float((state_and_position.data & 0x3FFFF) >> 0) * m) - 1024.0f;

            if(is_car) {
                obj.rotation = from_yaw(float(int16_t(deserialize_uint16_t(buf))) / YAW_SCALE);
                buf += 2;
                return;
            }

            obj.rotation = deserialize_quaternion(buf);
            buf += 3;  // Quaternions are packed into 3 bytes
        };

        unpack(msg.ball, false);
        unpack(msg.cars[0], true);
        unpack(msg.cars[1], true);
        unpack(msg.cars[2], true);
        unpack(msg.cars[3], true);
        for(int i = 0; i < 4; ++i) msg.cars[i].throttle = float(int((buf[i / 2] >> ((i & 1) * 4)) & 15) - 8) / 7.0f;

        S_DEBUG("Finished deserializing snapshot");
        return msg;
    }
};

}
