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


#include "shadow_caster.h"


ShadowCaster::ShadowCaster(
    smlt::behaviours::PhysicsSimulation* physics,
    ShadowMode mode,
    smlt::TexturePtr shadow_tex,
    float yoffset, float width, float length
):
    physics_(physics),
    mode_(mode),
    shadow_x_(width),
    shadow_z_(length),
    yoffset_(yoffset),
    shadow_tex_(shadow_tex) {

}

void ShadowCaster::on_behaviour_first_update(smlt::Organism* org) {
    auto node = dynamic_cast<smlt::Actor*>(org);

    if(!mesh_) {
        mesh_ = node->stage->assets->new_mesh(smlt::VertexSpecification::DEFAULT, smlt::GARBAGE_COLLECT_NEVER);

        auto mat = node->stage->assets->clone_default_material();
        mat->set_cull_mode(smlt::CULL_MODE_NONE);
        mat->set_lighting_enabled(0);
        mat->set_depth_write_enabled(false);
        mat->set_diffuse_map(shadow_tex_);
        mat->set_blend_func(smlt::BLEND_ALPHA);
        mat->set_textures_enabled(1);
        //mat->set_depth_func(smlt::DEPTH_FUNC_LESS);

        source_mesh_ = node->mesh(smlt::DETAIL_LEVEL_NEAREST);

        if(mode_ == SHADOW_MODE_COMPLEX) {

            /* FIXME! Figure out why shadows aren't working if we use non-box shadows! */

//#ifdef __DREAMCAST__
            /* Dreamcast needs all the perf we can get, so just use a box rather than the real mesh */
            auto aabb = source_mesh_->aabb();
            source_mesh_ = node->stage->assets->new_mesh(smlt::VertexSpecification::POSITION_AND_DIFFUSE);
            source_mesh_->new_submesh_as_box("shadow", mat, aabb.width(), aabb.height(), aabb.depth());
//#endif

            /* Diffuse only for complex shadows */
            mat->set_diffuse_map(smlt::TexturePtr());
            mat->set_textures_enabled(0);

            auto source_submesh = source_mesh_->first_submesh();
            if(source_submesh->type() == smlt::SUBMESH_TYPE_INDEXED) {
                auto sm = mesh_->new_submesh("shadow", mat, smlt::INDEX_TYPE_16_BIT, source_submesh->arrangement());
                for(auto idx: source_submesh->index_data->all()) {
                    sm->index_data->index(idx);
                }
                sm->index_data->done();
            } else {
                auto sm = mesh_->new_submesh("shadow", mat, source_submesh->arrangement());
                auto range = sm->vertex_ranges();
                for(std::size_t i = 0; i < sm->vertex_range_count(); ++i, ++range) {
                    sm->add_vertex_range(range->start, range->count);
                }
            }
            update_vertices();

        } else {
            mesh_->new_submesh_as_rectangle(
                "shadow",
                mat,
                shadow_x_, shadow_z_
            );
            mesh_->transform_vertices(smlt::Mat4::as_rotation_x(smlt::Degrees(90.0f)));
        }

        actor_ = node->stage->new_actor_with_mesh(mesh_);
        actor_->set_cullable(false);
        actor_->set_visible(true);
        actor_->set_render_priority(smlt::RENDER_PRIORITY_FOREGROUND);
    }
}

static smlt::Vec3 fast_rotate(const smlt::Vec3& v, const smlt::Quaternion& q) {
    smlt::Quaternion qv(v.x, v.y, v.z, 0);
    smlt::Quaternion conj_q(-q.x, -q.y, -q.z, q.w);
    auto result = q * qv * conj_q;
    return smlt::Vec3(result.x, result.y, result.z);
}

void ShadowCaster::update_vertices() {
    auto node = dynamic_cast<smlt::Actor*>(organism.get());

    const float FLOOR_PLANE = 0.01f;
    const smlt::Quaternion q = node->absolute_rotation();

    smlt::Colour c(0.0f, 0.0f, 0.0f, 0.25f);

    uint8_t* p = source_mesh_->vertex_data->data();

    mesh_->vertex_data->move_to_start();

    for(auto i = 0u; i < source_mesh_->vertex_data->count(); ++i) {
        smlt::Vec3 v = *(smlt::Vec3*) p;

        v = fast_rotate(v, q);
        v.y = FLOOR_PLANE;

        mesh_->vertex_data->position(v);
        mesh_->vertex_data->diffuse(c);
        mesh_->vertex_data->move_next();

        p += source_mesh_->vertex_data->vertex_specification().stride();
    }

    mesh_->vertex_data->done();
}

void ShadowCaster::late_update(float) {
    auto node = dynamic_cast<smlt::StageNode*>(organism.get());
    bool visible = node->is_visible();
    actor_->set_visible(visible);

    if(!visible) {
        return;
    }

    if(mode_ == SHADOW_MODE_COMPLEX) {
        update_vertices();
    }

    auto pos = node->absolute_position();

    /* We basically want the shadow to be 100% at the ground level
         * and to gradually shrink to be non-existant at about 60.0f above */
    const float y = 0.01f;
    auto centre_pos = smlt::Vec3(pos.x, y, pos.z);

    actor_->move_to(centre_pos);
}

