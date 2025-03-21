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
#include "../behaviours/car.h"
#include "base/menu.h"
#include "base/game_config_holder.h"
#include "clubs.h"
#include "../misc/ads.h"

struct TeamResults {
    int total_points;
    int goal_difference;
    int goals_scored;

    TeamResults(int p, int d, int g):
        total_points(p), goal_difference(d), goals_scored(g) {}

    bool operator<(const TeamResults& rhs) const {
        if(total_points < rhs.total_points) {
            return true;
        } else if(total_points > rhs.total_points) {
            return false;
        }

        if(goal_difference < rhs.goal_difference) {
            return true;
        } else if(goal_difference > rhs.goal_difference) {
            return false;
        }

        /* FIXME: Tie-break match? */
        return goals_scored < rhs.goals_scored;
    }

    bool operator>(const TeamResults& rhs) const {
        if(total_points > rhs.total_points) {
            return true;
        } else if(total_points < rhs.total_points) {
            return false;
        }

        if(goal_difference > rhs.goal_difference) {
            return true;
        } else if(goal_difference < rhs.goal_difference) {
            return false;
        }

        /* FIXME: Tie-break match? */
        return goals_scored > rhs.goals_scored;
    }
};

typedef std::pair<smlt::ui::Frame*, TeamResults> RowResult;

class LeagueTable:
    public smlt::Scene<LeagueTable>,
    public GameConfigHolder,
    public Menu<LeagueTable> {

public:
    LeagueTable(smlt::Window* window):
        smlt::Scene<LeagueTable>(window),
        Menu(this) {}

    void load() override;
    void unload() override {}
    void update(float dt) override;
    void activate() override;

    void preload_ad();
private:
    void trigger_next_match();

    void next_match();

    std::vector<Club> clubs_;

    smlt::ui::Label* title_ = nullptr;
    smlt::ui::Frame* table_ = nullptr;

    smlt::ui::Frame* generate_title_row();
    RowResult generate_table_row(const Club &club, const std::vector<MatchResult> &results);

    smlt::optional<Club> simulate_matches(const std::string& except_team);

    smlt::Promise<void> next_;

    static InterstitialAdPtr ad_;
};
