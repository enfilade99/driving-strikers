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

#include <deque>
#include <simulant/simulant.h>

struct PromiseHolder {
    PromiseHolder(smlt::Promise<void> p):
        promise_(p) {}

    smlt::Promise<void> promise_;
};

class LogoParadeScene : public smlt::Scene<LogoParadeScene> {
public:
    // Boilerplate
    LogoParadeScene(smlt::Window* window):
        smlt::Scene<LogoParadeScene>(window) {}

    void load() override;
    void activate() override;
    void deactivate() override;
    void update(float dt) override;

private:
    smlt::StagePtr overlay_;
    smlt::CameraPtr camera_;
    smlt::PipelinePtr pipeline_;

    std::deque<smlt::Path> logos_;
    int counter_ = 0;

    /* DC99 */
    smlt::ui::Label* presents_ = nullptr;
    bool skip_ = false;
    void show(float amount);

    smlt::ui::Image* image_ = nullptr;
    smlt::TexturePtr current_logo_;

    std::shared_ptr<PromiseHolder> promise_;

    smlt::Promise<void> assets_promise_;

    void fade_in_out_image();

    void load_next_image();
};
