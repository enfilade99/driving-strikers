#pragma once

#include <simulant/simulant.h>
#include "base/menu.h"

/* DC99: the online table, kept by the lobby server from every match with people on both sides */
class RankingsScene:
    public smlt::Scene<RankingsScene>,
    public Menu<RankingsScene> {
public:
    friend class Menu<RankingsScene>;

    RankingsScene(smlt::Window* window):
        smlt::Scene<RankingsScene>(window),
        Menu(this) {}

    void load() override;
    void update(float dt) override;
    void unload() override;

private:
    void add_row(const std::vector<std::string>& cells, const smlt::Colour& colour, bool mine);
    bool fetch();

    smlt::ui::Frame* table_ = nullptr;
    smlt::ui::Label* note_ = nullptr;
    smlt::Promise<bool> fetched_;
};
