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
#include <vector>
#include <memory>

#include <simulant/simulant.h>

#include "clubs.h"
#include "stadiums.h"
#include "messages.h"

#include "../networking/network_manager.h"
#include "../networking/utils.h"


#if IS_NETDEMO_MODE
#define ONLINE_PROTOCOL_ID (0x1998 + 3)
#else
#define ONLINE_PROTOCOL_ID 0xDC990003   /* and VERSION in ds_lobby.py, "v" in auth.cpp */    /* DC99: not compatible with retail's messages */
#endif

#define NETWORK_PORT 30099

enum GameController {
    GAME_CONTROLLER_AI,
    GAME_CONTROLLER_PLAYER,
    GAME_CONTROLLER_NETWORK,  /* Controlled by a client across the network */

    /* No control at all. movement is applied by an external */
    GAME_CONTROLLER_NULL
};

enum GameType {
    GAME_TYPE_MATCH,
    GAME_TYPE_LEAGUE,
    GAME_TYPE_CUP,
    GAME_TYPE_ONLINE_SERVER,
    GAME_TYPE_ONLINE_CLIENT,
    GAME_TYPE_NETWORK_SERVER,
    GAME_TYPE_NETWORK_CLIENT
};

/* Team represents a side during the game, team A or B
 * whereas clubs store the actual persistent details of
 * a club outside of the match (e.g. their name, skill etc.)
 */
enum Team {
    TEAM_A,
    TEAM_B,
    TEAM_MAX,
    TEAM_INVALID = -1,
};

struct CarConfig {
    Team team = TEAM_A;
    GameController game_controller = GAME_CONTROLLER_AI;
    unicode name;
    int client_id = -1;
};

struct MatchResult {
    smlt::LimitedString<32> home_team_name;
    smlt::LimitedString<32> away_team_name;
    uint16_t home_score;
    uint16_t away_score;

    /* Empty if this was a draw */
    smlt::LimitedString<32> winning_team_name;
};

struct MatchToPlay {
    smlt::LimitedString<32> home_team_name;
    smlt::LimitedString<32> away_team_name;

    /* We class a MatchToPlay as equal, regardless of which team is playing home/away */
    bool operator==(const MatchToPlay& rhs) const {
        return
        (home_team_name == rhs.home_team_name && away_team_name == rhs.away_team_name) ||
        (away_team_name == rhs.home_team_name && home_team_name == rhs.away_team_name);
    }
};

extern bool two_car_mode_enabled;
extern bool short_matches_enabled;

struct GameConfig {
    GameType type = GAME_TYPE_MATCH;
    bool auto_mode = false;

    Club first_club;
    Club second_club;

    CarConfig car_configs[4];
    uint16_t car_count = (two_car_mode_enabled) ? 2 : 4;
    uint16_t length_in_seconds = (short_matches_enabled) ? 30 : (3 * 60);
    uint16_t human_player_count = 0;

    /* League and cup stuff */
    Club chosen_club;
    std::vector<MatchResult> results;
    std::vector<MatchToPlay> league_matches_left;
    std::vector<MatchToPlay> cup_matches_in_progress;

    /* Only for online games */
    std::shared_ptr<smlt::network::NetworkManager> network_manager;
    smlt::network::NetLoc server_address;
    smlt::optional<Stadium> chosen_stadium;

    bool dedicated = false;                     /* DC99: a match server runs the game */
    netmsg::GameConfigMessage start_message;    /* DC99: resent until everyone has it */

    /* We store the chat on the config, so history is retained
     * between matches - but also so we could potentially allow
     * messages during the game */
    std::vector<netmsg::ChatMessage> chat_messages_;

    GameConfig() = default;
    GameConfig(const GameConfig& rhs) = default;
    GameConfig& operator=(const GameConfig& rhs) = default;

    virtual ~GameConfig() {
        if(network_manager) {
            network_manager->stop();
            network_manager.reset();
        }
    }

    int calculate_league_position() {
        std::map<std::string, int> points;
        for(auto& result: results) {
            auto home_team = result.home_team_name.str();
            auto away_team = result.away_team_name.str();

            if(result.home_score > result.away_score) {
                if(points.count(home_team)) {
                    points[home_team] += 3;
                } else {
                    points[home_team] = 3;
                }
            } else if(result.home_score < result.away_score) {
                if(points.count(away_team)) {
                    points[away_team] += 3;
                } else {
                    points[away_team] = 3;
                }
            } else {
                if(points.count(home_team)) {
                    points[home_team] += 1;
                } else {
                    points[home_team] = 1;
                }

                if(points.count(away_team)) {
                    points[away_team] += 1;
                } else {
                    points[away_team] = 1;
                }
            }
        }

        std::multimap<int, std::string, std::greater<int>> ordered_teams;
        for(auto& score: points) {
            ordered_teams.insert(std::make_pair(score.second, score.first));
        }

        auto it = std::find_if(
            ordered_teams.begin(), ordered_teams.end(),
            [=](const std::pair<int, std::string>& e) -> bool {
               return e.second == first_club.name.str();
            }
        );

        if(it == ordered_teams.end()) {
            return ordered_teams.size();
        }

        return std::distance(
            ordered_teams.begin(),
            it
        );
    }
};

GameConfig* get_config();
void set_config(const GameConfig& config);
void reset_config();
bool has_config();
