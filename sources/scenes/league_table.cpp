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

#include "league_table.h"

static const smlt::Colour HIGHLIGHT_COLOUR = smlt::Colour::from_bytes(190, 20, 20, 255);
static const smlt::Colour BACKGROUND_COLOUR = smlt::Colour(0.0f, 0.0f, 0.0f, 0.01f);

InterstitialAdPtr LeagueTable::ad_;

void LeagueTable::preload_ad() {
    if(ad_ && !ad_->is_failed()) {
        return;
    }

    ad_.reset();
    ad_ = ads_load_interstitial();
}

void LeagueTable::trigger_next_match() {
    /* If we can display an ad, then do so */
    if(ad_ && ad_->show()) {
        stop_music();
        ad_->signal_clicked().connect([=]() { next_match(); });
        ad_->signal_dismissed().connect([=]() { next_match(); });
    } else {
        next_match();
    }
}

void LeagueTable::load() {
    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    /* We need the config to know where to go next */
    assert(config);
    assert(config->type == GAME_TYPE_LEAGUE);

    clubs_ = load_clubs();

    std::vector<RowResult> rows;

    title_ = overlay_->ui->new_widget_as_label(_T("RALLY LEAGUE"));
    title_->set_anchor_point(0.5f, 1.0f);
    title_->move_to(window->width() / 2, window->height() - (32 * ui_scale()));
    title_->set_border_colour(smlt::Colour::NONE);
    title_->set_font("Kanit", 50 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);

    table_ = overlay_->ui->new_widget_as_frame("");
    table_->set_padding(0);
    table_->set_space_between(0);
    table_->set_border_width(0);
    table_->set_background_colour(smlt::Colour::NONE);
    table_->set_foreground_colour(smlt::Colour::NONE);
    table_->set_border_colour(smlt::Colour::NONE);

    table_->pack_child(generate_title_row());

    for(auto& club: clubs_) {
        rows.push_back(generate_table_row(club, config->results));
    }

    std::sort(rows.begin(), rows.end(), [](const RowResult& lhs, const RowResult& rhs) -> bool {
        return lhs.second > rhs.second;
    });

    for(auto& row: rows) {
        table_->pack_child(row.first);
    }

    table_->set_anchor_point(0.5f, 0.5f);
    table_->move_to(window->width() / 2, window->height() / 2);

    bool matches_left = !config->league_matches_left.empty();
    bool first_match = config->results.empty();

    std::vector<MenuAction> actions;
    if(first_match) {
        actions.push_back(MenuAction{'A', _T("FIRST MATCH"), "Fire1", [=]() { trigger_next_match(); }});
    } else if(matches_left) {
        actions.push_back(MenuAction{'A', _T("NEXT MATCH"), "Fire1", [=]() { trigger_next_match(); }});
    } else {
        actions.push_back(MenuAction{'A', _T("CONTINUE"), "Fire1", [&](){
            if(config->calculate_league_position() > 3) {
                scenes->activate("menu");
            } else {
                scenes->activate("league_result");
            }
        }});
    }

    actions.push_back(MenuAction{'B', _T("CANCEL"), "Fire2", [&](){scenes->activate("menu");}});
    set_menu_actions(actions);
}

void LeagueTable::activate() {
    initialize_music();
    preload_ad();
}

