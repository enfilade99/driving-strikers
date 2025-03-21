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

enum ShadowMode {
    SHADOW_MODE_SIMPLE,
    SHADOW_MODE_COMPLEX
};

class ShadowCaster : public smlt::Behaviour, public smlt::RefCounted<ShadowCaster> {
public:
    ShadowCaster(
        smlt::behaviours::PhysicsSimulation *physics, ShadowMode mode,
        smlt::TexturePtr shadow_tex, float yoffset, float width, float length);

    virtual const char* name() const override {
        return "ShadowCaster";
    }

    void on_behaviour_first_update(smlt::Organism* org) override;


    void on_behaviour_removed(smlt::Organism*) override {

    }

    void late_update(float) override;

private:
    void update_vertices();

    smlt::behaviours::PhysicsSimulation* physics_;
    ShadowMode mode_;
    float shadow_x_;
    float shadow_z_;
    float yoffset_;

    /* We cast 4 shadows as this is a football stadium */
    smlt::ActorPtr actor_;

    smlt::MeshPtr source_mesh_;
    smlt::MeshPtr mesh_;
    smlt::TexturePtr shadow_tex_;
};
