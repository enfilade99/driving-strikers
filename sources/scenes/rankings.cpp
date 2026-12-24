#include "rankings.h"
#include <simulant/utils/json.h>
#include "../options.h"
#include "../constants.h"

static const smlt::Colour RED = smlt::Colour::from_bytes(190, 20, 20, 255);
static const int WIDTHS[] = {40, 176, 48, 48, 48, 48, 88, 64};

/* session_list.cpp */
smlt::optional<smlt::JSONIterator> make_json_request(Options* opts, smlt::SceneManager* scenes, const std::string& url);

void RankingsScene::load() {
    initialize_menu();
    link_pipeline(pipeline_);
    link_pipeline(background_pipeline_);

    auto title = overlay_->ui->new_widget_as_label(_T("RANKINGS"));
    title->set_anchor_point(0.5f, 1.0f);
    title->move_to(window->width() / 2, window->height() - (32 * ui_scale()));
    title->set_border_colour(smlt::Colour::NONE);
    title->set_font("Kanit", 50 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);

    note_ = overlay_->ui->new_widget_as_label(_T("Please wait..."));
    note_->set_anchor_point(0.5f, 0.5f);
    note_->move_to(window->width() / 2, window->height() / 2);
    note_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD);

    set_menu_actions({
        MenuAction{'B', _T("BACK"), "Fire2", [&](){ transition_activate("session_list"); }}
    });
    initialize_music();

    fetched_ = smlt::cr_async([this]() -> bool { return fetch(); });
}

void RankingsScene::add_row(const std::vector<std::string>& cells, const smlt::Colour& colour, bool mine) {
    auto row = overlay_->ui->new_widget_as_frame("");
    row->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
    row->set_border_width(0);
    row->set_space_between(0);
    row->set_background_colour(mine ? smlt::Colour(1.0f, 1.0f, 0.0f, 0.3f) : smlt::Colour(0.0f, 0.0f, 0.0f, 0.4f));
    row->set_foreground_colour(smlt::Colour::NONE);
    row->set_border_colour(smlt::Colour::NONE);

    for(std::size_t i = 0; i < cells.size(); ++i) {
        auto cell = overlay_->ui->new_widget_as_label(unicode(cells[i], "utf-8"));
        cell->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
        cell->resize(WIDTHS[i] * ui_scale(), -1);
        cell->set_text_colour(colour);
        row->pack_child(cell);
    }
    table_->pack_child(row);
}

bool RankingsScene::fetch() {
    auto opts = get_options();
    auto json_maybe = make_json_request(opts, scenes, _F("{0}://{1}/ds/table").format(opts->protocol(), opts->domain));
    if(!json_maybe || !json_maybe.value()->has_key("rows")) {
        note_->set_text(_T("The rankings aren't available right now."));
        return false;
    }

    auto json = json_maybe.value();
    auto rows = json["rows"];
    if(!rows->size()) {
        note_->set_text(_T("No matches yet. Be the first!"));
        return true;
    }

    const auto you = json["you"]->to_str().value_or("");
    note_->set_visible(false);

    table_ = overlay_->ui->new_widget_as_frame("");
    table_->set_padding(0);
    table_->set_space_between(0);
    table_->set_border_width(0);
    table_->set_background_colour(smlt::Colour::NONE);
    table_->set_foreground_colour(smlt::Colour::NONE);
    table_->set_border_colour(smlt::Colour::NONE);
    table_->set_visible(false);     /* until it's complete */

    add_row({"", "", "P", "W", "D", "L", "GOALS", "PTS"}, RED, false);
    for(std::size_t i = 0; i < rows->size(); ++i) {
        smlt::cr_yield();
        auto r = rows[i];
        auto number = [&](const char* key) { return std::to_string(int(r[key]->to_int().value_or(0))); };
        const auto name = r["name"]->to_str().value_or("?");
        add_row({number("pos"), name, number("p"), number("w"), number("d"), number("l"),
                 number("gf") + "-" + number("ga"), number("pts")}, smlt::Colour::WHITE, name == you);
    }

    table_->set_anchor_point(0.5f, 0.5f);
    table_->move_to(window->width() / 2, window->height() / 2);
    table_->set_visible(true);
    return true;
}

void RankingsScene::update(float dt) {
    if(update_transition(dt)) return;
    check_actions();
}

void RankingsScene::unload() {
    if(fetched_.is_initialized()) smlt::cr_await(fetched_);
}