void LeagueTable::next_match() {
    auto next_opponent = simulate_matches(config->chosen_club.name.str());
    if(next_opponent) {
        config->second_club = next_opponent.value();
    } else {
        /* FINISHED THE LEAGUE! */
        if(config->calculate_league_position() <= 3) {
            scenes->activate("league_result");
        } else {
            scenes->activate("credits");
        }
        return;
    }

    if(two_car_mode_enabled) {
        config->car_count = 2;
        config->car_configs[0].team = TEAM_A;
        config->car_configs[0].game_controller = GAME_CONTROLLER_PLAYER;

        config->car_configs[1].team = TEAM_B;
        config->car_configs[1].game_controller = GAME_CONTROLLER_AI;
    } else {
        config->car_count = 4;
        config->car_configs[0].game_controller = GAME_CONTROLLER_PLAYER;
        config->car_configs[0].team = TEAM_A;

        config->car_configs[1].game_controller = GAME_CONTROLLER_AI;
        config->car_configs[1].team = TEAM_A;

        config->car_configs[2].game_controller = GAME_CONTROLLER_AI;
        config->car_configs[2].team = TEAM_B;

        config->car_configs[3].game_controller = GAME_CONTROLLER_AI;
        config->car_configs[3].team = TEAM_B;
    }

#ifndef NDEBUG
    MatchToPlay p;
    p.home_team_name = config->first_club.name;
    p.away_team_name = config->second_club.name;

    /* Make sure we're playing a game that we're supposed to! */
    auto it = std::find(config->league_matches_left.begin(), config->league_matches_left.end(), p);
    assert(it != config->league_matches_left.end());
#endif

    auto stadiums = load_stadiums(false, get_options()->special_stage_unlocked);
    std::vector<Stadium> available_stadiums;
    S_INFO("Available stadiums:");
    for(auto& stadium: stadiums) {
        S_INFO("{0}", stadium.name);
        if(config->chosen_stadium) {
            Stadium previous = config->chosen_stadium.value();
            if(previous.name != stadium.name) {
                available_stadiums.push_back(stadium);
            }
        } else {
            available_stadiums.push_back(stadium);
        }
    }

    /* Random stadium, but avoiding the one we just did */
    config->chosen_stadium = smlt::RandomGenerator().choice(available_stadiums);

#ifdef USE_VOICES
    int which = smlt::RandomGenerator().int_in_range(0, 1);
    auto sound = smlt::get_app()->shared_assets->find_sound((which > 0) ? "Start" : "LetsGo");
    float duration = 3.5f;
#else
    auto sound = smlt::get_app()->shared_assets->find_sound("SFXConfirm");
    float duration = 0.35f;
#endif
    if(sound) {
        camera_->play_sound(sound);
    }

    hide_buttons();

    next_ = smlt::cr_async([&]() {
        smlt::cr_yield_for(smlt::Seconds(duration));
        scenes->activate("loading");
    });
}

void LeagueTable::update(float dt) {
    if(update_transition(dt)) {
        return;
    }

    if(next_.is_initialized()) {
        return;
    }

    check_actions();
}

smlt::ui::Frame* LeagueTable::generate_title_row() {
    auto frame = overlay_->ui->new_widget_as_frame("");
    frame->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
    frame->set_border_width(0);
    frame->set_padding(1);
    frame->set_space_between(0);
    frame->set_background_colour(smlt::Colour(0.1, 0.1, 0.1, 0.5f));
    frame->set_foreground_colour(smlt::Colour::NONE);
    frame->set_border_colour(smlt::Colour::NONE);

    auto team = overlay_->ui->new_widget_as_label("");
    team->set_padding(16, 0, 0, 0);
    team->resize(256 * ui_scale(), -1);
    team->set_background_colour(smlt::Colour::NONE);
    team->set_foreground_colour(smlt::Colour::NONE);
    team->set_border_colour(smlt::Colour::NONE);
    frame->pack_child(team);

    auto played_lbl = overlay_->ui->new_widget_as_label(_T("P"));
    played_lbl->resize(32 * ui_scale(), -1);
    played_lbl->set_text_colour(HIGHLIGHT_COLOUR);
    frame->pack_child(played_lbl);

    auto won_lbl = overlay_->ui->new_widget_as_label(_T("W"));
    won_lbl->resize(32 * ui_scale(), -1);
    won_lbl->set_text_colour(HIGHLIGHT_COLOUR);
    frame->pack_child(won_lbl);

    auto drawn_lbl = overlay_->ui->new_widget_as_label(_T("D"));
    drawn_lbl->resize(32 * ui_scale(), -1);
    drawn_lbl->set_text_colour(HIGHLIGHT_COLOUR);
    frame->pack_child(drawn_lbl);

    auto lost_lbl = overlay_->ui->new_widget_as_label(_T("L"));
    lost_lbl->resize(32 * ui_scale(), -1);
    lost_lbl->set_text_colour(HIGHLIGHT_COLOUR);
    frame->pack_child(lost_lbl);

    auto gf_lbl = overlay_->ui->new_widget_as_label(_T("GF"));
    gf_lbl->resize(32 * ui_scale(), -1);
    gf_lbl->set_text_colour(HIGHLIGHT_COLOUR);
    frame->pack_child(gf_lbl);

    auto ga_lbl = overlay_->ui->new_widget_as_label(_T("GA"));
    ga_lbl->resize(32 * ui_scale(), -1);
    ga_lbl->set_text_colour(HIGHLIGHT_COLOUR);
    frame->pack_child(ga_lbl);

    auto pts_lbl = overlay_->ui->new_widget_as_label(_T("PTS"));
    pts_lbl->resize(64 * ui_scale(), -1);
    pts_lbl->set_text_colour(HIGHLIGHT_COLOUR);
    frame->pack_child(pts_lbl);

    for(auto& widget: frame->packed_children()) {
        widget->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
        widget->set_text(widget->text().upper());
    }

    return frame;
}

