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

#include "credits.h"
#include "cd_tracks.h"
#include "../constants.h"

#define CREDITS_CDDA_TRACK CD_THEME

void CreditsScene::load() {
    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    texts_.push_back("A Reality Jump & LD2K Collaboration");
    texts_.push_back("DRIVING STRIKERS STAFF");
    texts_.push_back("ART DIRECTOR\nDavid Reichelt");
    texts_.push_back("MAIN PROGRAMMER\nLuke Benstead");
    texts_.push_back("STADIUM DESIGNERS\nDavid Reichelt\nLuke Benstead");
    texts_.push_back("VEHICLE DESIGNER\nLuke Benstead");
    texts_.push_back("ENGINE PROGRAMMERS\nLuke Benstead\nSimulant Contributors");
    texts_.push_back("MUSIC\nGeorge Ryan");
    texts_.push_back("SOUND EFFECTS\nFreeSound.org\nDaniel Crocker");
    texts_.push_back("VOICE ARTISTS\nJohn Riggs\nyoutube.com/johnriggs\n\nEllie Benstead");
    texts_.push_back("COVER ART\nLuke Benstead\nRoss Kilgariff\nDaniel Crocker");
    texts_.push_back("COVER MODEL\nLow Poly Rally Cars Pack\nby MuhammadOkky");
    texts_.push_back("TESTERS\nEllie Benstead\nRosie Benstead\nAli Benstead\nJames Harvey\nPCwzrd13\nDaniel Crocker");
    texts_.push_back("NETWORK TESTERS\nPCwzrd13\nJames Jarvis\nJosh Benstead\nDavid Reichelt\nLaurence 'Lozz' Goodchild\nDan Steve\nDaniel Crocker\nCameron McKown\nJohn Oliveira");
    texts_.push_back(unicode("TRANSLATORS\nJohn Oliveira\nAle Artoni\nDavid Reichelt\nDaynel Chavez\nBertholet\nSiZiOUS\nMohamed Hassan Kadri\nRúben Fernandes", std::string("utf-8")));
    texts_.push_back("DEVELOPMENT SUPPORT\nSimulant Discord");
    texts_.push_back("SDK DEVELOPMENT\nLawrence Sebald\nMegan Potter\nColton Pawielski\nKallistiOS Contributors");
    texts_.push_back("SPECIAL THANKS\nGlenn Fiedler");
    texts_.push_back("SPECIAL THANKS\nHayden Kowalchuk\nIan Michael\nColton\nDan Redfield\nProtofall\nRoss Kilgariff\nFalco Girgis\nTchan\ndarc\nAli Jakamy");
    texts_.push_back("SPECIAL THANKS\nDEBUG\nSEGA Powered\nThe Dreamcast Junkyard\nGamesreup");
    texts_.push_back("Support Simulant development at\nhttps://patreon.com/kazade");
    texts_.push_back("Enjoy The Music!");
    texts_.push_back("Thanks for Playing!");
    load_next_text();

    set_menu_actions({
        MenuAction{'B', _T("BACK"), "Fire2", [&]() { scenes->activate("menu"); }}
    });
}

void CreditsScene::activate() {
    initialize_music("Music[Theme]", /*repeat=*/ false, /*stream=*/true);
    auto p = smlt::cr_async(std::bind(&CreditsScene::fade_in_out_text, this, false, std::weak_ptr<int>(marker_)));
    promise_ = std::make_shared<PromiseHolder>(p);
}

void CreditsScene::deactivate() {
#ifdef __DREAMCAST__
    cdrom_cdda_pause();  // Is this right?
#endif

    marker_.reset();  // Clear the alive marker

    if(label_) {
        label_->destroy();
        label_ = nullptr;
    }
}

void CreditsScene::update(float dt) {
    if(!is_active()) {
        return;
    }

    if(update_transition(dt)) {
        return;
    }

    time_playing_ += dt;

    /* Credits track is about 3:30 minutes */
    if(time_playing_ > ((3 * 60) + 30)) {
        scenes->activate("title");
        return;
    }

    if(promise_->promise_.is_ready()) {
        if(!texts_.empty()) {
            load_next_text();
            auto p = smlt::cr_async(std::bind(&CreditsScene::fade_in_out_text, this, texts_.empty(), std::weak_ptr<int>(marker_)));
            promise_ = std::make_shared<PromiseHolder>(p);
        } else {
            if(MENU_MUSIC && !MENU_MUSIC->is_playing()) {
                scenes->activate("title");
            }

#ifdef __DREAMCAST__
            if(music_started_) {
                int status, disc_type;
                int err = cdrom_get_status(&status, &disc_type);
                if(!err && status != CD_STATUS_PLAYING) {
                    /* We started the cd music, but now it's stopped playing */
                    scenes->activate("title");
                }
            }
#endif

            check_actions();
            return;
        }
    } else {
        check_actions();
    }
}

void CreditsScene::fade_in_out_text(bool final, std::weak_ptr<int> marker) {
    if(!marker.lock()) {
        return;
    }

    const float display_time = 5.0f;

    float opacity = 0.0f;
    while(opacity < 1.0f) {
        opacity += app->time_keeper->delta_time();
        opacity = smlt::clamp(opacity, 0.0f, 1.0f);

        label_->set_opacity(opacity);
        smlt::cr_yield();

        if(!marker.lock()) {
            return;
        }
    }

    smlt::cr_yield_for(smlt::Seconds(display_time));
    if(!marker.lock()) {
        return;
    }

    while(opacity > 0.0f) {
        opacity -= app->time_keeper->delta_time();
        opacity = smlt::clamp(opacity, 0.0f, 1.0f);

        label_->set_opacity(opacity);
        smlt::cr_yield();

        if(!marker.lock()) {
            return;
        }
    }
}

void CreditsScene::load_next_text() {
    if(!label_) {
        label_ = overlay_->ui->new_widget_as_label(texts_.front());
        label_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD);
    } else {
        label_->set_text(texts_.front());
    }
    texts_.pop_front();

    label_->set_text_colour(smlt::Colour(1.0f, 1.0f, 1.0f, 1.0f));
    label_->set_opacity(0.0f);
    label_->set_anchor_point(0.5f, 0.5f);
    label_->move_to(window->width() * 0.5f, window->height() * 0.5f);
}