std::pair<smlt::ui::Frame*, TeamResults> LeagueTable::generate_table_row(const Club& club, const std::vector<MatchResult>& results) {
    auto frame = overlay_->ui->new_widget_as_frame("");
    frame->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
    frame->set_border_width(0);
    frame->set_space_between(0);

    if(club == config->chosen_club) {
        frame->set_background_colour(smlt::Colour(1.0, 1.0, 0.0, 0.3f));
    } else {
        frame->set_background_colour(smlt::Colour(0.0, 0.0, 0.0, 0.4f));
    }

    frame->set_foreground_colour(smlt::Colour::NONE);
    frame->set_border_colour(smlt::Colour::NONE);

    auto team = overlay_->ui->new_widget_as_label(club.name.str());
    team->set_padding(16 * ui_scale(), 0, 0, 0);
    team->resize(256 * ui_scale(), -1);
    frame->pack_child(team);

    auto played = std::count_if(results.begin(), results.end(), [&](const MatchResult& r) -> bool {
        return r.home_team_name == club.name || r.away_team_name == club.name;
    });

    auto played_lbl = overlay_->ui->new_widget_as_label(_F("{0}").format(played));
    played_lbl->resize(32 * ui_scale(), -1);
    frame->pack_child(played_lbl);

    auto won = std::count_if(results.begin(), results.end(), [&](const MatchResult& r) -> bool {
        return r.winning_team_name == club.name;
    });

    auto won_lbl = overlay_->ui->new_widget_as_label(_F("{0}").format(won));
    won_lbl->resize(32 * ui_scale(), -1);
    frame->pack_child(won_lbl);

    auto drawn = std::count_if(results.begin(), results.end(), [&](const MatchResult& r) -> bool {
        return (r.home_team_name == club.name || r.away_team_name == club.name) && r.winning_team_name.empty();
    });

    auto drawn_lbl = overlay_->ui->new_widget_as_label(_F("{0}").format(drawn));
    drawn_lbl->resize(32 * ui_scale(), -1);
    frame->pack_child(drawn_lbl);

    auto lost = std::count_if(results.begin(), results.end(), [&](const MatchResult& r) -> bool {
        return (r.home_team_name == club.name || r.away_team_name == club.name) && !r.winning_team_name.empty() && (r.winning_team_name != club.name);
    });

    auto lost_lbl = overlay_->ui->new_widget_as_label(_F("{0}").format(lost));
    lost_lbl->resize(32 * ui_scale(), -1);
    frame->pack_child(lost_lbl);

    auto goals_for = 0;
    auto goals_against = 0;
    auto total_points = 0;
    std::for_each(results.begin(), results.end(), [&](const MatchResult& r) {
        if(r.home_team_name == club.name) {
            goals_for += r.home_score;
            goals_against += r.away_score;
        } else if(r.away_team_name == club.name) {
            goals_for += r.away_score;
            goals_against += r.home_score;
        } else {
            /* We didn't play this game */
            return;
        }

        /* If the match was forfit, winning_team_name would have been set even if the losing team
         * by goals were the winner...*/
        if(r.winning_team_name == club.name) {
            total_points += 3;
        } else if(r.winning_team_name.empty()) {
            total_points += 1;
        }
    });

    auto gf_lbl = overlay_->ui->new_widget_as_label(_F("{0}").format(goals_for));
    gf_lbl->resize(32 * ui_scale(), -1);
    frame->pack_child(gf_lbl);

    auto ga_lbl = overlay_->ui->new_widget_as_label(_F("{0}").format(goals_against));
    ga_lbl->resize(32 * ui_scale(), -1);
    frame->pack_child(ga_lbl);

    auto pts_lbl = overlay_->ui->new_widget_as_label(_F("{0}").format(total_points));
    pts_lbl->resize(64 * ui_scale(), -1);
    pts_lbl->set_text_colour(HIGHLIGHT_COLOUR);
    frame->pack_child(pts_lbl);

    for(auto& widget: frame->packed_children()) {
        widget->set_font("Kanit", 20 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
        widget->set_text(widget->text().upper());
    }

    TeamResults result(total_points, goals_for - goals_against, goals_for);
    return std::make_pair(frame, result);
}

smlt::optional<Club> LeagueTable::simulate_matches(const std::string& except_team) {
    smlt::optional<Club> ret;
    if(config->league_matches_left.empty()) {
        return ret;
    }

    std::set<std::string> clubs_simulated;

    auto find_club_by_name = [this](const std::string& name) -> smlt::optional<Club> {
        for(auto& club: clubs_) {
            if(club.name == name) {
                return club;
            }
        }

        return smlt::optional<Club>();
    };

    int matches_played = 0;

    for(auto it = config->league_matches_left.begin(); it != config->league_matches_left.end();) {
        auto& match = (*it);

        /* Don't simulate this match if either team has played */
        if(clubs_simulated.count(match.home_team_name.str()) || clubs_simulated.count(match.away_team_name.str())) {
            ++it;
            continue;
        }

        bool erase = false;

        if(match.home_team_name == except_team) {
            assert(!ret);
            ret = find_club_by_name(match.away_team_name.str());
        } else if(match.away_team_name == except_team) {
            assert(!ret);
            ret = find_club_by_name(match.home_team_name.str());
        } else {
            /* Simulate the match based on team skill levels */
            auto club1 = find_club_by_name(match.home_team_name.str()).value();
            auto club2 = find_club_by_name(match.away_team_name.str()).value();

            std::vector<Club> choices;
            for(int i = 0; i < club1.skill; ++i) {
                choices.push_back(club1);
            }

            for(int i = 0; i < club1.skill; ++i) {
                choices.push_back(club2);
            }

            smlt::RandomGenerator rgen;
            auto winner = rgen.choice(choices);
            auto winner_score = rgen.choice(std::vector<int>(
                {1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 5})
            );
            auto loser_score = rgen.int_in_range(0, winner_score - 1);

            MatchResult result;
            result.home_team_name = club1.name;
            result.home_score = (club1.name == winner.name) ? winner_score : loser_score;
            result.away_team_name = club2.name;
            result.away_score = (club2.name == winner.name) ? winner_score : loser_score;
            result.winning_team_name = winner.name;
            config->results.push_back(result);

            erase = true;
        }

        matches_played++;
        clubs_simulated.insert(match.home_team_name.str());
        clubs_simulated.insert(match.away_team_name.str());

        if(erase) {
            it = config->league_matches_left.erase(it);
        } else {
            ++it;
        }
    }

    assert(clubs_simulated.size() == clubs_.size());
    S_INFO("Played {0} matches", matches_played);

    return ret;
}

