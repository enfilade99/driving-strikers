#include <malloc.h>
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

#include <simulant/utils/dreamcast.h>

#ifdef __DREAMCAST__
#include <simulant/platforms/dreamcast/profiler.h>
#endif

#define PROFILE 0

#include "game.h"
#include "base/netconnect.h"
#include "../behaviours/physics.h"
#include "../options.h"
#include "../constants.h"
#include "../input.h"
#include "../behaviours/car.h"
#include "../behaviours/sphere_car.h"
#include "../behaviours/ball.h"
#include "../behaviours/camera.h"
#include "../behaviours/controllers/ai.h"
#include "../behaviours/shadow_caster.h"
#include "game_lobby.h"
#include "../networking/network_manager.h"
#include "../networking/server.h"
#include "../networking/client.h"
#include "stadiums.h"
#include "../networking/http/client.h"
#include "../dc99_server.h"
#include "../voice.h"
#include "../dc99_debug.h"
#include "vmu_screen.h"

/* Broadcast snapshots X times per second */
#define NETWORK_SNAPSHOT_RATE (1.0f / 22.0f)

/* How often the client input is sent */
#define INPUT_SNAPSHOT_RATE (1.0f / 30.0f)

#define INTERPOLATE 0
#define INTERPOLATE_PACKETS 2

#ifdef __DREAMCAST__
const static bool USE_DYNAMIC_LIGHTING = false;
#else
const static bool USE_DYNAMIC_LIGHTING = false;
#endif

#ifdef __DREAMCAST__
#define MEMORY_CHECKPOINT() \
    do { auto _app = smlt::get_platform(); \
S_DEBUG("\nFREE: {0} vs {1} ({2}:{3})\n\n", _app->available_ram_in_bytes(), _app->available_vram_in_bytes(), __FILE__, __LINE__); } while(0)
#else
#define MEMORY_CHECKPOINT()
#endif

static bool STAT_BAR_ENABLED = false;
static int DC99_STAT_LEVEL = 0;   /* DC99: cheat once = retail red bar only, twice = + readout, three times = + profiler */
static CollisionFilter CONTACT_FILTER;

void enable_stat_bar() {
    STAT_BAR_ENABLED = true;
    if(DC99_STAT_LEVEL < 3) ++DC99_STAT_LEVEL;
}

static smlt::RandomGenerator& rgen() {
    static smlt::RandomGenerator gen(time(NULL));
    return gen;
}

template<typename T>
bool is_later_sequence_number(const T& current, const T& next) {
    /* This function takes the last sequence number received from a packet, and the
     * one from a recently received packet and returns true if the next on is "greater than" the last
     * one - but this handles overflows gracefully. T should be unsigned! */
    /* DC99: the subtraction has to be done in T's own width or it never wraps */
    return T(next - current) != 0 && T(next - current) < T(T(1) << (sizeof(T) * 8 - 1));
}

struct LevelState {
    // COLOUR MESH
    smlt::SubMeshPtr COLOUR_MESH[8] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};

    // FLIPBOOK
    struct SubMeshState {
        smlt::SubMeshPtr submesh;
        float t = 0.0f;
        int frame = 0;

        int rows = 1;
        int columns = 1;
        int num_frames = 1;
        float uvx = 1;
        float uvy = 1;
        float rate = 1;
    };

    std::vector<SubMeshState> TORCH_FIRE_MESHES;
    std::vector<SubMeshState> PLACEHOLDER_MESHES;

    // SCROLLING
    struct ScrollState {
        smlt::SubMeshPtr submesh;
        float t = 0.0f;
        float last_u_offset = 0.0f;
        float last_v_offset = 0.0f;
    };

    std::vector<ScrollState> SCROLL_STATES;

    // SHADOWS
    // smlt::MeshPtr shadow_identity;
};

void scroll_uvs(LevelState::ScrollState* state, float u_offset, float v_offset, float dt) {

    if(!state->submesh) {
            return;
    }

    state->t += dt;
    auto mesh = state->submesh->mesh.get();

#ifdef __DREAMCAST__
    /* DC99: don't rewrite the model every frame, just tell the renderer how far to
     * move the texture (see the fast path in tools/patch_engine.py) */
    if(state->submesh->type() == smlt::SUBMESH_TYPE_RANGED && state->submesh->vertex_range_count()) {
        auto& list = mesh->vertex_data->dc99_scroll;
        const uint32_t first = state->submesh->vertex_ranges()->start;
        auto it = list.begin();
        while(it != list.end() && it->first != first) ++it;
        if(it == list.end()) it = list.insert(list.end(), {first, 0.0f, 0.0f});
        /* whole repeats look the same: keep the numbers small and precise */
        it->u = u_offset - __builtin_floorf(u_offset);
        it->v = v_offset - __builtin_floorf(v_offset);
        state->last_u_offset = u_offset;
        state->last_v_offset = v_offset;
        return;
    }
#endif

    /* Manipulate the UVs */
    if(state->submesh->type() == smlt::SUBMESH_TYPE_INDEXED) {
        for(auto idx: state->submesh->index_data->all()) {
            const smlt::Vec2* uv = mesh->vertex_data->texcoord0_at<smlt::Vec2>(idx);
            float u = uv->x - state->last_u_offset;
            float v = uv->y - state->last_v_offset;

            u += u_offset;
            v += v_offset;

            mesh->vertex_data->move_to(idx);
            mesh->vertex_data->tex_coord0(u, v);
            mesh->vertex_data->tex_coord1(u, v);
            mesh->vertex_data->move_next();
        }
    } else {
        auto spec = mesh->vertex_data->vertex_specification();
        auto uv_offset = spec.texcoord0_offset();
        auto stride = spec.stride();
        uint8_t* const data = mesh->vertex_data->data();

        for(std::size_t i = 0; i < state->submesh->vertex_range_count(); ++i) {
            auto range = state->submesh->vertex_ranges() + i;

            for(std::size_t j = 0; j < range->count; ++j) {
                /* Here be dragons, directly manipulate the mesh */
                uint8_t* const ptr = data + (stride * (range->start + j)) + uv_offset;

                *((float*) ptr) += u_offset - state->last_u_offset;
                *((float*) ptr + 1) += v_offset - state->last_v_offset;
            }
        }
    }

    state->last_u_offset = u_offset;
    state->last_v_offset = v_offset;

    mesh->vertex_data->done();
}

void flipbook_uvs(std::vector<LevelState::SubMeshState> &submesh_state, const float dt) {
    for(auto& state: submesh_state) {
        auto& submesh = state.submesh;

        state.t += dt;
        if(state.t > state.rate) {
            state.frame = (state.frame + 1) % state.num_frames;
            state.t = 0.0f;
        }

        float x0 = state.uvy * (state.frame % state.columns);
        float y0 = (state.frame / state.columns) * state.uvx;

        float x1 = x0 + state.uvy;
        float y1 = y0 + state.uvx;

        auto mesh = submesh->mesh.get();
        if(!mesh || submesh->vertex_range_count() == 0) {
            return;
        }

        auto it = submesh->vertex_ranges();
        for(std::size_t i = 0; i < submesh->vertex_range_count(); ++i, ++it) {
            mesh->vertex_data->move_to(it->start);

            /* Each fire is two triangles of 3 vertices */
            if(it->count % 6 != 0) {
                continue;
            }

            for(std::size_t j = 0; j < it->count; j += 6) {
                mesh->vertex_data->move_to(it->start + j);
                mesh->vertex_data->tex_coord0(x0, y0);
                mesh->vertex_data->move_next();

                mesh->vertex_data->tex_coord0(x0, y1);
                mesh->vertex_data->move_next();

                mesh->vertex_data->tex_coord0(x1, y0);
                mesh->vertex_data->move_next();

                mesh->vertex_data->tex_coord0(x1, y1);
                mesh->vertex_data->move_next();

                mesh->vertex_data->tex_coord0(x1, y0);
                mesh->vertex_data->move_next();

                mesh->vertex_data->tex_coord0(x0, y1);
                mesh->vertex_data->move_next();
            }
        }
    }
}

void post_load_holiday(LevelState* state, GameScene* scene, smlt::StagePtr stage) {
    smlt::Path stadium_propsAlpha_filename = "assets/models/stadium0/Alpha.dcm";
    smlt::Path stadium_propsAdditive_filename = "assets/models/stadium0/Additive.dcm";
    smlt::Path stadium_propsPoster_filename = "assets/models/stadium0/MeshStadiumPropsPoster.dcm";
    smlt::Path stadium_propsSkyFront_filename = "assets/models/stadium0/MeshStadiumSkyFront.dcm";
    smlt::Path stadium_propsLaserWall_filename = "assets/models/stadium0/MeshStadiumLaserWall.dcm";

    smlt::MeshLoadOptions opts;
    opts.cull_mode = smlt::CULL_MODE_NONE;
    opts.override_texture_extension = ".dtex";

    // Alpha
    auto stadiumPropsAlpha_mesh = stage->assets->new_mesh_from_file(stadium_propsAlpha_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh_alpha(stadiumPropsAlpha_mesh, smlt::BlendType::BLEND_ALPHA, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, true);
    auto actorAlpha = stage->new_actor_with_mesh(stadiumPropsAlpha_mesh);
    actorAlpha->set_render_priority(10);

    // Additive
    auto stadiumPropsAdditive_mesh = stage->assets->new_mesh_from_file(stadium_propsAdditive_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh_alpha(stadiumPropsAdditive_mesh, smlt::BlendType::BLEND_ADD, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, true);
    auto actorAdditive = stage->new_actor_with_mesh(stadiumPropsAdditive_mesh);
    actorAdditive->set_render_priority(20);

    // Rotating Billboard (poster)
    auto stadiumPropsPoster_mesh = stage->assets->new_mesh_from_file(stadium_propsPoster_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh(stadiumPropsPoster_mesh);
    stadiumPropsPoster_mesh->set_diffuse(smlt::Colour::WHITE);
    scene->propsPoster_ = stage->new_actor_with_mesh(stadiumPropsPoster_mesh);
    scene->propsPoster_->move_to(smlt::Vec3(121, 0, -96));

    // Scrolling sky (sky foreground layer)
    auto stadiumPropsSkyFront_mesh = stage->assets->new_mesh_from_file(stadium_propsSkyFront_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh_alpha(stadiumPropsSkyFront_mesh, smlt::BlendType::BLEND_ADD, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, true);
    stadiumPropsSkyFront_mesh->set_name("WinterSkyFront");
    auto actorSkyFront = stage->new_actor_with_mesh(stadiumPropsSkyFront_mesh);
    actorSkyFront->set_render_priority(5);

    auto mesh = stage->assets->find_mesh("WinterSkyFront");
    if(mesh) {
        for(auto& submesh: mesh->each_submesh()) {
            if(submesh->material()->name() == "PitchSkyFrontXmas") {
                LevelState::ScrollState scroll_state;
                scroll_state.submesh = submesh.get();
                state->SCROLL_STATES.push_back(scroll_state);
            }
        }
    }

    // Laser wall
    auto stadiumPropsLaserWall_mesh = stage->assets->new_mesh_from_file(stadium_propsLaserWall_filename, smlt::VertexSpecification::DEFAULT, opts);
    stadiumPropsLaserWall_mesh->set_name("LaserWall");
    scene->setup_mesh_alpha(stadiumPropsLaserWall_mesh, smlt::BLEND_ADD);
    auto actorLaserWall = stage->new_actor_with_mesh(stadiumPropsLaserWall_mesh);
    actorLaserWall->set_render_priority(21);

    mesh = stage->assets->find_mesh("LaserWall");
    if(mesh) {
         for(auto& submesh: mesh->each_submesh()) {
             if(submesh->material()->name() == "PitchWallXmas") {
                    LevelState::ScrollState scroll_state;
                    scroll_state.submesh = submesh.get();
                    state->SCROLL_STATES.push_back(scroll_state);
             }
         }
     }

    // Snow particles
    auto script = stage->assets->new_particle_script_from_file("assets/particles/snow.spart");
    auto ps = stage->new_particle_system(script);
    ps->move_to(0, 100, 0);
    ps->set_cullable(false);
}

void update_holiday(LevelState* state, GameScene* scene, smlt::StagePtr stage, float dt) {
    const float SPEED_0 = 0.2f * dt;
    const float SPEED_1 = SPEED_0 * 4;

    float v_offset_0 = state->SCROLL_STATES[0].last_v_offset;
    v_offset_0 += SPEED_0;

    float v_offset_1 = state->SCROLL_STATES[1].last_v_offset;
    v_offset_1 -= SPEED_1;

    scroll_uvs(&state->SCROLL_STATES[0], 0.0f, v_offset_0, dt);
    scroll_uvs(&state->SCROLL_STATES[1], 0.0f, v_offset_1, dt);
}

void post_load_beach(LevelState* state, GameScene* scene, smlt::StagePtr stage) {
    smlt::Path stadium_propsAlpha_filename = "assets/models/stadium1/Alpha.dcm";
    smlt::Path stadium_propsAdditive_filename = "assets/models/stadium1/Additive.dcm";

    // Transparent meshes
    smlt::MeshLoadOptions opts;
    opts.cull_mode = smlt::CULL_MODE_NONE;
    opts.override_texture_extension = ".dtex";

    auto stadiumPropsAlpha_mesh = stage->assets->new_mesh_from_file(stadium_propsAlpha_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh_alpha(stadiumPropsAlpha_mesh, smlt::BlendType::BLEND_ALPHA, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, true);

    auto actorAlpha = stage->new_actor_with_mesh(stadiumPropsAlpha_mesh);
    actorAlpha->set_render_priority(10);

    auto stadiumPropsAdditive_mesh = stage->assets->new_mesh_from_file(stadium_propsAdditive_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh_alpha(stadiumPropsAdditive_mesh, smlt::BlendType::BLEND_ADD, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, true);
    stadiumPropsAdditive_mesh->set_name("WaterOverlay");
    auto actorAdditive = stage->new_actor_with_mesh(stadiumPropsAdditive_mesh);
    actorAdditive->set_render_priority(20);
    auto mesh = stage->assets->find_mesh("WaterOverlay");
    if(mesh) {
        for(auto& submesh: mesh->each_submesh()) {
            if(submesh->material()->name() == "PitchWaterOverlay") {
                LevelState::ScrollState scroll_state;
                scroll_state.submesh = submesh.get();
                state->SCROLL_STATES.push_back(scroll_state);
            }
        }
    }
}

void update_beach(LevelState* state, GameScene* scene, smlt::StagePtr stage, float dt) {
    const float FREQ = 0.2f;
    const float AMP = 0.3f;

    float u_offset = __builtin_sinf(state->SCROLL_STATES[0].t * FREQ) * AMP;
    //float v_offset = __builtin_sinf((state->SCROLL_STATES[0].t + u_offset) * FREQ) * AMP;

    scroll_uvs(&state->SCROLL_STATES[0], u_offset, 0, dt);
}

void post_load_redhotrocks(LevelState* state, GameScene* scene, smlt::StagePtr stage) {
    smlt::Path stadium_propsAlpha_filename = "assets/models/stadium2/Alpha.dcm";
    smlt::Path stadium_propsAdditive_filename = "assets/models/stadium2/Additive.dcm";

    /* Combined lava fall mesh */
    //smlt::Path stadium_propsLavaFall_filename = "assets/models/stadium2/LavaFall.dcm";

    /* Separate lava fall meshes */
    smlt::Path stadium_propsLavaFall01_filename = "assets/models/stadium2/LavaFall01.dcm";
    smlt::Path stadium_propsLavaFall02_filename = "assets/models/stadium2/LavaFall02.dcm";


    smlt::MeshLoadOptions opts;
    opts.cull_mode = smlt::CULL_MODE_NONE;
    opts.override_texture_extension = ".dtex";

    // Opaque (additional) meshes

    /* Combined lava fall mesh */
    // auto stadiumPropsLavaFall_mesh = stage->assets->new_mesh_from_file(stadium_propsLavaFall_filename, smlt::VertexSpecification::DEFAULT, opts);
    // stadiumPropsLavaFall_mesh->set_name("LavaFall");
    // scene->setup_mesh(stadiumPropsLavaFall_mesh, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, true);
    // auto actorLavaFall = stage->new_actor_with_mesh(stadiumPropsLavaFall_mesh);

    /* Separate lava fall meshes */
    auto stadiumPropsLavaFall01_mesh = stage->assets->new_mesh_from_file(stadium_propsLavaFall01_filename, smlt::VertexSpecification::DEFAULT, opts);
    stadiumPropsLavaFall01_mesh->set_name("LavaFall01");
    scene->setup_mesh(stadiumPropsLavaFall01_mesh, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, true);
    stage->new_actor_with_mesh(stadiumPropsLavaFall01_mesh);

    auto stadiumPropsLavaFall02_mesh = stage->assets->new_mesh_from_file(stadium_propsLavaFall02_filename, smlt::VertexSpecification::DEFAULT, opts);
    stadiumPropsLavaFall02_mesh->set_name("LavaFall02");
    scene->setup_mesh(stadiumPropsLavaFall02_mesh, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, true);
    stage->new_actor_with_mesh(stadiumPropsLavaFall02_mesh);



    // Transparent meshes
    auto stadiumPropsAlpha_mesh = stage->assets->new_mesh_from_file(stadium_propsAlpha_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh_alpha(stadiumPropsAlpha_mesh, smlt::BlendType::BLEND_ALPHA, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, false);
    auto actorAlpha = stage->new_actor_with_mesh(stadiumPropsAlpha_mesh);
    actorAlpha->set_render_priority(10);

    auto stadiumPropsAdditive_mesh = stage->assets->new_mesh_from_file(stadium_propsAdditive_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh_alpha(stadiumPropsAdditive_mesh, smlt::BlendType::BLEND_ADD, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, true);
    auto actorAdditive = stage->new_actor_with_mesh(stadiumPropsAdditive_mesh);
    actorAdditive->set_render_priority(20);

    auto mesh = stage->assets->find_mesh("Stadium");
    for(auto& submesh: mesh->each_submesh()) {
        if(submesh->material()->name() == "PitchVolcanoLavaFluid") {
                LevelState::ScrollState scroll_state;
                scroll_state.submesh = submesh.get();
                state->SCROLL_STATES.push_back(scroll_state);
        }
    }

    /* Combined lava fall mesh */
    // auto fall_mesh = stage->assets->find_mesh("LavaFall");
    // for(auto submesh: fall_mesh->each_submesh()) {
    //     if(submesh->material()->name() == "PitchVolcanoLavaFluid") {
    //             LevelState::ScrollState scroll_state;
    //             scroll_state.submesh = submesh.get();
    //             state->SCROLL_STATES.push_back(scroll_state);
    //     }
    // }

    /* Separate lava fall meshes */
    auto fall_mesh01 = stage->assets->find_mesh("LavaFall01");
    for(auto& submesh: fall_mesh01->each_submesh()) {
        if(submesh->material()->name() == "PitchVolcanoLavaFluid") {
                LevelState::ScrollState scroll_state;
                scroll_state.submesh = submesh.get();
                state->SCROLL_STATES.push_back(scroll_state);
        }
    }

    auto fall_mesh02 = stage->assets->find_mesh("LavaFall02");
    for(auto& submesh: fall_mesh02->each_submesh()) {
        if(submesh->material()->name() == "PitchVolcanoLavaFluid") {
                LevelState::ScrollState scroll_state;
                scroll_state.submesh = submesh.get();
                state->SCROLL_STATES.push_back(scroll_state);
        }
    }

    // Lava glow
    for(auto& submesh: stadiumPropsAdditive_mesh->each_submesh()) {
        if(submesh->material()->name() == "PitchVolcanoGlow")
            state->COLOUR_MESH[0] = submesh.get();
    }

    // Glimmer particles
    auto script = stage->assets->new_particle_script_from_file("assets/particles/glimmer.spart");
    auto ps = stage->new_particle_system(script);
    ps->move_to(0, 0, 0);
    ps->set_cullable(false);
    ps->set_parent(stage);
}

void update_redhotrocks(LevelState* state, GameScene* scene, smlt::StagePtr stage, float dt) {
    const float FREQ = 0.2f;
    const float AMP = 0.3f;
    const float SPEED_0 = 0.25f * dt;

    float u_offset = __builtin_sinf(state->SCROLL_STATES[0].t * FREQ) * AMP;
    float v_offset = __builtin_sinf((state->SCROLL_STATES[0].t + u_offset) * FREQ) * AMP;

    float u_offset_1 = state->SCROLL_STATES[1].last_u_offset;
    float v_offset_1 = state->SCROLL_STATES[1].last_v_offset;
    u_offset_1 -= SPEED_0;

    float u_offset_2 = state->SCROLL_STATES[2].last_u_offset;
    float v_offset_2 = state->SCROLL_STATES[2].last_v_offset;
    u_offset_2 -= SPEED_0;

    // Lava surface
    scroll_uvs(&state->SCROLL_STATES[0], u_offset, v_offset, dt);

    // Falling lava (combined lava fall mesh)
    //scroll_uvs(&state->SCROLL_STATES[1], u_offset_1, v_offset_1, dt);

    // Falling lava (separate lava fall meshes)
    scroll_uvs(&state->SCROLL_STATES[1], u_offset_1, v_offset_1, dt);
    scroll_uvs(&state->SCROLL_STATES[2], u_offset_2, v_offset_2, dt);


    for(auto colourMesh : state->COLOUR_MESH) {
        if(colourMesh && colourMesh->type() == smlt::SUBMESH_TYPE_RANGED) {
            smlt::Colour d = smlt::Colour(1.0f, 1.0f, 1.0f, 1.0f) * rgen().float_in_range(0.75f, 1.0f);
            auto& vdata = colourMesh->mesh->vertex_data;
            auto it = colourMesh->vertex_ranges();
            for(std::size_t i = 0; i < colourMesh->vertex_range_count(); ++i, ++it) {
                vdata->move_to(it->start);
                for(std::size_t j = 0; j < it->count; ++j) {
                    vdata->diffuse(d);
                    vdata->move_next();
                }
                // Don't need to call done() on UV only updates as that just updates the mesh
                // AABB which hasn't changed
            }
        }
        // else {
        //     S_WARN_ONCE("Couldn't find lava glow meshes to update");
        // }
    }

}

void post_load_city(LevelState* state, GameScene* scene, smlt::StagePtr stage) {
    smlt::MeshLoadOptions opts;
    opts.cull_mode = smlt::CULL_MODE_NONE;
    opts.override_texture_extension = ".dtex";

    smlt::Path stadium_propsAlpha_filename = "assets/models/stadium3/Alpha.dcm";
    smlt::Path stadium_propsAdditive_filename = "assets/models/stadium3/Additive.dcm";

    // Transparent meshes
    auto stadiumPropsAlpha_mesh = stage->assets->new_mesh_from_file(stadium_propsAlpha_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh_alpha(stadiumPropsAlpha_mesh, smlt::BlendType::BLEND_ALPHA, smlt::TextureFilter::TEXTURE_FILTER_POINT, false);
    auto actorAlpha = stage->new_actor_with_mesh(stadiumPropsAlpha_mesh);
    actorAlpha->set_render_priority(10);

    auto stadiumPropsAdditive_mesh = stage->assets->new_mesh_from_file(stadium_propsAdditive_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh_alpha(stadiumPropsAdditive_mesh, smlt::BlendType::BLEND_ADD, smlt::TextureFilter::TEXTURE_FILTER_POINT, true);
    auto actorAdditive = stage->new_actor_with_mesh(stadiumPropsAdditive_mesh);
    actorAdditive->set_render_priority(20);

//    state->shadow_identity = stage->assets->new_mesh(smlt::VertexSpecification::DEFAULT);
//    state->shadow_identity->new_submesh_as_rectangle("lights", stage->assets->clone_default_material(), 1.0f, 1.0f);
    //state->shadow_identity->transform_vertices(smlt::Mat4::as_rotation_x(smlt::Degrees(90)));
}

void update_city(LevelState* state, GameScene* scene, smlt::StagePtr stage, float dt) {

}

void post_load_castle(LevelState* state, GameScene* scene, smlt::StagePtr stage) {
    smlt::MeshLoadOptions opts;
    opts.cull_mode = smlt::CULL_MODE_NONE;
    opts.override_texture_extension = ".dtex";

    smlt::Path stadium_propsAdditive_filename = "assets/models/stadiumX/Additive.dcm";
    smlt::Path stadium_cobbleFireAdditive_filename = "assets/models/stadiumX/additiveCobbleFire.dcm";

    S_DEBUG("Loading additive mesh");
    MEMORY_CHECKPOINT();

    auto stadiumPropsAdditive_mesh = stage->assets->new_mesh_from_file(stadium_propsAdditive_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh_alpha(stadiumPropsAdditive_mesh, smlt::BlendType::BLEND_ADD, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, true);
    auto geomAdditive = stage->new_actor_with_mesh(stadiumPropsAdditive_mesh);
    geomAdditive->set_render_priority(20);

    S_DEBUG("Loading fire additive mesh");
    MEMORY_CHECKPOINT();

    auto stadiumCobbleFire_mesh = stage->assets->new_mesh_from_file(stadium_cobbleFireAdditive_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh_alpha(stadiumCobbleFire_mesh, smlt::BlendType::BLEND_ADD, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, true);
    auto geomFire = stage->new_actor_with_mesh(stadiumCobbleFire_mesh);
    geomFire->set_render_priority(30);

    S_DEBUG("Processing torches");
    MEMORY_CHECKPOINT();

    for(auto& submesh: stadiumPropsAdditive_mesh->each_submesh()) {
        if(submesh->material()->name() == "FakeLight0")
            state->COLOUR_MESH[0] = submesh.get();
        if(submesh->material()->name() == "FakeLight1")
            state->COLOUR_MESH[1] = submesh.get();
        if(submesh->material()->name() == "FakeLight2")
            state->COLOUR_MESH[2] = submesh.get();
        if(submesh->material()->name() == "FakeLight3")
            state->COLOUR_MESH[3] = submesh.get();
        if(submesh->material()->name() == "FakeLight4")
            state->COLOUR_MESH[4] = submesh.get();
        if(submesh->material()->name() == "FakeLight5")
            state->COLOUR_MESH[5] = submesh.get();
        if(submesh->material()->name() == "FakeLight6")
            state->COLOUR_MESH[6] = submesh.get();
        if(submesh->material()->name() == "FakeLight7")
            state->COLOUR_MESH[7] = submesh.get();
    }

    for(auto& submesh: stadiumCobbleFire_mesh->each_submesh()) {
        if(submesh->material()->name() == "ParticleFire") {

            LevelState::SubMeshState s;
            s.submesh = submesh.get();
            s.frame = rgen().int_in_range(0, 7);
            s.rows = 8;
            s.columns = 4;
            s.num_frames = s.columns * s.rows;
            s.uvx = 1.0f / s.rows;
            s.uvy = 1.0f / s.columns;
            s.rate = s.uvx * s.uvy * 1.33334f; // hacky: 1 / (8 x 4 = 32) is too fast -> reduce to ~24

            state->TORCH_FIRE_MESHES.push_back(s);
        }
    }

    S_DEBUG("Loading rain");
    MEMORY_CHECKPOINT();

    auto script = stage->assets->new_particle_script_from_file("assets/particles/rain.spart");
    auto ps = stage->new_particle_system(script);
    ps->set_cullable(false);
    ps->move_to(0, 80, 0);

    S_DEBUG("Loading rain drops");
    MEMORY_CHECKPOINT();

    auto script2 = stage->assets->new_particle_script_from_file("assets/particles/rain_drops.spart");
    auto ps2 = stage->new_particle_system(script2);
    ps2->move_to(0, 0.5f, 0);
    ps2->set_cullable(false);
    // ps->set_parent(scene->stage_camera_);
}

void update_castle(LevelState* state, GameScene* scene, smlt::StagePtr stage, float dt) {

    //FIXME: Set diffuse on submeshes does NOT work
    //FIXME: Set diffuse on mesh will modify all submeshes
    //FIXME: Calls to float in range in the same frame will always output the same result
    //TODO: LUT with prefilled lighting intensities
    for(auto torchMesh : state->COLOUR_MESH) {
        if(torchMesh && torchMesh->type() == smlt::SUBMESH_TYPE_RANGED) {
            smlt::Colour d = smlt::Colour(1.0f, 0.3313726f, 0.0607843f, 1.0f) *  rgen().float_in_range(0.5f, 0.7f);
            auto& vdata = torchMesh->mesh->vertex_data;
            auto it = torchMesh->vertex_ranges();
            for(std::size_t i = 0; i < torchMesh->vertex_range_count(); ++i, ++it) {
                vdata->move_to(it->start);
                for(std::size_t j = 0; j < it->count; ++j) {
                    vdata->diffuse(d);
                    vdata->move_next();
                }
                // Don't need to call done() on UV only updates as that just updates the mesh
                // AABB which hasn't changed
            }
        } else {
            S_WARN_ONCE("Couldn't find torch meshes to update");
        }
    }

    //FIXME: Update TORCH_FIRE_MESH uv's / offset
    flipbook_uvs(state->TORCH_FIRE_MESHES, dt);
}

void post_load_skyhigh(LevelState* state, GameScene* scene, smlt::StagePtr stage) {
    smlt::Path stadium_propsAdditive_filename = "assets/models/stadium4/Additive.dcm";
    smlt::Path stadium_propsAdditiveGates_filename = "assets/models/stadium4/AdditiveGates.dcm";
    smlt::Path stadium_propsOpaqueSky_filename = "assets/models/stadium4/OpaqueSky.dcm";

    smlt::MeshLoadOptions opts;
    opts.cull_mode = smlt::CULL_MODE_NONE;
    opts.override_texture_extension = ".dtex";

    // Opaque
    auto stadiumPropsOpaqueSky_mesh = stage->assets->new_mesh_from_file(stadium_propsOpaqueSky_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh(stadiumPropsOpaqueSky_mesh, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, true);
    stage->new_actor_with_mesh(stadiumPropsOpaqueSky_mesh);
    stadiumPropsOpaqueSky_mesh->set_name("SkySphere");

    // Additive
    auto stadiumPropsAdditive_mesh = stage->assets->new_mesh_from_file(stadium_propsAdditive_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh_alpha(stadiumPropsAdditive_mesh, smlt::BlendType::BLEND_ADD, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, true);
    auto actorAdditive = stage->new_actor_with_mesh(stadiumPropsAdditive_mesh);
    actorAdditive->set_render_priority(20);

    // Additive Gates
    auto stadiumPropsAdditiveGates_mesh = stage->assets->new_mesh_from_file(stadium_propsAdditiveGates_filename, smlt::VertexSpecification::DEFAULT, opts);
    scene->setup_mesh_alpha(stadiumPropsAdditiveGates_mesh, smlt::BlendType::BLEND_ADD, smlt::TextureFilter::TEXTURE_FILTER_BILINEAR, true);

    stadiumPropsAdditiveGates_mesh->set_name("SkyHighGates");
    auto actorSkyHighGates = stage->new_actor_with_mesh(stadiumPropsAdditiveGates_mesh);
    actorSkyHighGates->set_render_priority(21);

    auto mesh = stage->assets->find_mesh("SkyHighGates");
    if(mesh) {
        for(auto& submesh: mesh->each_submesh()) {
            if(submesh->material()->name() == "PitchWallBlue") {
                LevelState::ScrollState scroll_state;
                scroll_state.submesh = submesh.get();
                state->SCROLL_STATES.push_back(scroll_state);
            }

            if(submesh->material()->name() == "PitchWallRed") {
                LevelState::ScrollState scroll_state;
                scroll_state.submesh = submesh.get();
                state->SCROLL_STATES.push_back(scroll_state);
            }
        }
    }


    auto skyMesh = stage->assets->find_mesh("SkySphere");
    if(skyMesh)
    {
        for(auto& submesh: skyMesh->each_submesh()) {
            if(submesh->material()->name() == "skyGradient") {
                LevelState::ScrollState scroll_state;
                scroll_state.submesh = submesh.get();
                state->SCROLL_STATES.push_back(scroll_state);
            }
        }
    }

    // // Snow particles
    // auto script = stage->assets->new_particle_script_from_file("assets/particles/snow.spart");
    // auto ps = stage->new_particle_system(script);
    // ps->move_to(0, 100, 0);
}

void update_skyhigh(LevelState* state, GameScene* scene, smlt::StagePtr stage, float dt) {
    const float SPEED_0 = 2.5f * dt;
    const float SPEED_1 = 0.01f * dt;

    //UNITY: scroll x = 7, scroll y = 25
    float v_offset_0 = state->SCROLL_STATES[0].last_v_offset;
    v_offset_0 -= SPEED_0;

    float v_offset_1 = state->SCROLL_STATES[1].last_v_offset;
    v_offset_1 -= SPEED_0;

    float h_offset_2 = state->SCROLL_STATES[2].last_u_offset;
    h_offset_2 += SPEED_1;

    scroll_uvs(&state->SCROLL_STATES[0], 0.0f, v_offset_0, dt);
    scroll_uvs(&state->SCROLL_STATES[1], 0.0f, v_offset_1, dt);
    scroll_uvs(&state->SCROLL_STATES[2], h_offset_2, 0.0f, dt);
}

static struct StadiumConfig {
    unicode name;
    smlt::Path visual_mesh;
    smlt::Path collision_mesh;
    smlt::Path goal_mesh;
    std::function<void (LevelState*, GameScene*, smlt::StagePtr)> post_load;
    std::function<void (LevelState*, GameScene*, smlt::StagePtr, float)> update;
} stadium_configs [] = {
    {"Lapland Village", "assets/models/stadium0/Opaque.dcm", "assets/models/stadium0/MeshCollision.dcm", "assets/models/stadium0/MeshTriggerGoals.obj", &post_load_holiday, &update_holiday},
    {"Blue Sky Beach", "assets/models/stadium1/Opaque.dcm", "assets/models/stadium0/MeshCollision.dcm", "assets/models/stadium0/MeshTriggerGoals.obj", &post_load_beach, &update_beach},
    {"Red Hot Rocks", "assets/models/stadium2/Opaque.dcm", "assets/models/stadium0/MeshCollision.dcm", "assets/models/stadium0/MeshTriggerGoals.obj", &post_load_redhotrocks, &update_redhotrocks},
    {"Moon Light City", "assets/models/stadium3/Opaque.dcm", "assets/models/stadium3/MeshCollision.dcm", "assets/models/stadium0/MeshTriggerGoals.obj", &post_load_city, &update_city},
    {"Cobblestone Castle", "assets/models/stadiumX/opaque.dcm", "assets/models/stadiumX/collision.dcm", "assets/models/stadiumX/goals.obj", &post_load_castle, &update_castle},
    {"Sky High Hoops", "assets/models/stadium4/Opaque.dcm", "assets/models/stadium4/MeshCollision.dcm", "assets/models/stadium4/MeshTriggerGoals.obj", &post_load_skyhigh, &update_skyhigh}
};

const static smlt::Vec3 GRAVITY(0.0f, -50.0f, 0.0f);

GameScene::GameScene(smlt::Window *window):
    smlt::PhysicsScene<GameScene>(window),
    MessageBoxHolder(&overlay_),
    ActionScene<GameScene>(this, &overlay_),
    snapshot_buffer_(this, NETWORK_SNAPSHOT_RATE),
    level_state_(std::make_shared<LevelState>()){

}

void GameScene::load() {
    dc99_doing("loading a match");
#ifdef DC99_TIMING
    struct T { uint64_t f = smlt::TimeKeeper::now_in_us(); ~T() { printf("DC99TIME %6d ms  LOADING THE MATCH\n", int((smlt::TimeKeeper::now_in_us() - f) / 1000)); } } timed_;
#endif
    /* We disable the ping thread to avoid erratic network behaviour, particularly
     * on Dreamcast. */
    set_game_discoverable(false);

    auto options = get_options();


    physics->set_contact_filter(&CONTACT_FILTER);

    std::string ext = ".png";
#if defined(__DREAMCAST__) || defined(DC99_SERVER)
    ext = ".dtex";
#endif

    bool include_special_stage = options->special_stage_unlocked;

    // The xmas stadium is available in network games if the host is on the server
    // so we need to allow loading it if we're a client
    bool force_include_xmas = is_client();
    if(config->chosen_stadium && config->chosen_stadium.value().code == std::string("SHH")) {
        include_special_stage = true;
    }
    auto stadiums = load_stadiums(force_include_xmas, include_special_stage);

    std::vector<unicode> available_stadiums;
    S_INFO("Available stadiums:");
    for(auto& stadium: stadiums) {
        S_INFO("{0}", stadium.name);
        available_stadiums.push_back(stadium.name);
    }

    smlt::cr_yield();

    /* Markers */
    smlt::Path player_triangle_red = _F("assets/textures/triangle_red{0}").format(ext);
    smlt::Path player_triangle_yellow = _F("assets/textures/triangle_yellow{0}").format(ext);
    smlt::Path player_triangle_blue = _F("assets/textures/triangle_blue{0}").format(ext);
    smlt::Path player_triangle_green = _F("assets/textures/triangle_green{0}").format(ext);

    /* Shadow Maps */
    smlt::Path ball_shadow = _F("assets/textures/shadow{0}").format(ext);
    smlt::Path car_shadow = _F("assets/models/celica/celica-shadow{0}").format(ext);
    smlt::Path ball_ring = _F("assets/textures/ring{0}").format(ext);

    /* Audio */
    smlt::Path horn_sound = "assets/audio/horn.wav";
    smlt::Path airhorn_sound = "assets/audio/airhorn.wav";
    smlt::Path explode_sound = "assets/audio/explode.wav";
    smlt::Path crash_sound = "assets/audio/crash.wav";
    smlt::Path whistle_sound = "assets/audio/whistle.wav";
    smlt::Path ball_sound = "assets/audio/ball.wav";
    smlt::Path boost_sound = "assets/dc99/boost.wav";  // DC99: not on retail disc

    /* Set up the cars! */
    smlt::MeshLoadOptions opts;

    smlt::VertexSpecification vspec = smlt::VertexSpecification::DEFAULT;
    vspec.texcoord1_attribute = smlt::VERTEX_ATTRIBUTE_NONE;

    smlt::VertexSpecification cvspec = smlt::VertexSpecification(smlt::VERTEX_ATTRIBUTE_3F, smlt::VERTEX_ATTRIBUTE_3F);

#if defined(__DREAMCAST__) || defined(DC99_SERVER)
    opts.override_texture_extension = ".dtex";
#endif

    stage_ = new_stage(smlt::PARTITIONER_NULL);
    auto camera = stage_camera_ = stage_->new_camera();

#ifndef __DREAMCAST__
    /* We never want forced widescreen on other platforms as
     * it should be detectable */
    options->widescreen = false;
#endif

    camera->set_perspective_projection(
        smlt::Degrees(75.0f),
        options->widescreen ? 16.0f / 9.0f : window->aspect_ratio(),
        5.0f, 2000.0f
    );

    camera->move_to(smlt::Vec3(0, 60, 100) * CameraBehaviour::distance());

    window->set_audio_listener(stage_camera_);

    pipeline_ = compositor->render(stage_, camera);
    pipeline_->viewport->set_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 1.0f));
    pipeline_->set_clear_flags(smlt::BUFFER_CLEAR_ALL);
    link_pipeline(pipeline_);

    stage_->assets->new_particle_script_from_file("assets/particles/ball_explode.spart", smlt::GARBAGE_COLLECT_NEVER)->set_name("ExplodeBall");
    smlt::cr_yield();

    stage_->assets->new_particle_script_from_file("assets/particles/teleport.spart", smlt::GARBAGE_COLLECT_NEVER)->set_name("Teleport");
    smlt::cr_yield();

    stage_->assets->new_sound_from_file(horn_sound, smlt::SoundFlags(), smlt::GARBAGE_COLLECT_NEVER)->set_name("Horn");
    smlt::cr_yield();

    stage_->assets->new_sound_from_file(airhorn_sound, smlt::SoundFlags(), smlt::GARBAGE_COLLECT_NEVER)->set_name("Airhorn");
    smlt::cr_yield();

    stage_->assets->new_sound_from_file(ball_sound, smlt::SoundFlags(), smlt::GARBAGE_COLLECT_NEVER)->set_name("Ball");
    smlt::cr_yield();

    stage_->assets
        ->new_sound_from_file(boost_sound, smlt::SoundFlags(),
                              smlt::GARBAGE_COLLECT_NEVER)
        ->set_name("Boost");
    smlt::cr_yield();

    stage_->assets
        ->new_sound_from_file(explode_sound, smlt::SoundFlags(),
                              smlt::GARBAGE_COLLECT_NEVER)
        ->set_name("Explode");
    smlt::cr_yield();

    stage_->assets->new_sound_from_file(crash_sound, smlt::SoundFlags(), smlt::GARBAGE_COLLECT_NEVER)->set_name("Crash");
    smlt::cr_yield();

    stage_->assets->new_sound_from_file(whistle_sound, smlt::SoundFlags(), smlt::GARBAGE_COLLECT_NEVER)->set_name("Whistle");
    smlt::cr_yield();

    stage_->assets->new_texture_from_file(ball_shadow, smlt::GARBAGE_COLLECT_NEVER)->set_name("BallShadow");
    smlt::cr_yield();

    stage_->assets->new_texture_from_file(car_shadow, smlt::GARBAGE_COLLECT_NEVER)->set_name("CarShadow");
    smlt::cr_yield();

    auto ball_ring_tex = stage_->assets->new_texture_from_file(ball_ring, smlt::GARBAGE_COLLECT_NEVER);
    smlt::cr_yield();

    auto ball_ring_mesh = stage_->assets->new_mesh(smlt::VertexSpecification::DEFAULT);
    auto ball_ring_mat = stage_->assets->new_material_from_texture(ball_ring_tex);
    ball_ring_mat->set_blend_func(smlt::BLEND_ALPHA);
    ball_ring_mesh->new_submesh_as_rectangle("ring", ball_ring_mat, 250.0f, 250.0f);
    ball_ring_mesh->transform_vertices(smlt::Mat4::as_rotation_x(smlt::Degrees(90.0f)));
    ball_explode_ring_ = stage_->new_actor_with_mesh(ball_ring_mesh);
    ball_explode_ring_->set_visible(false);
    ball_explode_ring_->set_render_priority(smlt::RENDER_PRIORITY_FOREGROUND);

    countdown_ = stage_->assets->new_sound_from_file("assets/audio/countdown.wav");
    countdown_->set_name("Countdown");
    smlt::cr_yield();

    auto mat = stage_->assets->new_material_from_file(smlt::Material::BuiltIns::DIFFUSE_ONLY);
    smlt::cr_yield();

    /* Choose a random stadium to configure */

    unicode chosen_stadium = (config->chosen_stadium) ?
        config->chosen_stadium.value().name : rgen().choice(available_stadiums);

    auto stadium_config = *std::find_if(
        std::begin(stadium_configs),
        std::end(stadium_configs),
        [chosen_stadium](const struct StadiumConfig& elem) -> bool {
            return elem.name == chosen_stadium;
        }
    );

    auto it = std::find_if(stadiums.begin(), stadiums.end(), [&](const Stadium& s) -> bool {
        return s.name == chosen_stadium;
    });

    assert(it != stadiums.end());
    stadium_info_ = *it;

    smlt::cr_yield();

    // Load the Stadium opaque mesh
    auto stadium_mesh = stage_->assets->new_mesh_from_file(stadium_config.visual_mesh, vspec, opts);
    assert(stadium_mesh);
    smlt::cr_yield();

    setup_mesh(stadium_mesh);
    stadium_mesh->set_name("Stadium");
    smlt::cr_yield();

    /* Load the goal mesh for collisions */
    goal_mesh_ = stage_->assets->new_mesh_from_file(stadium_config.goal_mesh, cvspec);
    smlt::cr_yield();

    auto goal_a_bounds = goal_mesh_->find_submesh("GoalTeamA")->aabb();
    auto goal_b_bounds = goal_mesh_->find_submesh("GoalTeamB")->aabb();

    /* For ease, Team A always shoots right, and Team B always shoots left */
    if(goal_a_bounds.centre().x > goal_b_bounds.centre().x) {
        std::swap(goal_a_bounds, goal_b_bounds);
    }

    teams_[TEAM_A].name = config->first_club.name;
    teams_[TEAM_A].goal_bounds = goal_a_bounds;
    teams_[TEAM_A].target_goal_bounds = goal_b_bounds;
    teams_[TEAM_A].direction = smlt::Vec3::RIGHT;
    teams_[TEAM_A].stats.goals = 0;

    teams_[TEAM_B].name = config->second_club.name;
    teams_[TEAM_B].goal_bounds = goal_b_bounds;
    teams_[TEAM_B].target_goal_bounds = goal_a_bounds;
    teams_[TEAM_B].direction = -smlt::Vec3::RIGHT;
    teams_[TEAM_B].stats.goals = 0;

    auto stadium = stage_->new_actor_with_mesh(stadium_mesh);
    smlt::cr_yield();
    stadium->move_to(smlt::Vec3(0, 0.0f, 0.0f));

    auto stadium_collision_mesh = stage_->assets->new_mesh_from_file(stadium_config.collision_mesh, cvspec);
    smlt::cr_yield();
    assert(stadium_collision_mesh);

    auto sbody = stadium->new_behaviour<smlt::behaviours::StaticBody>(physics);
    sbody->add_mesh_collider(
        stadium_collision_mesh, smlt::behaviours::PhysicsMaterial::IRON, STADIUM_KIND);
    smlt::cr_yield();

    /* Call the post load function */
    if(stadium_config.post_load) {
        stadium_config.post_load(level_state_.get(), this, stage_);
        smlt::cr_yield();
    }

    map_update_connection_ = app->signal_update().connect(
        std::bind(stadium_config.update, level_state_.get(), this, stage_, std::placeholders::_1));

    auto filter = smlt::TEXTURE_FILTER_POINT;
#ifndef __DREAMCAST__
    //filter = smlt::TEXTURE_FILTER_TRILINEAR;
#endif

    car_body_ = stage_->assets->new_mesh_from_file("assets/models/celica/celica.dcm", vspec, opts);
    smlt::cr_yield();
    setup_mesh(car_body_, filter, true, true);
    smlt::cr_yield();

    auto second_material = stage_->assets->clone_material(car_body_->first_submesh()->material());
    smlt::TextureFlags flags;

    flags.filter = filter;

    auto first_texture = stage_->assets->new_texture_from_file(
        "assets/models/celica/celica" + config->first_club.skin_suffix + ext, flags);
    first_texture->flush();
    smlt::cr_yield();

    auto second_texture = stage_->assets->new_texture_from_file(
        "assets/models/celica/celica" + config->second_club.skin_suffix + ext, flags);
    second_texture->flush();
    smlt::cr_yield();

    car_body_->first_submesh()->material()->set_diffuse_map(first_texture);
    car_body_->first_submesh()->material()->pass(0)->set_shininess(128.0f);

    second_material->set_diffuse_map(second_texture);
    car_body_->first_submesh()->set_material_at_slot(smlt::MATERIAL_SLOT1, second_material);

/*
    auto car_body = stage->assets->new_mesh(smlt::VertexSpecification::DEFAULT);
    car_body->new_submesh_as_box("body", mat, 1.75f, 1.5f, 3.5f);
    car_body->set_diffuse(smlt::Colour::RED); */

    car_wheel_ = stage_->assets->new_mesh_from_file("assets/models/celica/celica-wheel.dcm", vspec, opts);
    smlt::cr_yield();
    setup_mesh(car_wheel_);

    smlt::cr_yield();

    /*
    auto car_wheel = stage->assets->new_mesh(smlt::VertexSpecification::DEFAULT);
    car_wheel->new_submesh_as_sphere("wheel", mat, profile.wheel_radius * 2.0f, 10, 10);
    car_wheel->set_diffuse(smlt::Colour::YELLOW); */

    auto ball_mesh = stage_->assets->new_mesh_from_file("assets/models/ball/mesh.dcm", vspec, opts);
    smlt::cr_yield();
    setup_mesh(ball_mesh, smlt::TEXTURE_FILTER_BILINEAR, true, true);

    smlt::cr_yield();

    ball_ = stage_->new_actor_with_mesh(ball_mesh);
    ball_->move_to(0, ball_mesh->aabb().max_dimension() * 0.5f, 0.0f);
    ball_->new_behaviour<BallBehaviour>(
        stage_->debug,
        physics, this, ball_mesh
    );

    if(is_server()) {
        /* Relay ball sound effects to the clients */
        using namespace std::placeholders;
        auto conn = ball_->signal_sound_played().connect([=](smlt::SoundPtr sound, smlt::AudioRepeat, smlt::DistanceModel) {
            relay_sound_effect(netmsg::SOUND_EFFECT_SOURCE_BALL, sound);
        });
        sound_connections_.push_back(conn);
    }

    /*auto follower = camera->new_behaviour<smlt::behaviours::SmoothFollow>();
    follower->set_target(cars_[0]);
    follower->set_follow_height(5.0f);
    follower->set_follow_distance(20.0f);*/

    camera->new_behaviour<CameraBehaviour>(
        ball_, &cars_[0]
    );

    overlay_ = new_stage();
    auto overlay_cam = overlay_->new_camera_for_ui();
    link_pipeline(compositor->render(overlay_, overlay_cam));

    setup_controllers();

    smlt::cr_yield();

    physics->set_gravity(GRAVITY);

    const int height_label = window->height() - (20 * ui_scale());

    const bool ui_wide = options->widescreen;

    score_label_ = overlay_->ui->new_widget_as_label("0 - 0");
    score_label_->set_padding(4, 4, 2, 2);
    score_label_->set_anchor_point(0.5, 1.0f);

    int score_width = 76 * ui_scale();
    int score_height = 26 * ui_scale();

    if(ui_wide) {
        score_width = float(score_width) * (4.0 / 3.0);
        score_height = 20 * ui_scale();
    }

    score_label_->resize(score_width, score_height);

    score_label_->move_to(window->width() * 0.5f, height_label);
    score_label_->set_background_colour(smlt::Colour::from_bytes(41, 92, 233, 255));
    score_label_->set_text_colour(smlt::Colour::WHITE);
    score_label_->set_border_colour(smlt::Colour::NONE);
    score_label_->set_border_width(0);
    score_label_->set_font("UbuntuMono", 18 * ui_scale(), smlt::FONT_WEIGHT_BOLD);

    smlt::cr_yield();

    team_a_label_ = overlay_->ui->new_widget_as_label(config->first_club.initials.str());
    team_a_label_->set_padding(4, 4, 2, 2);
    team_a_label_->set_anchor_point(1.0, 1.0f);

    if(ui_wide == false) {
        team_a_label_->resize(48 * ui_scale(), 26 * ui_scale());
    } else {
        team_a_label_->resize(36 * ui_scale(), 20 * ui_scale());
    }

    team_a_label_->move_to(
        score_label_->position().x - (score_label_->aabb().width() * 0.5f),
        height_label
    );
    team_a_label_->set_background_colour(config->first_club.primary_colour);
    team_a_label_->set_text_colour(config->first_club.text_colour);
    team_a_label_->set_border_width(0);
    team_a_label_->set_font("UbuntuMono", 18 * ui_scale(), smlt::FONT_WEIGHT_BOLD);

    smlt::cr_yield();

    team_b_label_ = overlay_->ui->new_widget_as_label(config->second_club.initials.str());
    team_b_label_->set_anchor_point(0.0, 1.0f);
    team_b_label_->move_to(
        score_label_->position().x + (score_label_->aabb().width() * 0.5f),
        height_label
    );
    team_b_label_->set_padding(4, 4, 2, 2);
    team_b_label_->set_background_colour(config->second_club.primary_colour);
    team_b_label_->set_text_colour(config->second_club.text_colour);

    if(ui_wide == false) {
        team_b_label_->resize(48 * ui_scale(), 26 * ui_scale());
    } else {
        team_b_label_->resize(36 * ui_scale(), 20 * ui_scale());
    }

    team_b_label_->set_border_width(0);
    team_b_label_->set_font("UbuntuMono", 18 * ui_scale(), smlt::FONT_WEIGHT_BOLD);

    smlt::cr_yield();

    time_label_ = overlay_->ui->new_widget_as_label("00:00");
    time_label_->set_padding(4, 4, 2, 2);
    time_label_->set_border_width(0);
    time_label_->set_anchor_point(1.0f, 1.0f);
    if(ui_wide == false) {
        time_label_->resize(-1, 26 * ui_scale());
    } else {
        time_label_->resize(-1, 20 * ui_scale());
    }

    //time_label_->move_to(30, height_label);
    time_label_->move_to(team_a_label_->transformed_aabb().min().x, height_label);
    time_label_->set_background_colour(smlt::Colour::from_bytes(255, 214, 50, 255));
    time_label_->set_text_colour(smlt::Colour::BLACK);
    time_label_->set_font("UbuntuMono", 18 * ui_scale(), smlt::FONT_WEIGHT_BOLD);

    smlt::cr_yield();

    auto countdown_image_tex = overlay_->assets->new_texture_from_file(_F("assets/ui/Numerical_256{0}").format(ext));
    countdown_image_ = overlay_->ui->new_widget_as_image(countdown_image_tex);
    countdown_image_->set_anchor_point(0.5f, 0.5f);
    countdown_image_->move_to(window->width() * 0.5f, window->height() * 0.5f);
    countdown_image_->set_visible(false);
    countdown_image_->set_background_image_source_rect(
        smlt::ui::UICoord(128, 192), smlt::ui::UICoord(64, 64)
    );

    countdown_image_->resize(64 * ui_scale(), 64 * ui_scale());

    smlt::cr_yield();

    title_ = overlay_->ui->new_widget_as_label(stadium_config.name);
    title_->set_text(title_->text().upper());
    title_->set_text_colour((config->chosen_stadium) ? config->chosen_stadium.value().font_colour : smlt::Colour::WHITE);
    title_->set_font("Kanit", 64 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    title_->set_anchor_point(1.0f, 0.0f);
    title_->set_padding(0);
    title_->set_border_width(0);
    title_->move_to(window->width() - (32 * ui_scale()), 32 * ui_scale());
//    title_->set_visible(false);
//    score_label_->set_visible(false);
//    time_label_->set_visible(false);
//    team_a_label_->set_visible(false);
//    team_b_label_->set_visible(false);

    smlt::cr_yield();

    if(touch_mode_enabled() && !config->auto_mode) {
        auto pause_tex = overlay_->assets->new_texture_from_file("assets/ui/pause.png");
        pause_button_ = overlay_->ui->new_widget_as_image(pause_tex);
        pause_button_->resize(26 * ui_scale(), 26 * ui_scale());
        pause_button_->set_anchor_point(0.0f, 1.0f);
        pause_button_->move_to(20 * ui_scale(), height_label);
        pause_button_->signal_clicked().connect([=]() {
            show_pause_menu();
        });
        pause_button_->set_visible(false);
    }

    /* Construct the pause menu for the first time */
    pause_menu_ = overlay_->ui->new_widget_as_frame("");
    pause_menu_->set_space_between(8 * ui_scale());
    pause_menu_->set_border_colour(smlt::Colour::NONE);
    pause_menu_->set_border_width(0);
    pause_menu_->set_foreground_colour(smlt::Colour::NONE);
    pause_menu_->set_background_colour(smlt::Colour(0.0, 0.0, 0.0, 0.35f));

    resume_item_ = overlay_->ui->new_widget_as_button(_T("RESUME"));
    resume_item_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);

    quit_item_ = overlay_->ui->new_widget_as_button(_T("QUIT"));
    quit_item_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);

    resume_item_->set_focus_next(quit_item_);
    quit_item_->set_focus_previous(resume_item_);

    resume_item_->signal_clicked().connect([=]() {
        hide_pause_menu();
    });

    quit_item_->signal_clicked().connect(std::bind(&GameScene::quit_match, this));

    smlt::cr_yield();

    notification_item_ = overlay_->ui->new_widget_as_label("");
    notification_item_->set_opacity(0.0f);
    notification_item_->set_padding(8);
    notification_item_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BOLD);
    notification_item_->set_anchor_point(0.5f, 0.5f);
    notification_item_->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.5f));
    notification_item_->move_to(window->width() * 0.5f, window->height() * (2.0f / 3.0f));

    auto selector = overlay_->assets->new_texture_from_file(_F("assets/ui/selector{0}").format(ext));

    for(auto& item: {resume_item_, quit_item_}) {
        item->resize(256, -1);
        item->set_padding(4);
        item->set_background_colour(smlt::Colour::NONE);
        item->set_border_colour(smlt::Colour::NONE);
        item->set_border_width(0);

        item->signal_focused().connect([=]() {
            if(!touch_mode_enabled()) {
                item->set_background_image(selector);
                item->set_background_colour(smlt::Colour::WHITE);
            }
        });

        item->signal_blurred().connect([=]() {
            item->set_background_colour(smlt::Colour::NONE);
        });
    }

    smlt::cr_yield();

    pause_menu_->pack_child(resume_item_);
    pause_menu_->pack_child(quit_item_);
    pause_menu_->set_anchor_point(0.5f, 0.5f);
    pause_menu_->move_to(window->width() / 2, window->height() / 2);
    pause_menu_->set_visible(false);

    smlt::cr_yield();

    auto triangle_mesh = stage_->assets->new_mesh(vspec, smlt::GARBAGE_COLLECT_NEVER)->set_name_and_get("Triangle");

    auto triangle_tex = stage_->assets->new_texture_from_file(player_triangle_yellow);
    auto triangle_mat = stage_->assets->new_material_from_texture(triangle_tex);
    triangle_mat->pass(0)->set_blend_func(smlt::BLEND_ALPHA);
    triangle_mat->pass(0)->set_cull_mode(smlt::CULL_MODE_NONE);

    auto sm = triangle_mesh->new_submesh_as_rectangle("Triangle", triangle_mat, 3.5, 3.5);
    sm->set_material_at_slot(smlt::MATERIAL_SLOT0, triangle_mat);

    triangle_tex = stage_->assets->new_texture_from_file(player_triangle_red);
    triangle_mat = stage_->assets->new_material_from_texture(triangle_tex);
    triangle_mat->pass(0)->set_blend_func(smlt::BLEND_ALPHA);
    triangle_mat->pass(0)->set_cull_mode(smlt::CULL_MODE_NONE);
    sm->set_material_at_slot(smlt::MATERIAL_SLOT1, triangle_mat);

    triangle_tex = stage_->assets->new_texture_from_file(player_triangle_blue);
    triangle_mat = stage_->assets->new_material_from_texture(triangle_tex);
    triangle_mat->pass(0)->set_blend_func(smlt::BLEND_ALPHA);
    triangle_mat->pass(0)->set_cull_mode(smlt::CULL_MODE_NONE);
    sm->set_material_at_slot(smlt::MATERIAL_SLOT2, triangle_mat);

    triangle_tex = stage_->assets->new_texture_from_file(player_triangle_green);
    triangle_mat = stage_->assets->new_material_from_texture(triangle_tex);
    triangle_mat->pass(0)->set_blend_func(smlt::BLEND_ALPHA);
    triangle_mat->pass(0)->set_cull_mode(smlt::CULL_MODE_NONE);
    sm->set_material_at_slot(smlt::MATERIAL_SLOT3, triangle_mat);

    smlt::cr_yield();

    MEMORY_CHECKPOINT();

    auto trail = stage_->assets->new_particle_script_from_file("assets/particles/car_trail.spart", smlt::GARBAGE_COLLECT_NEVER)->set_name_and_get("Trail");
    assert(trail);
    _S_UNUSED(trail);
    smlt::cr_yield();

    if(!config->auto_mode && touch_mode_enabled()) {
        onscreen_controls_ = std::make_shared<OnScreenControls>(overlay_);
        onscreen_controls_->set_visible(false);
    }

    if(config->length_in_seconds == 0 || short_matches_enabled) {
        /* If we set this to zero, then do a really short match for testing */
        time_remaining_in_seconds_ = 30;
    } else {
        time_remaining_in_seconds_ = config->length_in_seconds;
    }

    if(time_label_) {   /* DC99: said 00:00 until kick-off */
        char clock[8];
        snprintf(clock, sizeof(clock), "%02d:%02d", (int(time_remaining_in_seconds_) / 60) % 100, int(time_remaining_in_seconds_) % 60);
        time_label_->set_text(clock);
    }

    S_DEBUG("Spawning {0} cars", config->car_count);

    MEMORY_CHECKPOINT();

    for(uint_fast16_t i = 0; i < config->car_count; ++i) {
        spawn_car(
            config->car_configs[i],
            STRATEGY_ATTACK
        );
        smlt::cr_yield();
    }

    create_fly_cams();
    pause_all_behaviours();
    smlt::cr_yield();

    prepare_server();
    prepare_client();

    smlt::cr_yield();

    if(is_client() || is_server()) {
        update_waiting_count();
    }

    MEMORY_CHECKPOINT();

    MEMORY_CHECKPOINT();

    /* DC99 test disc: always on */
    if(is_client()) {
        net_label_ = overlay_->ui->new_widget_as_label("connection...");
        net_label_->set_anchor_point(0.0f, 1.0f);
        net_label_->move_to(8.0f, window->height() - 52.0f * ui_scale());
        net_label_->set_padding(4, 4, 2, 2);
        net_label_->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.75f));
    }

    if(STAT_BAR_ENABLED) {
        fps_monitor_ = overlay_->ui->new_widget_as_progress_bar();
        fps_monitor_->resize(window->width(), 8);
        fps_monitor_->set_anchor_point(0.0f, 0.0f);
        fps_monitor_->move_to(0.0f, 0.0f);
        fps_monitor_->set_border_width(0);


        if(DC99_STAT_LEVEL >= 2) {   /* DC99: readout + profiler only on the second cheat entry */
            fps_label_ = overlay_->ui->new_widget_as_label("-- fps");
            fps_label_->set_anchor_point(0.0f, 1.0f);
            fps_label_->move_to(8.0f, window->height() - 54.0f);
            fps_label_->set_padding(4, 4, 2, 2);
            fps_label_->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.75f));
#ifdef __DREAMCAST__
            extern void dc99_prof_start();
            if(DC99_STAT_LEVEL >= 3) dc99_prof_start();
            fps_label2_ = overlay_->ui->new_widget_as_label("");
            fps_label2_->set_anchor_point(0.0f, 1.0f);
            fps_label2_->move_to(8.0f, window->height() - 76.0f);
            fps_label2_->set_padding(4, 4, 1, 1);
            fps_label2_->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.75f));
            for(int i = 0; DC99_STAT_LEVEL >= 3 && i < DC99_PROF_LINES; ++i) {
                prof_label_[i] = overlay_->ui->new_widget_as_label(i ? "" : "profiling...");
                prof_label_[i]->set_anchor_point(0.0f, 1.0f);
                prof_label_[i]->move_to(8.0f, window->height() - 98.0f - 22.0f * i);
                prof_label_[i]->set_padding(4, 4, 1, 1);
                prof_label_[i]->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.75f));
            }
#endif
        }
    }

    if(USE_DYNAMIC_LIGHTING) {
        stage_->set_ambient_light(smlt::Colour(0.3f, 0.3f, 0.3f, 1.0f));
        auto l = stage_->new_light_as_directional(smlt::Vec3::NEGATIVE_Y, smlt::Colour::WHITE);
        l->set_specular(smlt::Colour::WHITE);
    } else {
        stage_->set_ambient_light(smlt::Colour(1.0f, 1.0f, 1.0f, 1.0f));
    }

    MEMORY_CHECKPOINT();
    create_match_summary();
    MEMORY_CHECKPOINT();

    build_edge_indicators();
}

void GameScene::create_match_summary() {
    match_summary_ = overlay_->ui->new_widget_as_frame("");
    match_summary_->set_padding(0);
    match_summary_->set_space_between(0);
    match_summary_->set_border_width(0);
    match_summary_->set_background_colour(smlt::Colour::NONE);
    match_summary_->set_foreground_colour(smlt::Colour::NONE);
    match_summary_->set_border_colour(smlt::Colour::NONE);

    const int width = (window->height() * (640.0f / 480.0f)) * 0.9f;
    const int third = width / 4;
    const int remainder = width - third - third;
    int counter = 0;

    auto push_row = [&](
        const unicode& left,
        const unicode& middle,
        const unicode& right,
        smlt::ui::Label** team_a = nullptr,
        smlt::ui::Label** team_b = nullptr) {

        smlt::ui::Frame* row = overlay_->ui->new_widget_as_frame("");
        row->set_layout_direction(smlt::ui::LAYOUT_DIRECTION_LEFT_TO_RIGHT);
        row->set_border_width(0);
        row->set_padding(8 * ui_scale());
        row->set_space_between(0);
        row->set_foreground_colour(smlt::Colour::NONE);
        row->set_border_colour(smlt::Colour::NONE);

        if(counter++ % 2 == 0) {
            row->set_background_colour(smlt::Colour::from_bytes(18, 22, 25, 192));
        } else {
            row->set_background_colour(smlt::Colour::from_bytes(31, 35, 38, 192));
        }

        auto llbl = overlay_->ui->new_widget_as_label(left);
        llbl->resize(third, -1);
        llbl->set_font("Kanit", smlt::ui::Px(30 * ui_scale()), smlt::FONT_WEIGHT_BOLD);
        llbl->set_border_width(0);
        if(team_a) *team_a = llbl;

        auto mlbl = overlay_->ui->new_widget_as_label(middle);
        mlbl->resize(remainder, -1);
        mlbl->set_font("Kanit", smlt::ui::Px(30 * ui_scale()), smlt::FONT_WEIGHT_BOLD);
        mlbl->set_border_width(0);

        auto rlbl = overlay_->ui->new_widget_as_label(right);
        rlbl->resize(third, -1);
        rlbl->set_font("Kanit", smlt::ui::Px(30 * ui_scale()), smlt::FONT_WEIGHT_BOLD);
        rlbl->set_border_width(0);
        if(team_b) *team_b = rlbl;

        row->pack_child(llbl);
        row->pack_child(mlbl);
        row->pack_child(rlbl);

        match_summary_->pack_child(row);
    };

    push_row("", _T("MATCH STATS"), "");
    push_row(
        "",
        _T("GOALS"),
        "",
        &match_summary_widgets_.team_a_goals_,
        &match_summary_widgets_.team_b_goals_
    );

    push_row(
        "",
        _T("SHOTS"),
        "",
        &match_summary_widgets_.team_a_shots_,
        &match_summary_widgets_.team_b_shots_
    );

    push_row(
        "",
        _T("SHOTS ON TARGET"),
        "",
        &match_summary_widgets_.team_a_shots_on_target_,
        &match_summary_widgets_.team_b_shots_on_target_
    );

    push_row(
        "",
        _T("POSSESSION"),
        "",
        &match_summary_widgets_.team_a_possession_,
        &match_summary_widgets_.team_b_possession_
    );

    match_summary_->set_anchor_point(0.5f, 0.5f);
    match_summary_->move_to(window->width() / 2, window->height() / 2);
    match_summary_->set_visible(false);
}

CarConfig* GameScene::find_my_car_config() {
    if(is_server()) {
        return &config->car_configs[0];
    }

    auto& nm = config->network_manager;

    for(int i = 0; i < config->car_count; ++i) {
        auto& car_config = config->car_configs[i];
        if(car_config.client_id == nm->client()->id()) {
            return &car_config;
        }
    }

    return nullptr;
}

void GameScene::send_leaderboard_request() {
    /* We only update leaderboards in online matches */
    bool online = config->type == GAME_TYPE_ONLINE_CLIENT || config->type == GAME_TYPE_ONLINE_SERVER;
    if(!online || config->dedicated) {   /* DC99: the match server reports results itself */
        S_DEBUG("Not submitting to leaderboard - this isn't an online game");
        return;
    }

    auto opts = get_options();
    auto leaderboard_id = "dac5bd49-00c4-4a71-9c34-1b3454112a75";
    auto url = _F("{0}://strikers.{1}/api/v1/leaderboards/{2}/submit_score/").format(
        opts->protocol(),
        opts->domain,
        leaderboard_id
    );

    smlt::http::QueryParams params;
    smlt::http::Headers headers({
        {"X-Reality-Jump-Token", opts->auth_token},
        {"Content-Type", "application/json"}
    });

    int score = 0;
    if(teams_[TEAM_A].stats.goals == teams_[TEAM_B].stats.goals) {
        score = 1;
    } else {
        /* We submit 1 for a draw, and 3 for a win, and nothing for a loss */
        auto config = find_my_car_config();
        if(!config) {
            S_ERROR("Couldn't submit to leaderboard - couldn't find car config???");
            return;
        }

        auto my_team = config->team;
        if(teams_[TEAM_A].stats.goals > teams_[TEAM_B].stats.goals && my_team == TEAM_A) {
            score = 3;
        } else if(teams_[TEAM_A].stats.goals < teams_[TEAM_B].stats.goals && my_team == TEAM_B) {
            score = 3;
        }
    }

    /* Don't record leaderboard scores if there are no other human players */
//    if(config->human_player_count <= 1) {
//        return;
//    }

    if(score == 0) {
        S_DEBUG("No points for me :(");
        return;
    }

    auto json = _F("{\"score\": {0}, \"method\": \"ADDITION\"}").format(
        score
    );

    S_INFO("Updating leaderboard");

    smlt::http::RequestSettings settings;
    settings.timeout = 5;

    smlt::http::post(url, params, json, headers, settings);
}

void GameScene::activate_ball_ring() {
    ball_scale_ = 0.0001f;
    ball_explode_ring_->set_visible(true);
    ball_explode_ring_->set_render_priority(30);
    ball_explode_ring_->move_to(ball_->absolute_position());
    ball_explode_ring_->scale_to(ball_scale_, ball_scale_, ball_scale_);
}

void GameScene::update_ball_ring(float dt) {
    const smlt::Colour table [] = {
        smlt::Colour::RED,
        smlt::Colour(1.0f, 0.5f, 0.0f, 1.0f),
        smlt::Colour::YELLOW,
        smlt::Colour::GREEN,
        smlt::Colour::BLUE,
        smlt::Colour::PURPLE,
        smlt::Colour::BLACK,
    };

    const std::size_t ccount = sizeof(table) / sizeof(smlt::Colour);

    if(ball_explode_ring_->is_visible()) {
        ball_scale_ += dt * 0.6f;
        ball_explode_ring_->scale_to(ball_scale_, ball_scale_, ball_scale_);
        if(ball_scale_ > 1.0f) {
            ball_explode_ring_->set_visible(false);
        } else {
            /* Update colour and opacity */
            int s = std::floor(ball_scale_ * float(ccount));
            s = smlt::clamp(s, 0, ccount - 1);
            int n = std::min((int) ccount - 1, s + 1);

            auto c1 = table[s];
            auto c2 = table[n];
            auto c = c1.lerp(c2, ball_scale_ - std::floor(ball_scale_));

            c.a = smlt::smoothstep(1.0f, 0.0f, ball_scale_);

            uint8_t r = c.r * 255.0f;
            uint8_t g = c.g * 255.0f;
            uint8_t b = c.b * 255.0f;
            uint8_t a = c.a * 255.0f;

            auto m = ball_explode_ring_->base_mesh();
            uint8_t* d = m->vertex_data->data();
            auto stride = m->vertex_data->vertex_specification().stride();
            auto offset = m->vertex_data->vertex_specification().diffuse_offset();
            for(std::size_t i = 0; i < m->vertex_data->count(); ++i) {
                uint8_t* t = (d + (i * stride)) + offset;

                t[0] = b;
                t[1] = g;
                t[2] = r;
                t[3] = a;
            }
        }
    }
}

void GameScene::prepare_client() {
    if(!is_client()) {
        return;
    }

    /* Configure the first controller for networked input */
    /* FIXME: Take into account control system! */
    S_DEBUG("Initializing network client input controller");
    client_controller_ = std::make_shared<PlayerControllerGlobal>(smlt::GameControllerIndex(0), input, "Controller0_");

    auto& nm = config->network_manager;

    bool found = false;
    for(int i = 0; i < config->car_count; ++i) {
        auto& car_config = config->car_configs[i];
        if(car_config.client_id == nm->client()->id()) {
            S_DEBUG("Found our client ID: {0}", car_config.client_id);
            auto b = cars_[i]->behaviour<SphereCarBehaviour>();
            client_controller_->set_rigid_body(b->box_body());
            found = true;

            /* DC99: drive our own car here and now, through the same controller the server uses for us */
            my_car_ = i;
            my_controller_ = std::make_shared<NetworkCarController>(
                smlt::GameControllerIndex(0), input, "Controller0_", &my_input_
            );
            my_controller_->set_rigid_body(b->box_body());
            b->set_controller(my_controller_.get());
            b->enable_controller(!game_halted_);
            break;
        }
    }

    if(!found) {
        S_ERROR("Unable to find our client? Quitting match!!!");
        on_disconnected();
        return;
    }

    disconnected_conn_ = nm->client()->signal_disconnected().connect(
        std::bind(&GameScene::on_disconnected, this)
    );

    if(nm->client()->state() != smlt::network::CLIENT_STATE_CONNECTED) {
        /* Make sure we're still connected before we even begin! */
        S_ERROR("We got disconnected before the game started!");
        on_disconnected();
    }
}

void GameScene::update(float dt) {
#ifdef DC99_SCREEN_LOG
    {   /* DC99 debug: auto-score 6s into play so the goal sequence runs every test */
        static float played = 0.0f;
        if(status_ == GAME_STATUS_PLAYING) {
            played += dt;
            if(played > 6.0f) { played = -1000.0f; printf("DC99: auto goal\n"); { struct mallinfo mi = mallinfo(); printf("DC99MEM before goal: heap=%d used=%d free=%d\n", mi.arena, mi.uordblks, mi.fordblks); } score_team_a(); }
        }
    }
#endif
    if(!is_active()) {
        return;
    }

    if(leave_in_) {
        if(--leave_in_ == 0) {
            leave_in_ = 1 << 30;    /* never twice */
            leave_match();
        }
        return;
    }

    if(congratulate_in_ > 0.0f && (congratulate_in_ -= dt) <= 0.0f) say("Congratulations");

    if(handle_message_box_input()) {
        return;
    }

    if(check_actions()) {
        return;
    }

    time_till_auto_kickoff_ -= dt;

    update_screens(dt);
    update_notifications(dt);
    update_countdown(dt);
    update_goal_message(dt);
    update_ball_ring(dt);
    update_edge_indicators();

    /* Only used by the host tzo send snapshots */
    snapshot_time_ += dt;

    if(fps_monitor_) {
        auto fps = smlt::get_app()->stats->frames_per_second();
        fps_monitor_->set_foreground_colour(
            (fps <= 29.0f) ? smlt::Colour::RED : smlt::Colour::GREEN
        );
        fps_monitor_->set_value((fps / 60.0f) * 100.0f);
    }

#ifdef DC99_SCREEN_LOG
    {
        static float acc = 0; acc += dt;
        if(acc >= 1.0f) {
            acc = 0;
            printf("DC99PERF tris %u calls %u\n", (unsigned) smlt::get_app()->stats->polygons_rendered(),
                   (unsigned) smlt::get_app()->stats->subactors_rendered());
        }
    }
#endif
    if(fps_label_) {   /* DC99: once a second show average fps and the slowest frame */
        fps_window_ += dt; fps_frames_++;
        if(dt > fps_worst_) fps_worst_ = dt;
        if(fps_window_ >= 1.0f) {
            extern float dc99_ms[6];
            extern unsigned dc99_fast_tris, dc99_bake_ms;
            extern int dc99_no_fast;
            const unsigned frames = fps_frames_ ? fps_frames_ : 1;
            char buf[128];
            extern float dc99_worst[7];
            snprintf(buf, sizeof(buf), "%d fps %s  worst %d = p%d(%d) l%d a%d d%d s%d  tris %u/%u",
                     (int) (fps_frames_ / fps_window_ + 0.5f), dc99_no_fast ? "OLD" : "NEW", (int) (fps_worst_ * 1000.0f),
                     (int) dc99_worst[1], (int) dc99_worst[6], (int) dc99_worst[2], (int) dc99_worst[3],
                     (int) dc99_worst[4], (int) dc99_worst[5],
                     dc99_fast_tris / frames, (unsigned) smlt::get_app()->stats->polygons_rendered());
            for(float& w : dc99_worst) w = 0.0f;
            dc99_fast_tris = 0;
            fps_label_->set_text(buf);
            snprintf(buf, sizeof(buf), "phys %.1f logic %.1f late %.1f draw %.1f send %.1f  bake %u",
                     dc99_ms[0], dc99_ms[1], dc99_ms[2], dc99_ms[3], dc99_ms[4], dc99_bake_ms);
            if(fps_label2_) fps_label2_->set_text(buf);
            fps_window_ = 0.0f; fps_worst_ = 0.0f; fps_frames_ = 0;
#ifdef __DREAMCAST__
            if(++prof_ticks_ >= 3 && prof_label_[0]) {   /* profiler: 3-second windows */
                extern int dc99_prof_report(char (*out)[64], int max);
                char lines[DC99_PROF_LINES][64];
                int n = dc99_prof_report(lines, DC99_PROF_LINES);
                for(int i = 0; i < DC99_PROF_LINES; ++i) prof_label_[i]->set_text(i < n ? lines[i] : "");
                prof_ticks_ = 0;
            }
#endif
        }
    }

    if(time_remaining_in_seconds_ < 0) {
        time_remaining_in_seconds_ = 0;

        /* Clients wait for the game finished signal */
        if(!is_client()) {
            if(!on_game_finish()) {
                return;
            }
        }
    } else if(status_ == GAME_STATUS_PLAYING) {
        /* We only change the remaining seconds if the game status is playing. This
         * means that when playing over the network clients will only reflect the
         * first snapshot that's sent until the game starts as all snapshots will have
         * the same game time, and subsequent ones will be ignored */
        time_remaining_in_seconds_ -= dt;
    }

    update_teleports(dt);

    /* If we're a server, broadcast the current state of the game */
    if(is_server()) {
        handle_server_messages();
        for(auto& p: client_inputs_) {
            auto& in = p.second;
            if(in.jump_time > 0.0f && (in.jump_time -= dt) <= 0.0f) in.jump = 0.0f;
        }
        if(config->dedicated && !update_dedicated(dt)) {
            return;
        }
        broadcast_snapshot_if_necessary(dt);
    } else if(is_client()) {
        handle_client_messages();

        /* Interpolate towards the snapshot */
        update_playback(dt);
        update_net_readout(dt);
        auto st = play_clock_ + play_offset_;
        auto snapshots = snapshot_buffer_.target_snapshots(st);
        update_own_input(dt);
        choose_ball_time(dt);
        /* DC99: whatever is guessed is already simulated here, see game_prediction.cpp */
        if(snapshots.first) {
            apply_snapshot(*snapshots.first, *snapshots.second, st);
        }

        send_client_input_if_necessary(dt);
    }

#if BENCHMARK_MODE
    if(status_ == GAME_STATUS_KICKOFF) {
        change_status(GAME_STATUS_PLAYING);
    }
#else
    if(status_ == GAME_STATUS_KICKOFF) {
        /* Do camera magic */
        update_fly_cams(dt);

        /* Clients can't start the game by firing */
        bool can_start = !is_client();

        /* Servers can only start if the clients are ready */
        if(is_server()) {
            can_start = !waiting_count();
        } else if(is_client()) {
            send_client_ready_if_necessary(dt);
        }

        /* If we're in automode, pressing start at any time should do this */
        if(config->auto_mode && input->axis_was_pressed("Start")) {
            scenes->activate("title");
            return;
        }

        bool onscreen_jump_pressed = onscreen_controls_ && onscreen_controls_->jump() > 0.0f;

        /* See if we should start the game */
        if((can_start && (input->axis_was_pressed("Fire1") || input->axis_was_pressed("Start") || onscreen_jump_pressed)) ||
             (config->auto_mode && time_till_auto_kickoff_ <= 0.0f)) {

            change_status(GAME_STATUS_PLAYING);
            if(is_server()) {
                broadcast_game_ready_if_necessary();

                if(waiting_) {
                    waiting_->set_visible(false);
                }
            }
        }

        return;
    }
#endif

    /* If the game is in play, then enable the pause menu stuff */
    if(status_ != GAME_STATUS_FINISHED) {
        if(pause_menu_visible_) {
            /* DC99: Y while paused, online: how our car follows the server */
            if(is_client() && input->axis_was_pressed("Y")) {
                auto opts = get_options();
                opts->online_guess = (opts->online_guess + 1) % 3;     /* DC99 test disc */
                predicting_ = false;                                    /* start afresh with the next update */
                ball_now_ = false; ball_carry_ = smlt::Vec3();
                update_camera_label();
            }

            /* DC99: B while paused changes the steering, so both can be tried on the spot */
            if(input->axis_was_pressed("Fire2")) {
                auto opts = get_options();
                opts->rc = !opts->rc;
                opts->unsaved = true;
                update_camera_label();
            }

            /* DC99: X while paused changes how close the camera sits */
            if(input->axis_was_pressed("X")) {
                CameraBehaviour::next_distance();
                auto cam = stage_camera_->behaviour<CameraBehaviour>();
                if(cam && !cam->is_paused()) {
                    cam->snap();
                } else {
                    stage_camera_->move_to(smlt::Vec3(0, 60, 100.0f) * CameraBehaviour::distance());
                    stage_camera_->look_at(smlt::Vec3());
                }
                update_camera_label();
            }

            /* Handle navigation */
            if(input->axis_was_pressed("Controller0_Vertical")) {
                if(input->axis_value_hard("Controller0_Vertical") > 0) {
                    resume_item_->focused_in_chain()->focus_previous_in_chain();
                } else {
                    resume_item_->focused_in_chain()->focus_next_in_chain();
                }
            }

            if(input->axis_was_pressed("Fire1")) {
                resume_item_->focused_in_chain()->click();
            }
        }

        if(input->axis_was_pressed("Start")) {
            if(config->auto_mode) {
                scenes->activate("title");
                return;
            }

            if(pause_menu_visible_) {
                hide_pause_menu();
            } else {
                show_pause_menu();
            }
        }
    }


    auto b = ball_->behaviour<BallBehaviour>();
    if(b && b->last_hit() != TEAM_MAX) {
        if(b->last_hit() == TEAM_A) {
            teams_[TEAM_A].stats.posession_time += dt;
        } else {
            teams_[TEAM_B].stats.posession_time += dt;
        }
    }

    struct tm time = {0};
    time.tm_min = int(time_remaining_in_seconds_) / 60;
    time.tm_sec = time_remaining_in_seconds_ - (time.tm_min * 60);
    char buffer[10] = {0};
    strftime(buffer, sizeof(buffer), "%M:%S", &time);
    time_label_->set_text(std::string(buffer));
    update_boost_bar();

    /* FIXME: Probably better as a behaviour to avoid this special case */
    if(propsPoster_) {
        propsPoster_->rotate_y_by(smlt::Degrees(45.0f * dt));
    }
}

void GameScene::handle_server_messages() {
    auto server = config->network_manager->server();

    smlt::optional<smlt::network::MessageTypeID> pid;

    for(auto cid: server->client_ids()) {
        /* Keep looking to see if we have any messages */
        while((pid = server->peek(cid))) {
            /* If we do, grab the ID */
            smlt::network::MessageTypeID mid = pid.value();

            /* Depending on the message ID, read the message */
            switch(mid) {
            case netmsg::ClientReadyMessage::MessageID: {
                auto message = server->receive<netmsg::ClientReadyMessage>(cid, nullptr);
                if(message) {
                    ready_clients_.insert(cid);
                    update_waiting_count();
                }
            } break;
            case netmsg::GameFinishedMessage::MessageID: {
                S_DEBUG("Received game finished message from client {0}", cid);
                auto message = server->receive<netmsg::GameFinishedMessage>(cid, nullptr);
                if(message) {
                    auto user_data_maybe = server->client_extra_data(cid);
                    std::string user_data = user_data_maybe.value_or("");
                    on_client_disconnected(
                        cid, server->client_index(cid),
                        (const uint8_t*) user_data.c_str(), user_data.size()
                    );
                    /* Read all remaining packets from this client and discard them */
                    while((pid = server->peek(cid))) {
                        server->skip(cid);
                    }
                }
            } break;
            case netmsg::ClientInputMessage::MessageID: {
                auto message = server->receive<netmsg::ClientInputMessage>(cid, nullptr);
                if(message && is_later_sequence_number(last_received_client_inputs_[cid], message->sequence)) {
                    auto unpack_float = [](int8_t x) -> float {
                        const float m = 1.0f / 127.0f;
                        return smlt::clamp((float(x) * m), -1.0f, 1.0f);
                    };

                    client_inputs_[cid].rc = message->ltrigger < 0;   /* DC99: top bit */
                    client_inputs_[cid].ltrigger = unpack_float(message->ltrigger & 0x7F);
                    client_inputs_[cid].rtrigger = unpack_float(message->rtrigger);
                    client_inputs_[cid].x = unpack_float(message->x);
                    client_inputs_[cid].y = unpack_float(message->y);
                    /* DC99: the top bit says the player's line can't keep up, see watch_line() */
                    client_inputs_[cid].slow_line = message->boost < 0;
                    client_inputs_[cid].boost = unpack_float(message->boost & 0x7F);
                    /* DC99: jumps arrive as a running count; a press stays live for 0.1s */
                    if(message->jump != client_inputs_[cid].jump_count) {
                        client_inputs_[cid].jump_count = message->jump;
                        client_inputs_[cid].jump = 1.0f;
                        client_inputs_[cid].jump_time = 0.1f;
                    }

                    last_received_client_inputs_[cid] = message->sequence;
                    input_received_tick_[cid] = tick_;
                }
            } break;
            default:
                S_INFO("Ignoring unknown message type: {0}", mid);
                server->skip(cid);
                break;
            }
        }
    }
}

void GameScene::play_relayed_sound_effect(netmsg::SoundEffect effect, netmsg::SoundEffectSource source) {
    const std::map<netmsg::SoundEffect, std::string> SOUND_EFFECTS = {
        {netmsg::SOUND_EFFECT_CRASH, "Crash"},
        {netmsg::SOUND_EFFECT_HORN, "Horn"},
        {netmsg::SOUND_EFFECT_EXPLODE, "Explode"},
        {netmsg::SOUND_EFFECT_WHISTLE, "Whistle"},
    };

    auto it = SOUND_EFFECTS.find(effect);
    if(it != SOUND_EFFECTS.end()) {
        auto sound = stage_->assets->find_sound(it->second);
        if(!sound) {
            S_ERROR("Couldn't find sound effect: {0}", it->second);
            return;
        }

        switch(source) {
            case netmsg::SOUND_EFFECT_SOURCE_NONE:
                stage_camera_->play_sound(sound, smlt::AUDIO_REPEAT_NONE, smlt::DISTANCE_MODEL_AMBIENT);
            break;
            case netmsg::SOUND_EFFECT_SOURCE_BALL:
                ball_->play_sound(sound, smlt::AUDIO_REPEAT_NONE, smlt::DISTANCE_MODEL_AMBIENT);
            break;
            case netmsg::SOUND_EFFECT_SOURCE_CAR0:
                cars_[0]->play_sound(sound, smlt::AUDIO_REPEAT_NONE, smlt::DISTANCE_MODEL_AMBIENT);
            break;
            case netmsg::SOUND_EFFECT_SOURCE_CAR1:
                cars_[1]->play_sound(sound, smlt::AUDIO_REPEAT_NONE, smlt::DISTANCE_MODEL_AMBIENT);
            break;
            case netmsg::SOUND_EFFECT_SOURCE_CAR2:
                cars_[2]->play_sound(sound, smlt::AUDIO_REPEAT_NONE, smlt::DISTANCE_MODEL_AMBIENT);
            break;
            case netmsg::SOUND_EFFECT_SOURCE_CAR3:
                cars_[3]->play_sound(sound, smlt::AUDIO_REPEAT_NONE, smlt::DISTANCE_MODEL_AMBIENT);
            break;
        }
    } else {
        S_ERROR("Unable to locate sound effect: {0}", (int) effect);
    }
}

void GameScene::update_screens(float dt) {
    time_since_last_screen_update_ += dt;
    if(time_since_last_screen_update_ > 0.25f) {
        time_since_last_screen_update_ = 0.0f;

        window->each_screen([=](std::string name, smlt::Screen* screen) {
            int port = int(name[0]) - 97;  /* Ascii letters ABCD to zero based index */

            /* Whose VMU is this? Online it's always ours, whatever port it is in */
            int who = is_client() ? my_car_ : is_server() ? 0 : port;
            if(who < 0 || who >= config->car_count || !cars_[who]) return;

            /* DC99: score, clock and boost instead of only a boost gauge. Only sent when it changed */
            auto c = cars_[who]->behaviour<SphereCarBehaviour>();
            VMUFrame frame;
            draw_match_vmu(frame.data, teams_[TEAM_A].stats.goals, teams_[TEAM_B].stats.goals,
                           int(std::max(0.0f, time_remaining_in_seconds_)), c->boost_level(),
                           c->was_boosting_last_frame(), config->auto_mode ? -1 : c->team() == TEAM_A ? 0 : 1);
            if(port < 0 || port > 3 || std::memcmp(frame.data, vmu_shown_[port].data, sizeof(frame.data)) == 0) return;
            vmu_shown_[port] = frame;
            screen->render(frame.data);
        });
    }
}

void GameScene::handle_client_messages() {
    S_DEBUG("Processing messages from the server");

    auto client = config->network_manager->client();

    smlt::optional<smlt::network::MessageTypeID> pid;

    /* Keep looking to see if we have any messages */
    while((pid = client->peek())) {
        /* If we do, grab the ID */
        smlt::network::MessageTypeID mid = pid.value();

        /* Depending on the message ID, read the message */
        switch(mid) {
        case netmsg::SoundEffectMessage::MessageID: {
            auto message = client->receive<netmsg::SoundEffectMessage>(nullptr);
            if(message) {
                auto last_snapshot = snapshot_buffer_.latest();

                /* Only play the sound effect if the last snapshot wasn't too long ago */
                if(!last_snapshot || (message->snapshot - last_snapshot->snapshot) < 5) {
                    play_relayed_sound_effect(message->effect, message->source);
                } else {
                    S_WARN("Not playing sound effect as too many snapshots have passed");
                }
            }
        } break;
        case netmsg::GameReadyMessage::MessageID: {
            S_DEBUG("Received game ready message");
            auto message = client->receive<netmsg::GameReadyMessage>(nullptr);
            if(message && status_ == GAME_STATUS_KICKOFF) {  /* DC99: it is sent several times */
                /* We're ready! Kick off the game! */
                change_status(GAME_STATUS_PLAYING);

                if(waiting_) {
                    waiting_->set_visible(false);
                }

                /* We set the time remaining to the game length when the game kicks off */
                time_remaining_in_seconds_ = config->length_in_seconds;
            }
        } break;
        case netmsg::ChatMessage::MessageID: {
            S_DEBUG("Received chat message");
            auto msg = client->receive<netmsg::ChatMessage>(nullptr);
            if(msg) {
                std::string text = std::string(
                    (const char*) msg->message,
                    MAX_CHAT_MESSAGE_LENGTH
                );

                display_notification(text);
            }
        } break;
        case netmsg::SnapshotMessage::MessageID: {
            S_DEBUG("Received snapshot message");
            auto message = client->receive<netmsg::SnapshotMessage>(nullptr);
            if(message) {
                netmsg::SnapshotMessage msg = message.value();
                note_snapshot_arrival(msg);

                /* DC99: the server's score and clock are the truth. A missed "go" packet
                 * or a goal our own ball didn't quite show can't put us out of step */
                const bool started = msg.seconds_left != netmsg::SnapshotMessage::NOT_STARTED;
                if(started && status_ == GAME_STATUS_KICKOFF) {
                    change_status(GAME_STATUS_PLAYING);
                    if(waiting_) waiting_->set_visible(false);
                }
                if(started && status_ != GAME_STATUS_FINISHED) {
                    if(std::abs(time_remaining_in_seconds_ - float(msg.seconds_left)) > 1.5f) {
                        time_remaining_in_seconds_ = msg.seconds_left;
                    }
                    if(msg.goals[0] != teams_[TEAM_A].stats.goals || msg.goals[1] != teams_[TEAM_B].stats.goals) {
                        bool scored = msg.goals[0] + msg.goals[1] > teams_[TEAM_A].stats.goals + teams_[TEAM_B].stats.goals;
                        teams_[TEAM_A].stats.goals = msg.goals[0];
                        teams_[TEAM_B].stats.goals = msg.goals[1];
                        if(scored) on_goal_scored();
                        update_score_label();
                    }
                }

                /* If we received a later snapshot time that we had, then align
                 * our snapshot time with it */
                auto st = snapshot_time(msg);
                if(st > snapshot_time_) {
                    snapshot_time_ = st;
                }

                if(snapshot_buffer_.push(msg)) {
                    reconcile(msg);
                    arrival_offset_[arrivals_++ % ARRIVALS] = st - play_clock_;
                    if(arrivals_ >= 2 * ARRIVALS) arrivals_ -= ARRIVALS;
                }
            } else {
                S_ERROR("Couldn't parse SnapshotMessage");
            }
        } break;
        case netmsg::GameFinishedMessage::MessageID: {
            S_DEBUG("Received game finished message");
            auto message = client->receive<netmsg::GameFinishedMessage>(nullptr);
            if(message) {
                /* Return to the lobby */
                if(message->force_quit) {
                    quit_match();
                } else {
                    teams_[TEAM_A].stats.goals = message->team_a_goals;
                    teams_[TEAM_B].stats.goals = message->team_b_goals;
                    teams_[TEAM_A].stats.shots = message->team_a_shots;
                    teams_[TEAM_B].stats.shots = message->team_b_shots;
                    teams_[TEAM_A].stats.shots_on_target = message->team_a_shots_on_target;
                    teams_[TEAM_B].stats.shots_on_target = message->team_b_shots_on_target;
                    teams_[TEAM_A].stats.posession_time = message->team_a_possession_time;
                    teams_[TEAM_B].stats.posession_time = message->team_b_possession_time;

                    /* We're not force quitting, just show the summary */
                    on_game_finish();
                }
            } else {
                S_ERROR("Failed to parse finished message");
            }
        } break;
        default:
            S_INFO("Ignoring unknown message type: {0}", mid);
            client->skip();
            break;
        }
    }
}

void GameScene::start_countdown() {
    if(!countdown_image_) {
        return;
    }

    countdown_image_->set_visible(true);
    countdown_playing_ = stage_camera_->play_sound(
        countdown_, smlt::AUDIO_REPEAT_NONE, smlt::DISTANCE_MODEL_AMBIENT
    );
    countdown.active = true;
    countdown.time_active = 0.0f;
    countdown_image_->set_background_image_source_rect(
        smlt::ui::UICoord(128, 192), smlt::ui::UICoord(64, 64)
    );
}

void GameScene::update_countdown(float dt) {
    if(!countdown.active) {
        return;
    }

    float prev = countdown.time_active;
    countdown.time_active += dt;
    if(prev < 1.0f && countdown.time_active >= 1.0f) {
        countdown_image_->set_background_image_source_rect(
            smlt::ui::UICoord(64, 192), smlt::ui::UICoord(64, 64)
        );
    } else if(prev < 2.0f && countdown.time_active >= 2.0f) {
        countdown_image_->set_background_image_source_rect(
            smlt::ui::UICoord(0, 192), smlt::ui::UICoord(64, 64)
        );
    } else if(prev < 3.0f && countdown.time_active >= 3.0f) {
        countdown_image_->set_visible(false);
        countdown.active = false;

        resume_all_behaviours();
        change_status(GAME_STATUS_PLAYING);
        resume_camera_follow();
    }
}

void GameScene::update_notifications(float dt) {
    const static float fade_time = smlt::fast_divide(1.0f, 3.0f);
    const static float opacity_multiplier = smlt::fast_divide(1.0f, fade_time);
    const static float display_time = 2.0f;

    if(!notification_item_) {
        S_WARN_ONCE("Tried to update notifications before the notification item exists");
        return;
    }

    if(notifications.current) {
        notifications.time_active += dt;
        if(notifications.time_active >= (fade_time * 2) + display_time) {
            notifications.current = smlt::optional<unicode>();
        } else {
            float opacity =
                    (notifications.time_active < fade_time) ? notifications.time_active * opacity_multiplier :
                                                              (notifications.time_active > (fade_time + display_time)) ?
                                                                  1.0f - ((notifications.time_active - display_time) * opacity_multiplier) : 1.0f;

            notification_item_->set_opacity(smlt::clamp(opacity, 0.0f, 1.0f));
        }
    } else if(!notifications.queue.empty()) {
        notifications.current = notifications.queue.front();
        notifications.queue.pop();
        notification_item_->set_text(notifications.current.value());
        notifications.time_active = 0.0f;
    }
}

void GameScene::display_notification(const unicode &msg) {
    notifications.queue.push(msg);

    netmsg::ChatMessage cm;

    cm.id = rgen().int_in_range(1, std::numeric_limits<int32_t>::max() - 1);
    strncpy((char*) cm.user, "Notification", 32);

    std::string msg_s = truncate_and_encode(msg, sizeof(cm.message));
    strncpy((char*) cm.message, msg_s.c_str(), sizeof(cm.message));

    /* Shove onto the chat messages list so that we can see when we return
     * to the lobby */
    config->chat_messages_.push_back(cm);

    /* Send to the clients */
    if(is_server()) {
        auto& nm = config->network_manager;
        nm->server()->send(netmsg::ChatMessage::MessageID, cm);
    }
}

void GameScene::start_goal_message() {
    goal_message.scale = 0.25f;
    goal_message.active = true;
    goal_message.time_active = 0.0f;

    if(goal_scored_text_){
        goal_scored_text_->scale_to(
            goal_message.scale,
            goal_message.scale,
            goal_message.scale
        );
        goal_scored_text_->set_visible(true);
    }
}

void GameScene::update_goal_message(float dt) {
    if(!goal_message.active) {
        return;
    }

    goal_message.scale += dt * 3.0f;
    goal_message.time_active += dt;
    goal_message.scale = smlt::clamp(goal_message.scale, 0.0f, 1.0f);
    if(goal_scored_text_) {
        goal_scored_text_->scale_to(
            goal_message.scale,
            goal_message.scale,
            goal_message.scale
        );
    }

    if(goal_message.time_active >= 2.0f) {
        goal_message.active = false;
        goal_message.time_active = 0.0f;
        if(goal_scored_text_) {
            goal_scored_text_->set_visible(false);
        }
        reset_pitch(1.0f);
        change_status(GAME_STATUS_RESTART);
    }
}

void GameScene::prepare_server() {
    if(!is_server()) return;

    if(config->dedicated) return;  /* DC99: update_dedicated() watches for leavers on the main thread */

    auto& nm = config->network_manager;
    client_disconnected_conn_ = nm->server()->signal_client_disconnected().connect(
                std::bind(
                    &GameScene::on_client_disconnected,
                    this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3, std::placeholders::_4
                    )
                );

    /* Check to see if any players got disconnected while loading */
    bool changed = false;
    int16_t idx = 0;
    for(auto& config: config->car_configs) {
        if(idx == 0) {
            continue;
        }

        /* There was a player at this index, but they are no longer there! */
        if(config.game_controller == GAME_CONTROLLER_PLAYER && nm->server()->client_index(config.client_id) == -1) {
            std::string name = "Someone";
            on_client_disconnected(config.client_id, idx - 1, (const uint8_t*) name.c_str(), name.size());
            changed = true;
        }
        ++idx;
    }

    if(changed) {
        update_waiting_count();
    }
}

static bool is_online_game(GameType t) {
    return (t == GAME_TYPE_NETWORK_CLIENT || t == GAME_TYPE_NETWORK_SERVER || t == GAME_TYPE_ONLINE_CLIENT || t == GAME_TYPE_ONLINE_SERVER);
}

void GameScene::on_client_disconnected(smlt::network::ClientID client_id, int16_t idx, const uint8_t* user_data, uint32_t user_data_len) {
    assert(idx > -1);

    S_WARN("Client {0} disconnected ({1})", client_id, idx);
    std::string name_encoded = std::string((const char*) user_data, user_data_len);
    unicode name = unicode(name_encoded, std::string("utf-8"));

    auto it = ready_clients_.find(client_id);
    if(it != ready_clients_.end()) {
        /* Remove from the ready clients list */
        ready_clients_.erase(it);
    }


    if(waiting_ && waiting_->is_visible()) {
        update_waiting_count();
    }

    /* Mark the controller as AI in the config (just so we can use that as a reference
     * to work out how many AI players we have) */

    /* DC99: the position in the player list shifts when somebody leaves, so go by id */
    idx = -1;
    for(int i = 0; i < config->car_count; ++i) {
        auto& c = config->car_configs[i];
        if(c.client_id == client_id && c.game_controller == GAME_CONTROLLER_NETWORK) idx = i;
    }
    if(idx < 0) return;

    /* We don't need to do anything with controllers */
    if(config->car_configs[idx].game_controller == GAME_CONTROLLER_AI) {
        return;
    }

    if(status_ != GAME_STATUS_FINISHED) {
        // Don't bother with this notification if the game is over anyway
        display_notification(
            _T("Player has left: ") + name
        );
    }

    config->car_configs[idx].game_controller = GAME_CONTROLLER_AI;

    auto opts = get_options();

    /* Now, swap the car controller */
    controllers_[idx] = std::make_shared<AIController>(
        this,
        cars_[idx], ball_, STRATEGY_ATTACK,
        teams_[TEAM_B - config->car_configs[idx].team].goal_bounds,
        // Online games always use average difficulty for AI
        is_online_game(config->type) ? 1 : (config->auto_mode) ? 2 : opts->difficulty
    );

    auto car_behaviour = cars_[idx]->behaviour<SphereCarBehaviour>();
    car_behaviour->set_controller(controllers_[idx].get());
    car_behaviour->enable_controller(!game_halted_); // Don't do anything if the game is currently halted!

    /* Destroy any marker attached to the car */
    if(cars_[idx]->data->exists("Marker")) {
        auto marker_base = cars_[idx]->data->get<smlt::ActorPtr>("Marker");
        if(marker_base) {
            marker_base->destroy();
        }
    }
}

/* DC99: the match server's own housekeeping. Returns false if the scene is on its way out */
bool GameScene::update_dedicated(float dt) {
    auto server = config->network_manager->server();
    auto ids = server->client_ids();
    dedicated_time_ += dt;

    /* Players who have gone: their car becomes a computer player */
    for(int i = 0; i < config->car_count; ++i) {
        auto& c = config->car_configs[i];
        if(c.game_controller == GAME_CONTROLLER_NETWORK && std::find(ids.begin(), ids.end(), c.client_id) == ids.end()) {
            auto name = c.name.encode();
            on_client_disconnected(c.client_id, i, (const uint8_t*) name.c_str(), name.size());
        }
    }

    if(status_ != GAME_STATUS_FINISHED && !std::count_if(std::begin(config->car_configs), std::end(config->car_configs),
            [](const CarConfig& c) { return c.game_controller == GAME_CONTROLLER_NETWORK; })) {
        dc99_server_log("MATCH abandoned");
        scenes->activate("server_lobby");
        return false;
    }

    dedicated_resend_ += dt;
    if(status_ == GAME_STATUS_KICKOFF) {
        /* Some players may have missed "the match is starting": keep telling them */
        if(dedicated_resend_ > 0.5f) {
            dedicated_resend_ = 0.0f;
            for(auto& c: config->car_configs) {
                if(c.game_controller == GAME_CONTROLLER_NETWORK && !ready_clients_.count(c.client_id)) {
                    server->send(netmsg::GameConfigMessage::MessageID, config->start_message, c.client_id);
                }
            }
        }

        if(!waiting_count() || (dedicated_time_ > 60.0f && !ready_clients_.empty())) {
            /* Anyone still not here after a minute is replaced */
            for(auto& c: config->car_configs) {
                if(c.game_controller == GAME_CONTROLLER_NETWORK && !ready_clients_.count(c.client_id)) {
                    on_client_disconnected(c.client_id, 0, (const uint8_t*) "?", 1);
                }
            }
            change_status(GAME_STATUS_PLAYING);
            broadcast_game_ready_if_necessary();
            dc99_server_log("MATCH start");
            dedicated_time_ = 0.0f;
        }
    } else if(status_ == GAME_STATUS_FINISHED) {
        if(!dedicated_finished_) {
            dedicated_finished_ = true;
            dedicated_time_ = 0.0f;
            std::string who;
            for(int i = 0; i < config->car_count; ++i) {
                auto& c = config->car_configs[i];
                if(c.game_controller == GAME_CONTROLLER_NETWORK) {
                    who += std::string(c.team == TEAM_A ? "\tH:" : "\tA:") + c.name.encode();
                }
            }
            dc99_server_log("RESULT " + std::to_string(teams_[TEAM_A].stats.goals) + "-" +
                            std::to_string(teams_[TEAM_B].stats.goals) + who);
        }
        if(dedicated_resend_ > 0.5f) {
            dedicated_resend_ = 0.0f;
            send_match_finished(1);
        }
        if(dedicated_time_ > 5.0f) {
            scenes->activate("server_lobby");
            return false;
        }
    }
    return true;
}

/* DC99: other players are shown slightly in the past so there is always a newer position to move
 * towards. Retail always used 136 ms: too short on a modem (stutter), longer than needed on a BBA (lag).
 * This follows how unevenly the updates really arrive, and changes slowly enough not to be seen. */
void GameScene::update_playback(float dt) {
    play_clock_ += dt;
    if(!arrivals_) return;

    /* Each arrival tells us "server time minus our clock". The smallest one in the last few seconds is
     * the latest any update came, so playing just behind that means the next one is always here in time */
    const int last = (arrivals_ - 1) % ARRIVALS;
    float slowest = arrival_offset_[last], quickest = arrival_offset_[last];
    const int recent = std::min(std::min(arrivals_, int(ARRIVALS)), line_.slow ? 22 : 44);     /* two seconds */
    for(int i = 1; i < recent; ++i) {
        const float o = arrival_offset_[(arrivals_ - 1 - i) % ARRIVALS];
        slowest = std::min(slowest, o);
        quickest = std::max(quickest, o);
    }
    const float target = slowest - 1.25f * NETWORK_SNAPSHOT_RATE;
    const float off = target - play_offset_;
    if(std::abs(off) > 0.5f) {
        play_offset_ = target;                                  /* first one, or a long freeze */
    } else {
        play_offset_ += smlt::clamp(off, -0.25f * dt, (off > 0.06f ? 0.6f : 0.08f) * dt);  /* small changes can't be seen; well behind, catch up */
    }
    playback_delay_ = quickest - play_offset_;
}

void GameScene::watch_line(float dt) {
    if(!net_.ping_ms) return;
    auto& l = line_;
    l.since += dt;

    /* Lowest ping seen, creeping up slowly in case the route itself changed */
    l.best_ms = l.best_ms ? std::min(l.best_ms + 0.5f * dt, net_.ping_ms) : net_.ping_ms;
    const float queue_ms = net_.ping_ms - l.best_ms;

    if(!l.slow && queue_ms > 120.0f) {
        /* Back so soon after trying full speed again? Then wait longer before the next try */
        l.hold = l.since < 10.0f ? std::min(l.hold * 2.0f, 60.0f) : 3.0f;
        l.slow = true;
        l.since = 0.0f;
    } else if(l.slow && queue_ms < 40.0f && l.since > l.hold) {
        l.slow = false;
        l.since = 0.0f;
    }
}

/* DC99: once a second, the state of the connection (on screen if the cheat was entered) */
void GameScene::update_net_readout(float dt) {
    if((net_.window += dt) < 1.0f) return;
    int lost = net_.expected > net_.got ? int(100.0f * float(net_.expected - net_.got) / float(net_.expected) + 0.5f) : 0;
    char buf[192];
    static const char* GUESS[] = {"ALL", "MY CAR", "NOTHING"};
    snprintf(buf, sizeof(buf), "%s  %d fps  push %.1f  ping %d (worst %d)  lost %d%%  gap %d  lead %d  off %.1f/%.1f%s\nothers shown %d ms late",
             GUESS[get_options()->online_guess], int(app->stats->frames_per_second()), pushed_, int(net_.ping_ms + 0.5f), int(net_.worst_ping_ms + 0.5f), lost, int(net_.worst_gap_ms + 0.5f),
             int(lead_ms_), predicted_[1 + my_car_].worst_error, predicted_[0].worst_error, line_.slow ? "  half rate" : "",
             int(net_.ping_ms * 0.5f + playback_delay_ * 1000.0f));
    pushed_ = 0.0f;
    for(auto& p: predicted_) p.worst_error = 0.0f;
    printf("DC99NET %s\n", buf);
    if(net_label_) net_label_->set_text(buf);
    net_.worst_ping_ms = net_.worst_gap_ms = net_.window = 0.0f;
    net_.expected = net_.got = 0;
    snapshot_buffer_.dry = 0;
}

/* DC99: connection numbers for the on-screen readout */
void GameScene::note_snapshot_arrival(const netmsg::SnapshotMessage& msg) {
    const uint32_t packet_number = msg.snapshot;
    uint64_t now = app->time_keeper->now_in_us();

    if(net_.last_packet && packet_number > net_.last_packet) {
        const uint32_t step = packet_number - net_.last_packet;
        net_.expected += line_.slow ? (step + 1) / 2 : step;
        net_.got++;
    }
    if(packet_number > net_.last_packet) net_.last_packet = packet_number;

    if(net_.last_arrival_us) {
        net_.worst_gap_ms = std::max(net_.worst_gap_ms, float(now - net_.last_arrival_us) * 0.001f);
    }
    net_.last_arrival_us = now;

    if(msg.input_ack && msg.input_ack != net_.last_ack && uint16_t(client_input_counter_ - msg.input_ack) < INPUT_HISTORY) {
        net_.last_ack = msg.input_ack;
        float ms = float(now - input_sent_us_[msg.input_ack % INPUT_HISTORY]) * 0.001f;
        net_.ping_ms = net_.ping_ms ? net_.ping_ms * 0.9f + ms * 0.1f : ms;
        net_.worst_ping_ms = std::max(net_.worst_ping_ms, ms);
    }
}

void GameScene::on_disconnected() {
    message_box(
        _T("You have been disconnected.\n Game over :("),
        "Connection lost!", MESSAGE_BOX_TYPE_OK
    ).then([=](MessageBoxResult) {
        if(config->type == GAME_TYPE_ONLINE_CLIENT) {
            scenes->activate("session_list");
        } else {
            scenes->activate("online");
        }
    });
}

uint16_t GameScene::waiting_count() const {
    /* Count the number of human players that were in the config at the start */
    int client_player_count = std::count_if(
        std::begin(config->car_configs), std::end(config->car_configs),
        [](const CarConfig& c) -> bool{
            return c.game_controller == GAME_CONTROLLER_NETWORK;
        }
    );

    assert(client_player_count >= 0);
    return uint16_t(client_player_count) - ready_clients_.size();
}

void GameScene::pause_camera_movement() {
    auto b = stage_camera_->behaviour<CameraBehaviour>();
    if(b) {
        b->pause();
    }
}

void GameScene::pause_camera_follow() {
    auto b = stage_camera_->behaviour<CameraBehaviour>();
    if(b) {
        b->pause();
        b->disable();
    }

    stage_camera_->move_to(smlt::Vec3(0, 60, 100.0f) * CameraBehaviour::distance());
    stage_camera_->look_at(smlt::Vec3());
}

void GameScene::resume_camera_follow() {
    auto b = stage_camera_->behaviour<CameraBehaviour>();
    if(b) {
        b->enable();
        b->resume();
    }
}

void GameScene::relay_sound_effect(netmsg::SoundEffectSource source, smlt::SoundPtr sound) {
    const std::map<std::string, netmsg::SoundEffect> SOUND_EFFECTS = {
        {"Horn", netmsg::SOUND_EFFECT_HORN},
        {"Crash", netmsg::SOUND_EFFECT_CRASH},
        {"Explode", netmsg::SOUND_EFFECT_EXPLODE},
        {"Whistle", netmsg::SOUND_EFFECT_WHISTLE}
    };

    auto name = sound->name();
    auto it = SOUND_EFFECTS.find(name);
    if(it != SOUND_EFFECTS.end()) {
        /* Broadcast the sound effect to the clients */
        netmsg::SoundEffectMessage msg;
        msg.source = source;
        msg.effect = it->second;
        msg.snapshot = smlt::fast_divide(snapshot_time_, NETWORK_SNAPSHOT_RATE);
        config->network_manager->server()->send(netmsg::SoundEffectMessage::MessageID, msg);
    }
}

void GameScene::send_client_ready_if_necessary(float dt) {
    static float time_since_last_send = 0.0f;

    if(!is_client()) {
        return;
    }

    time_since_last_send += dt;

    if(time_since_last_send < 1.0f) {
        return;
    }

    S_DEBUG("Sending client ready");

    /* If we're a client, tell the server we're ready! */
    auto msg = netmsg::ClientReadyMessage();
    config->network_manager->client()->send(netmsg::ClientReadyMessage::MessageID, msg);
    time_since_last_send = 0.0f;

    S_DEBUG("Client ready sent!");
}

#ifdef STEAM
void GameScene::on_steam_game_overlay_activated(GameOverlayActivated_t* callback) {
    if(callback->m_bActive) {
        show_pause_menu();
    } else {
        hide_pause_menu();
    }
}
#endif

void GameScene::on_mouse_down(const smlt::MouseEvent&) {
    if(touch_mode_enabled() && !config->auto_mode && status_ == GAME_STATUS_KICKOFF) {
        change_status(GAME_STATUS_RESTART);
    }

    if(config->auto_mode) {
        scenes->activate("title");
        return;
    }
}

void GameScene::activate() {
    dc99_doing("in a match");
    MEMORY_CHECKPOINT();

    snapshot_time_ = 0.0f;

#ifdef __DREAMCAST__
#if BENCHMARK_MODE
    profiler_init("/pc/gmon.out");
    profiler_start();
#endif
#endif

#ifdef __DREAMCAST__
    if(stadium_info_.cdrom_track > 0) {
        auto track = stadium_info_.cdrom_track;
        cdrom_cdda_play(track, track, 5, CDDA_TRACKS);
    }
#else
#ifdef DC99_SERVER
    if(false) {
#else
    if(!stadium_info_.ogg_track.empty()) {
#endif
        music_ = stage_->assets->new_sound_from_file(stadium_info_.ogg_track);
        music_playing_ = stage_camera_->play_sound(music_, smlt::AUDIO_REPEAT_FOREVER, smlt::DISTANCE_MODEL_AMBIENT);
        music_playing_->set_gain(0.5f);
    }
#endif

    send_client_ready_if_necessary(0);
    MEMORY_CHECKPOINT();

    window->register_event_listener(this);

    focus_signal_ = window->signal_focus_lost().connect([=]() {
        show_pause_menu();
    });
}

void GameScene::deactivate() {
    focus_signal_.disconnect();

    window->unregister_event_listener(this);
    app->time_keeper->set_time_scale(1.0f);

#ifdef __DREAMCAST__
#if BENCHMARK_MODE
    profiler_stop();
    profiler_clean_up();
#endif

    if(stadium_info_.cdrom_track > 0) {
        cdrom_cdda_pause();  // Is this right?
    }
#endif

    teleport_states_.clear();

    /* Stop sending sound effect updates */
    for(auto& conn: sound_connections_) {
        conn.disconnect();
    }
    sound_connections_.clear();

    map_update_connection_.disconnect();

    if(leaderboard_submission_.is_initialized()) {
        smlt::cr_await(leaderboard_submission_);
    }
}

void GameScene::unload() {
    boost_bar_ = nullptr;
    boost_shown_ = -1;
    onscreen_controls_.reset();
    scene_alive_check_.reset();
    level_state_.reset();

    for(auto& car: cars_) {
        if(car) {
            car->destroy();
        }
    }

    /* No longer watch for disconnections, we'll reassess in the lobby */
    client_disconnected_conn_.disconnect();
    disconnected_conn_.disconnect();

    countdown_image_->destroy();
    countdown_image_ = nullptr;

    for(auto& c: controllers_) {
        c.reset();
    }
}

void GameScene::setup_mesh(smlt::MeshPtr mesh, smlt::TextureFilter textureFilter, bool mipmap, bool light) {
    for(auto& submesh: mesh->each_submesh()) {
        auto mat = submesh->material();
        bool lighting_enabled = USE_DYNAMIC_LIGHTING && light;
        mat->set_lighting_enabled(lighting_enabled);
        mat->set_blend_func(smlt::BLEND_NONE);
        mat->set_cull_mode(smlt::CULL_MODE_NONE);
        auto tex = mat->diffuse_map();
        assert(tex);
        tex->set_texture_filter(textureFilter);
        tex->set_mipmap_generation((mipmap) ? smlt::MIPMAP_GENERATE_COMPLETE : smlt::MIPMAP_GENERATE_NONE);
    }
}

void GameScene::setup_mesh_alpha(smlt::MeshPtr mesh, smlt::BlendType blendType, smlt::TextureFilter textureFilter, bool mipmap)
{
    // Use point filter for alpha blended textures (png) for now (due to png mipmap issues)
    setup_mesh(mesh);

    for(auto& submesh: mesh->each_submesh()) {

        auto mat = submesh->material();
        mat->pass(0)->set_lighting_enabled(false);
        mat->pass(0)->set_blend_func(blendType);

        mat->pass(0)->set_depth_test_enabled(true);
        mat->pass(0)->set_depth_write_enabled(false);

        auto tex = mat->diffuse_map();
        assert(tex);
        tex->set_mipmap_generation((mipmap) ? smlt::MIPMAP_GENERATE_COMPLETE : smlt::MipmapGenerate::MIPMAP_GENERATE_NONE);
        tex->set_texture_filter(textureFilter);
    }
}

// Does not work properly, something is wrong with V component :-/
// Texture wrap mode?
// Texture scrolling won't work on DC (gldc)
void GameScene::setup_mesh_uv(smlt::MeshPtr mesh, const float u, const float v, const smlt::Vec2& offset)
{
    const auto& vertexData = mesh->vertex_data;

    float maxx = __FLT_MIN__;//std::numeric_limits<float>::lowest(); // Set maxx to the lowest float possible
    float maxz = __FLT_MIN__; // Set maxz to the lowest float possible
    float minx = __FLT_MAX__; // Set minx to the largest float possible
    float minz = __FLT_MAX__; // Set minz to the largest float possible
    const uint_fast32_t count = vertexData->count();

    for (auto i = 0u; i < count; ++i)
    {
        const auto pos = vertexData->position_at<smlt::Vec3>(i);

        maxx = std::max(maxx, pos->x);
        maxz = std::max(maxz, pos->z);
        minx = std::min(minx, pos->x);
        minz = std::min(minz, pos->z);
    }

    vertexData->move_to_start();

    for (auto i = 0u; i < count; i++)
    {
        const auto pos = vertexData->position_at<smlt::Vec3>(i);

        vertexData->tex_coord0(pos->x / (maxx - minx) * u + offset.x, pos->z / (maxz - minz) * v + offset.y);
        vertexData->move_next();
    }
    vertexData->done();
}

void GameScene::score_team_a() {
    if(is_client()) return;   /* DC99: the server decides goals */
    if(status_ != GAME_STATUS_PLAYING || game_halted_) {
        return;
    }

    teams_[TEAM_A].stats.goals++;
    on_goal_scored();
}

void GameScene::score_team_b() {
    if(is_client()) return;
    if(status_ != GAME_STATUS_PLAYING || game_halted_) {
        return;
    }

    teams_[TEAM_B].stats.goals++;
    on_goal_scored();
}

static inline LobbyMode game_type_to_lobby_mode(GameType t) {
    switch(t) {
    case GAME_TYPE_NETWORK_CLIENT:
        return LOBBY_MODE_CLIENT;
    case GAME_TYPE_NETWORK_SERVER:
        return LOBBY_MODE_SERVER;
    case GAME_TYPE_ONLINE_CLIENT:
        return LOBBY_MODE_PUBLIC_CLIENT;
    case GAME_TYPE_ONLINE_SERVER:
        return LOBBY_MODE_PUBLIC_SERVER;
    default:
        assert(0 && "Error!");
        return LOBBY_MODE_CLIENT;
    }
}

/* DC99: loading the menus takes a few seconds with the last picture still up. Say so */
void GameScene::quit_match() {
    if(leave_in_) return;
    leave_in_ = 3;

    auto label = overlay_->ui->new_widget_as_label(_T("LOADING"));
    label->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    label->set_anchor_point(1.0f, 0.0f);
    label->set_text_colour(smlt::Colour::WHITE);
    label->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.75f));
    label->set_padding(12, 12, 2, 2);
    label->move_to(window->width() - 24 * ui_scale(), 24 * ui_scale());
}

void GameScene::leave_match() {
    dc99_doing("leaving a match");
    // make sure any of our fiddling with the time scale is reverted
    app->time_keeper->set_time_scale(1.0f);

    get_options()->save_if_needed();   /* DC99: the camera choice */

    if(is_online_game(config->type)) {
        /* If we're the server, broadcast to the clients that we're quitting! */
        if(config->type == GAME_TYPE_NETWORK_SERVER || config->type == GAME_TYPE_ONLINE_SERVER) {
            netmsg::GameFinishedMessage msg;
            config->network_manager->server()->send(netmsg::GameFinishedMessage::MessageID, msg);
        } else {
            /* We send a game finish message to the server to let them know they should swap someone else in */
            netmsg::GameFinishedMessage msg;
            config->network_manager->client()->send(netmsg::GameFinishedMessage::MessageID, msg);
        }

        scenes->activate("game_lobby", game_type_to_lobby_mode(config->type), config->server_address);

    } else if(config->type == GAME_TYPE_LEAGUE) {
        /* FIXME! If we do this when someone hits the quit menu
         * then they can just "cheat" by ending the game when they're ahead..
         * but what do we do in that case? Go back to the main menu? Make
         * them forfeit the match? */
        MatchResult result;
        result.home_score = teams_[TEAM_A].stats.goals;
        result.home_team_name = teams_[TEAM_A].name;
        result.away_score = teams_[TEAM_B].stats.goals;
        result.away_team_name = teams_[TEAM_B].name;

        if(result.home_score > result.away_score) {
            result.winning_team_name = result.home_team_name;
        } else if(result.away_score > result.home_score) {
            result.winning_team_name = result.away_team_name;
        } else {
            result.winning_team_name.clear();
        }

        if(status_ != GAME_STATUS_FINISHED) {
            S_INFO("Forfitting league match as the game was quit before it finished");
            result.winning_team_name = (config->chosen_club == config->first_club) ? config->second_club.name : config->first_club.name;
        }

        config->results.push_back(result);

        MatchToPlay p;
        p.home_team_name = result.home_team_name;
        p.away_team_name = result.away_team_name;

        auto it = std::find(config->league_matches_left.begin(), config->league_matches_left.end(), p);
        assert(it != config->league_matches_left.end());
        config->league_matches_left.erase(it);

        scenes->activate("league_table");
    } else {
        scenes->activate("menu");
    }
}

void GameScene::show_pause_menu() {
    if(countdown.active) {
        // You can't activate the pause menu during countdown - it's weird
        return;
    }

    if(pause_menu_visible_) {
        return;
    }

    /* We can pause local games, but not online games. We still display
       the menu though */
    if(config->type != GAME_TYPE_ONLINE_CLIENT && config->type != GAME_TYPE_ONLINE_SERVER) {
        game_paused_ = true;
        app->time_keeper->set_time_scale(0.0f);

        if(music_playing_) {
            music_playing_->stop();
        }
    }

    if(pause_button_) {
        pause_button_->set_visible(false);
    }

    pause_menu_visible_ = true;
    pause_menu_->set_visible(true);
    resume_item_->focus();
    update_camera_label();
}

void GameScene::hide_pause_menu() {
    if(pause_button_) {
        pause_button_->set_visible(true);
    }

    game_paused_ = false;
    pause_menu_visible_ = false;
    pause_menu_->set_visible(false);
    if(camera_label_) camera_label_->set_visible(false);
    app->time_keeper->set_time_scale(1.0f);

    // FIXME: This is a terrible hack, playing sound needs pause/resume!
    if(music_playing_) {
        music_playing_ = stage_camera_->play_sound(music_, smlt::AUDIO_REPEAT_FOREVER, smlt::DISTANCE_MODEL_AMBIENT);
        music_playing_->set_gain(0.5f);
    }
}

static bool intersects_plane(const smlt::Ray& r, const smlt::Plane& p, smlt::Vec3 *intersection, smlt::Vec3 *normal, float *distance) {
    auto v = r.dir;
    auto origin = r.start;
    float d = p.n.dot(v);

    if (std::abs(d) > smlt::EPSILON)
    {
        float t = -smlt::fast_divide((p.n.dot(origin) + p.d), d);
        if (t >= 0) {
            auto impact_point = r.start + (t * v);
            if(intersection) {
                *intersection = impact_point;
            }

            if(normal) {
                *normal = p.n;
            }

            if(distance) {
                *distance = (impact_point - r.start).length();
            }

            return true;
        }
    }

    return false;
}

bool GameScene::ray_cast(const smlt::Ray& ray, Hit* result, float max_length, const smlt::Actor* ignore_car) {
    Hit nearest;

    static float r = 0.0f;

    for(auto& car: cars_) {
        if(!car) {
            continue;
        }

        /* DC99: a car must not count itself as ground. The ray starts inside the car's own
         * sphere, so a fast falling car could "land" on itself and jump again in mid air */
        if(ignore_car && (const smlt::Actor*) car == ignore_car) {
            continue;
        }

        /* Performance optimisation. Assumes all cars use the same radius, we just
         * set it once because looking up the behaviour is costly */
        if(r == 0.0f) {
            auto b = car->behaviour<SphereCarBehaviour>();
            r = b->sphere_radius();
        }

        Hit hit;
        smlt::Vec3 pos = car->absolute_position();
        if(ray.intersects_sphere(pos, r, &hit.impact_point, &hit.normal, &hit.distance) &&
           hit.distance < nearest.distance &&
           hit.distance < max_length) {
            nearest = hit;
        }
    }

    smlt::Plane flr(smlt::Vec3::POSITIVE_Y, 0.0f);

    Hit floor_hit;
    if(intersects_plane(ray, flr, &floor_hit.impact_point, &floor_hit.normal, &floor_hit.distance) &&
       floor_hit.distance < nearest.distance &&
       floor_hit.distance < max_length) {
        nearest = floor_hit;
    }

    if(nearest.distance == std::numeric_limits<float>::max()) {
        return false;
    }

    if(result) {
        *result = nearest;
    }

    return true;
}

void GameScene::pause_all_behaviours() {
    halt_game(true);
}

void GameScene::resume_all_behaviours() {
    halt_game(false);
}

void GameScene::update_fly_cams(float dt) {
    if(!fly_cams_[0]) {
        return;
    }

    float move_direction = 0;
    static int index = 0;

    time_since_flycam_change_ += dt;

    if(time_since_flycam_change_ >= 5.0f) {
        time_since_flycam_change_ = 0.0f;

        fly_cam_increasing_ = !fly_cam_increasing_;
        fly_cam_rotation_ = -fly_cam_rotation_;

        /* Random starting rotation angle for more variety */
        fly_cam_rotation_offset_ = rgen().float_in_range(0.0f, 359.9f);
        fly_cams_[2]->rotate_y_by(smlt::Degrees(fly_cam_rotation_offset_));

        /* Make sure we show each camera in a consistent manner */
        auto new_cam = fly_cams_[index]; //fly_cams_[rgen().int_in_range(0, 2)];
        pipeline_->set_camera(new_cam);

        index ++;
        if(index > 2) {
            index = 0;
        }
    }


    /* Flycam 1 focuses on the middle but pans the length and back */
    auto pos = fly_cams_[1]->absolute_position();
    const float bounds = 100.0f;

    if(pos.x < -bounds) {
        pos.x = -bounds;
        time_since_flycam_change_ = 10.0f;
        fly_cams_[1]->move_to(pos);
    }

    if(pos.x > bounds) {
        pos.x = bounds;
        time_since_flycam_change_ = 10.0f;
        fly_cams_[1]->move_to(pos);
    }

    move_direction = fly_cam_increasing_ ? 1.0f : -1.0f;

    fly_cams_[1]->move_by(
        move_direction * dt * smlt::Vec3(5.0f, 0, 0)
    );

    fly_cams_[2]->rotate_y_by(
        smlt::Degrees(10.0f * dt * fly_cam_rotation_)
    );
}

void GameScene::end_fly_cams() {
    pipeline_->set_camera(stage_camera_);
    if(pause_button_) {
        pause_button_->set_visible(true);
    }

    if(onscreen_controls_) {
        onscreen_controls_->set_visible(true);
    }
}

void GameScene::setup_controllers() {
    /* INPUT SETUP */

}

void GameScene::spawn_car(const CarConfig& car_config, Strategy strategy) {
    GameController type = car_config.game_controller;
    Team team = car_config.team;
    smlt::network::ClientID cid = car_config.client_id;

    if(car_count_ == config->car_count) {
        return;
    }

    cars_[car_count_] = stage_->new_actor_with_mesh(car_body_);

    if(is_server()) {
        auto source = (netmsg::SoundEffectSource)(netmsg::SOUND_EFFECT_SOURCE_CAR0 + car_count_);

        /* Relay car sound effects to the clients */
        using namespace std::placeholders;
        auto conn = cars_[car_count_]->signal_sound_played().connect([=](smlt::SoundPtr sound, smlt::AudioRepeat, smlt::DistanceModel) {
            relay_sound_effect(source, sound);
        });
        sound_connections_.push_back(conn);
    }

    auto create_marker = [&]() {
        auto marker_base = stage_->new_actor();
        marker_base->link_position(cars_[car_count_]);
        cars_[car_count_]->data->stash(marker_base, "Marker");

        auto marker = stage_->new_actor_with_mesh(stage_->assets->find_mesh("Triangle"));
        marker->set_parent(marker_base);
        marker->use_material_slot((smlt::MaterialSlot) (smlt::MATERIAL_SLOT0 + car_count_));
        marker->move_to(0, cars_[car_count_]->aabb().height() * 2.0f, 0);
        marker->set_render_priority(smlt::RENDER_PRIORITY_FOREGROUND);
    };

    auto opts = get_options();

    std::string input_prefix = _F("Controller{0}_").format(car_count_);

    if(type == GAME_CONTROLLER_PLAYER) {
        /* Check the user's preferences to see whether they want global, or local */
        auto opts = get_options();
        {   /* DC99: both ways of steering live in this one now, see rc() */
            auto c = std::make_shared<PlayerControllerGlobal>(
                smlt::GameControllerIndex(car_count_), input, input_prefix
            );

            controllers_[car_count_] = c;

            if(!config->auto_mode && touch_mode_enabled() && car_count_ == 0) {
                c->set_onscreen_controls(onscreen_controls_.get());
            }
        }

        create_marker();
    } else if(type == GAME_CONTROLLER_NETWORK) {
        assert(is_server());  // Should never happen on a client
        controllers_[car_count_] = std::make_shared<NetworkCarController>(
            smlt::GameControllerIndex(car_count_), input, input_prefix, &client_inputs_[cid]
        );

        create_marker();
    } else if(type == GAME_CONTROLLER_NULL || dc99_driving()) {
        if(is_client()) controllers_[car_count_] = std::make_shared<RemoteController>();
        else controllers_[car_count_] = std::make_shared<NullController>();

        if(car_count_ < config->human_player_count) {
            create_marker();
        }
    } else {
        // CPU Controller!
        controllers_[car_count_] = std::make_shared<AIController>(
            this,
            cars_[car_count_], ball_, strategy, teams_[TEAM_B - team].goal_bounds,
            is_online_game(config->type) ? 1 : (config->auto_mode) ? 2 : opts->difficulty
        );
    }

    cars_[car_count_]->rotate_to(smlt::Quaternion::look_rotation(teams_[team].direction));

    float length = cars_[car_count_]->aabb().depth();
    float width = cars_[car_count_]->aabb().width();
    auto shadow_tex = cars_[car_count_]->stage->assets->find_texture("CarShadow");

    cars_[car_count_]->new_behaviour<ShadowCaster>(
        physics, SHADOW_MODE_COMPLEX, shadow_tex, 0.0f, width, length
    );

    auto b = cars_[car_count_]->new_behaviour<SphereCarBehaviour>(
        stage_->debug,
        physics, this, car_body_, car_wheel_, controllers_[car_count_].get(), &profile_
    );

    b->set_team(team);
    b->move_to(calc_starting_position(car_count_));

    if(team == TEAM_A) {
        cars_[car_count_]->use_material_slot(smlt::MATERIAL_SLOT0);
    } else {
        cars_[car_count_]->use_material_slot(smlt::MATERIAL_SLOT1);
    }

    if(auto controller = dynamic_cast<PlayerControllerGlobal*>(controllers_[car_count_].get())) {
        controller->set_rigid_body(b->box_body());
    }

    /* We don't do flipped teleporting when we're a client - it's all managed on the server */
    if(!is_client()) {
        b->signal_flipped().connect([=](smlt::ActorPtr car) {
            auto pos = car->absolute_position();
            pos.y = 5.0f;
            teleport(car, pos, smlt::Seconds(0.5f), TELEPORT_MODE_IF_NOT_TELEPORTING);
        });
    }

    car_count_++;
}

void GameScene::update_score_label() {
    score_label_->set_text(_F("{0} - {1}").format(
       teams_[TEAM_A].stats.goals,
       teams_[TEAM_B].stats.goals
    ));
}

void GameScene::update_waiting_count() {
    if(!waiting_) {
        auto ext = "png";
#if defined(__DREAMCAST__) || defined(DC99_SERVER)
        ext = "dtex";
#endif
        auto tex = overlay_->assets->new_texture_from_file(_F("assets/ui/horizontal_gradient.{0}").format(ext));
        waiting_ = overlay_->ui->new_widget_as_label("");
        waiting_->set_background_image(tex);
        waiting_->set_background_colour(smlt::Colour(1.0f, 1.0f, 1.0f, 0.75f));
        waiting_->set_padding(32, 32, 4, 4);
        waiting_->set_text_colour(smlt::Colour::WHITE);
        waiting_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
    }

    if(config->type == GAME_TYPE_NETWORK_SERVER || config->type == GAME_TYPE_ONLINE_SERVER) {
        auto remaining = waiting_count();
        if(remaining > 0) {
            waiting_->set_text(_T("PLAYERS LEFT TO JOIN: ") + _F("{0}").format(remaining));
        } else {
            waiting_->set_text(_T("EVERYONE'S READY! PRESS A TO PLAY!"));
        }
    } else if(is_online_game(config->type)) {
        waiting_->set_text(_T("WAITING FOR THE OTHER PLAYERS!"));
    }

    waiting_->set_anchor_point(0.5f, 0.0f);
    waiting_->move_to(window->width() / 2, window->height() / 2);
}

void GameScene::change_status(GameStatus new_status) {
    if(status_ == new_status) {
        return;
    }

    /* If we're leaving kick-off mode, or entering restart mode, then resume
     * after 3 seconds */
    if(status_ == GAME_STATUS_KICKOFF || new_status == GAME_STATUS_RESTART) {
        pause_camera_follow();
        start_countdown();

        if(title_) {
            title_->destroy();
            title_ = nullptr;
        }

        /* End the fly cameras */
        end_fly_cams();
    }

    status_ = new_status;

    /* If we're entering kick-off mode, then pause */
    if(status_ == GAME_STATUS_KICKOFF || status_ == GAME_STATUS_RESTART) {
        pause_all_behaviours();
    }

    if(is_server() && status_ == GAME_STATUS_FINISHED) {
        /* Stop watching for disconnections */
        client_disconnected_conn_.disconnect();

        send_match_finished(config->dedicated ? 3 : 10);
    }
}

void GameScene::send_match_finished(int copies) {
    /* Force the summary screen */
    netmsg::GameFinishedMessage msg;
    msg.force_quit = 0;
    msg.team_a_goals = teams_[TEAM_A].stats.goals;
    msg.team_b_goals = teams_[TEAM_B].stats.goals;
    msg.team_a_shots = teams_[TEAM_A].stats.shots;
    msg.team_b_shots = teams_[TEAM_B].stats.shots;
    msg.team_a_shots_on_target = teams_[TEAM_A].stats.shots_on_target;
    msg.team_b_shots_on_target = teams_[TEAM_B].stats.shots_on_target;
    msg.team_a_possession_time = teams_[TEAM_A].stats.posession_time;
    msg.team_b_possession_time = teams_[TEAM_B].stats.posession_time;
    /* UDP == unreliable */
    for(int i = 0; i < copies; ++i) {
        config->network_manager->server()->send(netmsg::GameFinishedMessage::MessageID, msg);
    }
}

void GameScene::on_goal_scored() {
    if(status_ != GAME_STATUS_PLAYING) {
        return;
    }

    status_ = GAME_STATUS_CELEBRATION;

    pause_camera_movement();
    update_score_label();
    halt_game();
    fling_cars();
    explode_ball();
    start_goal_message();
}

bool GameScene::on_game_finish() {
    if(status_ == GAME_STATUS_FINISHED) {
        return true;
    }

    change_status(GAME_STATUS_FINISHED);

#if BENCHMARK_MODE
    smlt::get_app()->stop_running();
#else
    halt_game();

    if(config->auto_mode) {
        scenes->activate("main");
        return false;
    }

    auto sound = stage_->assets->find_sound("Airhorn");
    if(sound) {
        stage_camera_->play_sound(
            sound, smlt::AUDIO_REPEAT_NONE, smlt::DISTANCE_MODEL_AMBIENT
        );
    }

    /* DC99: a word for the winner. In split screen whoever wins is on this console */
    const int margin = teams_[TEAM_A].stats.goals - teams_[TEAM_B].stats.goals;
    bool we_won = false;
    for(int i = 0; i < config->car_count; ++i) {
        const bool here = is_client() ? i == my_car_ : config->car_configs[i].game_controller == GAME_CONTROLLER_PLAYER;
        if(here && margin != 0 && config->car_configs[i].team == (margin > 0 ? TEAM_A : TEAM_B)) we_won = true;
    }
    if(we_won) congratulate_in_ = 1.8f;   /* after the horn */

    display_match_summary();
#endif

    /* Resume pinging the server so that people can join while we return
     * to the lobby */
    set_game_discoverable(true);

    return true;
}

void GameScene::explode_ball() {
    activate_ball_ring();

    auto ps = stage_->new_particle_system(stage_->assets->find_particle_script("ExplodeBall"));
    ps->move_to(ball_->absolute_position());
    ps->set_render_priority(smlt::RENDER_PRIORITY_ABSOLUTE_FOREGROUND);
    ps->destroy_after(smlt::Seconds(2.0f));

    auto sound = stage_->assets->find_sound("Explode");
    auto playing_sound = ball_->play_sound(sound);
    playing_sound->set_reference_distance(250.0f);

    ball_->set_visible(false);
}

void GameScene::fling_cars() {
    if(config->type == GAME_TYPE_ONLINE_CLIENT) {
        physics->set_gravity(GRAVITY * 0.25f);   /* DC99: same as the server, so our copies agree */
        return;  // Disable this for now
    }

    const float fling_force = 5000.0f;

    physics->set_gravity(GRAVITY * 0.25f);

    for(auto& car: cars_) {
        if(car) {
            auto body = car->behaviour<SphereCarBehaviour>()->sphere_body();
            if(body) {
                auto dir = (ball_->position().x > 0.0f) ? -smlt::Vec3::RIGHT : smlt::Vec3::RIGHT;
                dir.y = 0.25f;
                body->add_acceleration_force(dir.normalized() * fling_force);
            }
        }
    }
}

void GameScene::reset_pitch(float teleport_delay) {
    if(config->type == GAME_TYPE_ONLINE_CLIENT) {
        physics->set_gravity(GRAVITY);
        return;  // Disable this for now
    }

    //auto b = ball_->behaviour<BallBehaviour>()->body();
    float y = ball_->aabb().max_dimension() * 0.5f;

    teleport(ball_, smlt::Vec3(0, y, 0), smlt::Seconds(teleport_delay + 0.5f));

    /*
    b->move_to(smlt::Vec3(0, y, 0));
    b->rotate_to(smlt::Quaternion());

    b->set_linear_velocity(smlt::Vec3());
    b->set_angular_velocity(smlt::Vec3());
    ball_->set_visible(true);*/

    physics->set_gravity(GRAVITY);
    int i = 0;
    for(auto& car: cars_) {
        if(car) {
            teleport(car, calc_starting_position(i++), smlt::Seconds(teleport_delay));
        }
    }

    auto sound = stage_->assets->find_sound("Whistle");
    /* DC99: left positional, so all but silent, as in retail. The countdown sound already
     * ends with a whistle and this 7 kHz one is piercing on top of it */
    stage_camera_->play_sound(sound);
}

smlt::Vec3 GameScene::calc_starting_position(int car_index) {
    /* Here we calculate the position of the spawn point, by placing on a circle
     * depending on the car_count */

    float pitch_length = std::abs(
        teams_[TEAM_A].goal_bounds.min().x - teams_[TEAM_B].goal_bounds.min().x
    );

    auto team = cars_[car_index]->behaviour<SphereCarBehaviour>()->team();
    int team_pos = 0;

    for(int i = 0; i < car_index; ++i) {
        auto iteam = cars_[i]->behaviour<SphereCarBehaviour>()->team();
        if(iteam == team) {
            team_pos++;
        }
    }

    smlt::Vec3 p;
    p.x = pitch_length * 0.25f;
    p.y = car_body_->aabb().height();
    p.z = 30.0f;

    if(team == TEAM_A) {
        p.x *= -1.0f;
    }

    if(config->car_count > 2) {
        if(team_pos == 0) {
            p.z *= -1.0f;
        }
    } else {
        p.z = 0.0f;
    }

    return p;
}

float GameScene::snapshot_time(const netmsg::SnapshotMessage& msg) const {
    return float(msg.snapshot) * NETWORK_SNAPSHOT_RATE;
}

void GameScene::broadcast_game_ready_if_necessary() {
    if(!is_server()) {
        return;
    }

    auto& nm = config->network_manager;
    if(!waiting_count()) {
        netmsg::GameReadyMessage msg;

        /* Unreliable UDP, so just flood packets to make sure that everyone knows the
         * game has started! */
        for(int i = 0; i < (config->dedicated ? 3 : 20); ++i) {
            nm->server()->send(netmsg::GameReadyMessage::MessageID, msg);
        }
    }
}

void GameScene::send_client_input_if_necessary(float dt) {
    if(!client_controller_) {
        return;
    }

    if(!is_client()) {
        return;
    }

    time_since_last_input_broadcast_ += dt;
    watch_line(dt);
    /* The later the server hears about the stick, the more it has to put our car right afterwards. With a
     * network adapter there's room to say it every frame; by modem, at once when something really changes */
    static const bool lan = has_lan_adapter();
    const bool every_frame = lan && !line_.slow;
    const bool changed = !line_.slow && (
        jumps_pressed_ != sent_input_.jump_count || std::abs(my_input_.boost - sent_input_.boost) > 0.4f ||
        std::abs(my_input_.rtrigger - sent_input_.rtrigger) > 0.4f || std::abs(my_input_.ltrigger - sent_input_.ltrigger) > 0.4f ||
        std::abs(my_input_.x - sent_input_.x) > 0.25f || std::abs(my_input_.y - sent_input_.y) > 0.25f);
    const float every = INPUT_SNAPSHOT_RATE * (line_.slow ? 2.0f : 1.0f);
    if(time_since_last_input_broadcast_ >= every || every_frame || changed) {
        time_since_last_input_broadcast_ = std::max(0.0f, std::min(every, time_since_last_input_broadcast_ - every));
        sent_input_ = my_input_;
        sent_input_.jump_count = jumps_pressed_;

        netmsg::ClientInputMessage msg;

        /* DC99: exactly what our own car is being driven with, see update_own_input() */
        auto pack_float = [](float x) -> int8_t {
            return smlt::clamp(x * 127.0f + (x < 0.0f ? -0.5f : 0.5f), -127.0f, 127.0f);
        };

        const float ltrigger = my_input_.ltrigger, rtrigger = my_input_.rtrigger;
        const float x = my_input_.x, y = my_input_.y, boost = my_input_.boost;

        msg.sequence = ++client_input_counter_;
        msg.ltrigger = pack_float(std::max(0.0f, ltrigger));
        if(my_input_.rc) msg.ltrigger = int8_t(uint8_t(msg.ltrigger) | 0x80);
        msg.rtrigger = pack_float(rtrigger);
        msg.x = pack_float(x);
        msg.y = pack_float(y);
        msg.boost = pack_float(std::max(0.0f, boost));
        if(line_.slow) msg.boost = int8_t(uint8_t(msg.boost) | 0x80);
        msg.jump = jumps_pressed_;
        input_sent_us_[msg.sequence % INPUT_HISTORY] = app->time_keeper->now_in_us();
        input_sent_tick_[msg.sequence % INPUT_HISTORY] = tick_;

        assert(config->network_manager->has_client());

        config->network_manager->client()->send(
            netmsg::ClientInputMessage::MessageID,
            msg
        );
    }

    if(time_since_last_input_broadcast_ > (every * 3)) {
        S_WARN_ONCE("Couldn't keep up with input snapshots. Resetting timer...");
        time_since_last_input_broadcast_ = 0.0f;
    }
}

void GameScene::broadcast_snapshot_if_necessary(float dt) {
    if(!is_server()) {
        return;
    }

    time_since_last_snapshot_broadcast_ += dt;

    if(time_since_last_snapshot_broadcast_ >= NETWORK_SNAPSHOT_RATE) {
        time_since_last_snapshot_broadcast_ -= NETWORK_SNAPSHOT_RATE;

        netmsg::SnapshotMessage msg = generate_snapshot();
        assert(config->network_manager->has_server());

        /* Only send snapshots to clients who are ready and waiting */
        ++snapshots_sent_;
        for(auto& cid: ready_clients_) {
            if(client_inputs_[cid].slow_line && (snapshots_sent_ & 1)) continue;
            msg.input_ack = last_received_client_inputs_[cid];
            msg.ack_age = std::min(255, int(uint16_t(tick_ - input_received_tick_[cid])));
            config->network_manager->server()->send(netmsg::SnapshotMessage::MessageID, msg, cid);
        }
    }

    /* This exists to catch the case that the framerate is slower than the snapshot
     * rate and we can't keep up. */
    if(time_since_last_snapshot_broadcast_ > (NETWORK_SNAPSHOT_RATE * 3)) {
        S_WARN_ONCE("Couldn't keep up with snapshot submission, resetting...");
        time_since_last_snapshot_broadcast_ = 0.0f;
    }
}

netmsg::SnapshotMessage GameScene::generate_snapshot() {
    netmsg::SnapshotMessage msg;

    /* We generate the snapshot number from the snapshot time, this allows us
     * to ensure that on the client side we can reassemble the snapshot time without
     * actually sending it */

    msg.snapshot = smlt::fast_divide(snapshot_time_, NETWORK_SNAPSHOT_RATE);
    msg.tick = tick_;
    msg.goals[0] = teams_[TEAM_A].stats.goals;
    msg.goals[1] = teams_[TEAM_B].stats.goals;
    msg.seconds_left = (status_ == GAME_STATUS_KICKOFF) ? netmsg::SnapshotMessage::NOT_STARTED
                                                        : uint16_t(std::max(0.0f, time_remaining_in_seconds_));

    auto bb = ball_->behaviour<BallBehaviour>()->body();
    msg.ball.state = (!ball_->is_visible()) ? netmsg::SnapshotMessage::OBJECT_STATE_TELEPORTING : 0;
    msg.ball.position = bb->position();
    msg.ball.rotation = bb->rotation();

    assert(!std::isnan(msg.ball.position.x));
    assert(!std::isnan(msg.ball.position.y));
    assert(!std::isnan(msg.ball.position.z));

    for(std::size_t i = 0; i < config->car_count; ++i) {
        auto cb = cars_[i]->behaviour<SphereCarBehaviour>();
        assert(cb);

        auto b = cb->sphere_body();
        assert(b);
        auto car_body = cb->box_body();

        msg.cars[i].state = (!cars_[i]->is_visible()) ? netmsg::SnapshotMessage::OBJECT_STATE_TELEPORTING : 0;
        if(cb->was_boosting_last_frame()) {
            msg.cars[i].state |= netmsg::SnapshotMessage::OBJECT_STATE_BOOSTING;
        }

        msg.cars[i].position = b->position();
        msg.cars[i].rotation = car_body->rotation();
        if(controllers_[i]) {
            const float gas = controllers_[i]->acceleration();
            msg.cars[i].throttle = gas > 0.01f ? gas : -controllers_[i]->reverse();
        }
    }

    return msg;
}


/* Lerp is clamped. We want to explicitly extrapolate past 1.0 here */
static smlt::Vec3 extrapolate(const smlt::Vec3& a, const smlt::Vec3& b, float t) {
    return smlt::Vec3(
        smlt::fast_fmaf((b.x - a.x), t, a.x),
        smlt::fast_fmaf((b.y - a.y), t, a.y),
        smlt::fast_fmaf((b.z - a.z), t, a.z)
    );
}

static smlt::Quaternion extrapolate(const smlt::Quaternion& a, const smlt::Quaternion& b, float t) {
    return a.slerp(b, t);

    //    auto rot = b * a.inversed(); // rot is the rotation from t1 to t2
    //    auto axis_angle = rot.to_axis_angle();
    //    if(axis_angle.angle.value > 180.0f) axis_angle.angle.value -= 360;  // assume the shortest path
    //    axis_angle.angle.value = std::fmod(axis_angle.angle.value * t, 360); // multiply angle by the factor
    //    return smlt::Quaternion(axis_angle.axis, axis_angle.angle) * a; // combine with first rotation
}

void GameScene::apply_snapshot(const netmsg::SnapshotMessage &prev,
                               const netmsg::SnapshotMessage &next,
                               const float st)
{
    if(!is_client()) {
        return;
    }

    auto bb = ball_->behaviour<BallBehaviour>();
    auto ball_body = bb->body();

    float a = snapshot_time(prev);
    float b = snapshot_time(next);
    float c = st;
    float d = (b - a);
    float t = (d != 0.0f) ? (c - a) / d : 0.0f;

    // We allow a small amount of extrapolation, but if packet loss is really
    // bad this will result in cars jumping around.
    t = smlt::clamp(t, 0.0f, 1.25f);

    /* DC99: the speed it really had, so touching it here does something sensible. A teleport isn't a speed */
    auto place = [&](smlt::behaviours::impl::DynamicBody* body, const smlt::Vec3& from, const smlt::Vec3& to, const smlt::Vec3& extra) {
        const auto way = to - from;
        const bool far = way.length_squared() > 40.0f * 40.0f;
        body->move_to((far ? to : extrapolate(from, to, t)) + extra);
        body->set_linear_velocity(far || d <= 0.0f ? smlt::Vec3() : way * (1.0f / d));
    };

    if(ball_body && !(predicting_ && guessed(0))) {
        if(ball_carry_.x > 1e8f) ball_carry_ = ball_body->position() - extrapolate(prev.ball.position, next.ball.position, t);
        ball_carry_ -= ball_carry_ * std::min(1.0f, app->time_keeper->delta_time() * 1.5f);
        if(ball_carry_.length_squared() < 0.0001f || ball_carry_.length_squared() > 60.0f * 60.0f) ball_carry_ = smlt::Vec3();
        place(ball_body, prev.ball.position, next.ball.position, ball_carry_);
        ball_body->rotate_to(extrapolate(prev.ball.rotation, next.ball.rotation, t));
    }

    for(std::size_t i = 0; i < config->car_count; ++i) {
        if(!cars_[i] || (predicting_ && guessed(i + 1))) continue;
        auto cb = cars_[i]->behaviour<SphereCarBehaviour>();
        auto car_body = cb->sphere_body();
        assert(car_body);

        auto car_representation = cb->box_body();

        if(!car_body) {
            S_ERROR("No body attached to car behaviour");
            continue;
        }

        place(car_body, prev.cars[i].position, next.cars[i].position, smlt::Vec3());
        if(auto remote = dynamic_cast<RemoteController*>(controllers_[i].get())) {
            remote->throttle = 0.0f;        /* the snapshots move it, not its engine */
            remote->boosting = false;
        }
        car_representation->rotate_to(extrapolate(prev.cars[i].rotation, next.cars[i].rotation, t));

        bool is_boosting = (next.cars[i].state & netmsg::SnapshotMessage::OBJECT_STATE_BOOSTING);
        cb->boost_trail()->set_emitters_active(is_boosting);
    }

    if(!(predicting_ && guessed(0))) ball_->set_visible(!(next.ball.state & netmsg::SnapshotMessage::OBJECT_STATE_TELEPORTING));
    for(int i = 0; i < config->car_count; ++i) {
        if(!cars_[i] || (predicting_ && guessed(i + 1))) continue;
        bool visible = !(next.cars[i].state & netmsg::SnapshotMessage::OBJECT_STATE_TELEPORTING);
        cars_[i]->set_visible(visible);

        if(cars_[i]->data->exists("Marker")) {
            cars_[i]->data->get<smlt::ActorPtr>("Marker")->set_visible(visible);
        }
    }
}

void GameScene::display_match_summary() {
    if(match_summary_->is_visible()) {
        return;
    }

    if(onscreen_controls_) {
        onscreen_controls_->set_visible(false);
    }

    if(pause_button_) {
        pause_button_->set_visible(false);
    }

    auto find_car = [=](Team t) -> smlt::ActorPtr {
        for(int i = 0; i < config->car_count; ++i) {
            if(config->car_configs[i].team == t && cars_[i]) {
                return cars_[i];
            }
        }

        return nullptr;
    };

    /* Hide all cars */
    for(auto& c: cars_) {
        if(!c) {
            continue;
        }

        c->set_visible(false);
        auto b = c->behaviour<smlt::behaviours::RigidBody>();
        if(b) {
            b->disable();
        }

        if(c->data->exists("Marker")) {
            c->data->get<smlt::ActorPtr>("Marker")->set_visible(false);
        }
    }

    destroy_edge_indicators();

    /* Hide the ball. FIXME: Disable physics! */
    ball_->set_visible(false);
    ball_->move_to(0, 1000, 0);

    auto cam_pos = smlt::Vec3(0, 10, 20);
    auto dir0 = smlt::Quaternion(smlt::Vec3::UP, smlt::Degrees(160));
    auto dir1 = smlt::Quaternion(smlt::Vec3::DOWN, smlt::Degrees(160));

    auto apply_bilinear = [](smlt::ActorPtr a) {
        /* FIXME: Dreamcast hits an unaligned read at the if(sm) line
         * and I don't know why! */
#ifdef __DREAMCAST__
        return;
#else

        const auto& m = a->mesh(smlt::DETAIL_LEVEL_NEAREST);
        if(m) {
            const auto& sm = m->first_submesh();
            if(sm) {
                const auto& mat = sm->material();
                if(mat && mat->diffuse_map()) {
                    mat->diffuse_map()->set_texture_filter(smlt::TEXTURE_FILTER_BILINEAR);
                    return;
                }
            }
        }

        S_WARN("Couldn't set bilinear filter");
#endif
    };

    /* Position cars */
    if(teams_[TEAM_A].stats.goals == teams_[TEAM_B].stats.goals) {
        /* Draw */
        auto car0 = find_car(TEAM_A);
        auto car1 = find_car(TEAM_B);
        car0->set_visible(true);
        car1->set_visible(true);

        apply_bilinear(car0);
        apply_bilinear(car1);

        auto car0pos = smlt::Vec3(-5, 2.5, 0);
        auto car1pos = smlt::Vec3(5, 2.5, 0);
        teleport(car0, car0pos, smlt::Seconds(0), TELEPORT_MODE_OVERRIDE, &dir0, [=]() {
            if(car0->data->exists("Marker")) {
                car0->data->get<smlt::ActorPtr>("Marker")->set_visible(false);
            }
        });

        teleport(car1, car1pos, smlt::Seconds(0), TELEPORT_MODE_OVERRIDE, &dir1, [=]() {
            if(car1->data->exists("Marker")) {
                car1->data->get<smlt::ActorPtr>("Marker")->set_visible(false);
            }
        });
    } else if(teams_[TEAM_A].stats.goals > teams_[TEAM_B].stats.goals) {
        /* Team A won */
        auto car0 = find_car(TEAM_A);
        auto car0pos = smlt::Vec3(0, 2.5, 0);
        teleport(car0, car0pos, smlt::Seconds(0), TELEPORT_MODE_OVERRIDE, &dir0, [=]() {
            if(car0->data->exists("Marker")) {
                car0->data->get<smlt::ActorPtr>("Marker")->set_visible(false);
            }
        });

        apply_bilinear(car0);
    } else {
        /* Team B won */
        auto car0 = find_car(TEAM_B);
        auto car0pos = smlt::Vec3(0, 2.5, 0);
        teleport(car0, car0pos, smlt::Seconds(0), TELEPORT_MODE_OVERRIDE, &dir0, [=]() {
            if(car0->data->exists("Marker")) {
                car0->data->get<smlt::ActorPtr>("Marker")->set_visible(false);
            }
        });

        apply_bilinear(car0);
    }

    /* Reposition camera */
    auto b = stage_camera_->behaviour<CameraBehaviour>();
    if(b) {
        b->disable();
    }

    stage_camera_->move_to(cam_pos);
    stage_camera_->look_at(0, 2, 0);

    /* Update the score values */
    match_summary_widgets_.team_a_goals_->set_text(_F(" {0}").format(teams_[TEAM_A].stats.goals));
    match_summary_widgets_.team_b_goals_->set_text(_F("{0} ").format(teams_[TEAM_B].stats.goals));
    match_summary_widgets_.team_a_shots_->set_text(_F(" {0}").format(teams_[TEAM_A].stats.shots));
    match_summary_widgets_.team_b_shots_->set_text(_F("{0} ").format(teams_[TEAM_B].stats.shots));
    match_summary_widgets_.team_a_shots_on_target_->set_text(_F(" {0}").format(teams_[TEAM_A].stats.shots_on_target));
    match_summary_widgets_.team_b_shots_on_target_->set_text(_F("{0} ").format(teams_[TEAM_B].stats.shots_on_target));

    float total_possession = teams_[TEAM_A].stats.posession_time + teams_[TEAM_B].stats.posession_time;
    float team_a_p = (teams_[TEAM_A].stats.posession_time / total_possession) * 100.0f;
    float team_b_p = (teams_[TEAM_B].stats.posession_time / total_possession) * 100.0f;
    auto round = [](float x) -> int {
        float r = x - int(x);
        return (r >= 0.5f) ? int(x) + 1 : int(x);
    };

    match_summary_widgets_.team_a_possession_->set_text(_F(" {0}%").format(round(team_a_p)));
    match_summary_widgets_.team_b_possession_->set_text(_F("{0}%  ").format(round(team_b_p)));

    match_summary_->set_visible(true);

    leaderboard_submission_ = smlt::cr_async([=]() {
        send_leaderboard_request();
    });

    auto c = smlt::Colour(0.6f, 0.6f, 0.6f, 1.0f);
    set_menu_actions({
        MenuAction{'A', _T("CONTINUE"), "Fire1", [&]() {
            if(status_ == GAME_STATUS_FINISHED) {
                quit_match();
            }},
    }}, &c);
}

/* DC99: which camera distance is in use, under the pause menu */
/* DC99: how much boost is left. Only when one person plays on this screen */
void GameScene::update_boost_bar() {
    int mine = -1;
    if(is_client()) {
        mine = my_car_;
    } else {
        for(int i = 0; i < int(config->car_count); ++i) {
            if(!dynamic_cast<PlayerControllerGlobal*>(controllers_[i].get())) continue;
            if(mine != -1) return;
            mine = i;
        }
    }
    if(config->auto_mode || mine < 0 || !cars_[mine]) return;

    if(!boost_bar_) {
        boost_bar_ = overlay_->ui->new_widget_as_progress_bar(0.0f, 20.0f, 20.0f);
        boost_bar_->set_text("");
        boost_bar_->set_border_width(0);
        boost_bar_->resize(130 * ui_scale(), 12 * ui_scale());
        boost_bar_->set_anchor_point(0.0f, 0.0f);
        boost_bar_->move_to(36 * ui_scale(), 36 * ui_scale());
        boost_bar_->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.55f));
        boost_bar_->set_foreground_colour(smlt::Colour::from_bytes(255, 150, 30, 255));
    }
    /* In steps: every change means drawing it anew */
    const int level = int(cars_[mine]->behaviour<SphereCarBehaviour>()->boost_level() * 20.0f + 0.5f);
    if(level != boost_shown_) {
        boost_shown_ = level;
        boost_bar_->set_value(level);
    }
}

void GameScene::update_camera_label() {
    if(!camera_label_) {
        camera_label_ = overlay_->ui->new_widget_as_label("");
        camera_label_->set_font("Kanit", 30 * ui_scale(), smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC);
        camera_label_->set_anchor_point(0.5f, 0.0f);
        camera_label_->set_text_colour(smlt::Colour::WHITE);
        camera_label_->set_background_colour(smlt::Colour(0.0f, 0.0f, 0.0f, 0.5f));
        camera_label_->set_padding(12, 12, 2, 2);
        camera_label_->move_to(window->width() / 2, 48 * ui_scale());
    }
    char buf[96];
    int n = snprintf(buf, sizeof(buf), "X  CAMERA %d%%      B  STEERING %s", int(CameraBehaviour::distance() * 100.0f + 0.5f),
                     get_options()->rc ? "RC CAR" : "POINT");
    if(is_client()) {
        static const char* GUESS[] = {"EVERYTHING", "ONLY MY CAR", "NOTHING"};
        snprintf(buf + n, sizeof(buf) - n, "\nY  GUESSING %s", GUESS[get_options()->online_guess]);
    }
    camera_label_->set_text(buf);
    camera_label_->set_visible(true);
}

void GameScene::halt_game(bool value) {
    if(game_halted_ == value) {
        return;
    }

    game_halted_ = value;

    /* Enable/Disable all car controllers */
    for(auto& car: cars_) {
        if(car) {
            auto b = car->behaviour<SphereCarBehaviour>();
            if(b) {
                b->enable_controller(!value);
            }
        }
    }
}

bool GameScene::teleport(
        smlt::ActorPtr actor,
        const smlt::Vec3& position,
        const smlt::Seconds& duration,
        TeleportMode mode,
        const smlt::Quaternion* direction,
        std::function<void ()> done_cb) {
    if(config->type == GAME_TYPE_ONLINE_CLIENT) {
        /* Clients don't teleport (need particles though) */
        return false;
    }

    auto find_state = [=]() -> TeleportInfo* {
        auto it =std::find_if(teleport_states_.begin(), teleport_states_.end(), [&](const TeleportInfo& info) -> bool {
            return info.actor == actor;
        });
        return (it == teleport_states_.end()) ? nullptr : &(*it);
    };

    auto is_teleporting = [](const TeleportInfo& info) -> bool {
        return info.state == TELEPORT_STATE_READY || info.state == TELEPORT_STATE_TELEPORTING;
    };

    auto info = find_state();
    bool already_teleporting = info && is_teleporting(*info);

    if(already_teleporting) {
        if(mode == TELEPORT_MODE_IF_NOT_TELEPORTING) {
            /* Do nothing! We're teleporting already! */
            return false;
        }

        /* Remove the idle task, we'll add another one */
        info->state = TELEPORT_STATE_CANCELLED;
    } else {
        /* Hide everything */
        auto ps = stage_->new_particle_system(stage_->assets->find_particle_script("Teleport"));
        ps->move_to(actor->absolute_position());
        ps->set_render_priority(smlt::RENDER_PRIORITY_ABSOLUTE_FOREGROUND);
        ps->destroy_after(smlt::Seconds(2.0f));

        actor->set_visible(false);
        if(actor->data->exists("Marker")) {
            actor->data->get<smlt::ActorPtr>("Marker")->set_visible(false);
        }
    }

    TeleportInfo s;
    s.state = TELEPORT_STATE_READY;
    s.actor = actor;
    s.destination = position;
    s.time_left = duration.to_float();
    s.has_direction = bool(direction);
    s.direction = (s.has_direction) ? *direction : smlt::Quaternion();
    s.done_cb = done_cb;
    teleport_states_.push_back(s);

    return true;
}

void GameScene::update_teleports(float dt) {
    for(auto it = teleport_states_.begin(); it != teleport_states_.end(); ++it) {
        if(it->state == TELEPORT_STATE_READY || it->state == TELEPORT_STATE_TELEPORTING) {
            it->state = TELEPORT_STATE_TELEPORTING;
            it->time_left -= dt;
            if(it->time_left <= 0.0f) {
                auto actor = it->actor;
                auto position = it->destination;
                auto ps2 = stage_->new_particle_system(stage_->assets->find_particle_script("Teleport"));
                ps2->move_to(position);
                ps2->destroy_after(smlt::Seconds(2.0f));

                auto target = smlt::Vec3();
                auto dir = (target - smlt::Vec3(position.x, 0.0f, position.z));

                if(smlt::almost_equal(dir.length_squared(), 0.0f)) {
                    /* Avoid NaN */
                    dir = smlt::Vec3(1, 0, 0);
                } else {
                    dir.normalize();
                }

                auto rot = (it->has_direction) ? it->direction : smlt::Quaternion::look_rotation(dir).normalized();

                smlt::behaviours::impl::DynamicBody* body = actor->behaviour<smlt::behaviours::RigidBody>();
                if(!body) {
                    body = actor->behaviour<smlt::behaviours::KinematicBody>();
                }

                SphereCarBehaviour* carb = actor->behaviour<SphereCarBehaviour>();
                if(carb) {
                    carb->move_to(position);
                    carb->rotate_to(rot);
                    carb->stop_moving();
                } else if(body) {
                    body->set_angular_velocity(smlt::Vec3());
                    body->set_linear_velocity(smlt::Vec3());
                    body->rotate_to(rot);
                    body->move_to(position);
                    actor->move_to(position);
                    actor->rotate_to(rot);
                } else {
                    actor->move_to(position);
                    actor->rotate_to(rot);
                }

                actor->set_visible(true);
                if(actor->data->exists("Marker")) {
                    actor->data->get<smlt::ActorPtr>("Marker")->set_visible(true);
                }

                it->state = TELEPORT_STATE_DONE;
            }
        }
    }

    for(auto it = teleport_states_.begin(); it != teleport_states_.end();) {
        if(it->state == TELEPORT_STATE_DONE || it->state == TELEPORT_STATE_CANCELLED) {
            if(it->state == TELEPORT_STATE_DONE && it->done_cb) {
                it->done_cb();
            }

            it = teleport_states_.erase(it);
        } else {
            ++it;
        }
    }
}

bool SnapshotBuffer::push(const netmsg::SnapshotMessage &msg) {
    /* If we have entries, check that this is
         * more recent than the current head, if not
         * then return false.
         * Otherwise, insert the entry, and return true. */

    float t = owner_->snapshot_time(msg);

    auto push = (count_ == 0) || (entries_[current_].snapshot_time < t);

    if (push) {
        current_++;
        current_ = current_ % BUFFER_SIZE;
        entries_[current_] = Entry{t, msg};
        count_++;
        count_ = std::min(count_, (int) BUFFER_SIZE);
        return true;
    }

    S_INFO("Skipping old or duplicated snapshot: {0} vs {1}", t, entries_[current_].snapshot_time);
    return false;
}

std::pair<const netmsg::SnapshotMessage*, const netmsg::SnapshotMessage*> SnapshotBuffer::target_snapshots(float game_time_in_seconds) {
    if (current_ == -1) {
        S_WARN("No snapshots available for target");
        return std::make_pair(nullptr, nullptr);
    } else if (count_ == 1) {
        auto back = &entries_[current_].msg;
        return std::make_pair(back, back);
    } else if (count_ == 2) {
        auto back = &entries_[current_].msg;
        auto front = &entries_[(current_ - 1) % BUFFER_SIZE].msg;
        return std::make_pair(front, back);
    }

    auto i = current_;
    for(int j = 0; j < count_; ++j) {
        auto& rhs = entries_[i];
        auto& lhs = entries_[(i - 1) % BUFFER_SIZE];

        if (rhs.snapshot_time >= game_time_in_seconds && lhs.snapshot_time < game_time_in_seconds) {
            return std::make_pair(&lhs.msg, &rhs.msg);
        }

        i = (i - 1) % BUFFER_SIZE;
    }

    ++dry;   /* DC99: nothing newer to move towards (was a log line every frame) */

    auto rhs = &entries_[current_];
    auto lhs = &entries_[(current_ - 1) % BUFFER_SIZE];
    return std::make_pair(&lhs->msg, &rhs->msg);
}

void GameScene::build_edge_indicators() {
    int i = 0;

    auto tex = overlay_->assets->new_texture_from_file("assets/textures/indicator_smooth.png");

    smlt::Colour car_colours [] = {
        smlt::Colour::YELLOW,
        smlt::Colour::RED,
        smlt::Colour::BLUE,
        smlt::Colour::GREEN,
    };

    smlt::Colour* colour = car_colours;

    for(auto& config: config->car_configs) {
        if(config.game_controller == GAME_CONTROLLER_PLAYER) {
            EdgeIndicator new_indicator;
            new_indicator.car = cars_[i];
            new_indicator.indicator = overlay_->ui->new_widget_as_image(tex);
            new_indicator.indicator->set_visible(false);
            new_indicator.indicator->scale_to(ui_scale().to_float(),
                                              ui_scale().to_float(), 1.0f);
            new_indicator.indicator->set_background_colour(*colour++);
            edge_indicators_.push_back(new_indicator);
        }

        ++i;
    }
}

void GameScene::destroy_edge_indicators() {
    for(auto& i: edge_indicators_) {
        i.indicator->destroy();
    }

    edge_indicators_.clear();
}

void GameScene::update_edge_indicators() {
    for(auto& indicator: edge_indicators_) {
        auto projected_pos_maybe = stage_camera_->project_point(
            *window, smlt::Viewport(), indicator.car->absolute_position()
        );

        if(projected_pos_maybe) {
            auto projected_pos = projected_pos_maybe.value();
            float ihw = indicator.indicator->aabb().width() * 0.5f;
            float ihh = indicator.indicator->aabb().height() * 0.5f;
            float m = 4 * ui_scale(); // margin

            bool camera_active = (pipeline_->camera() == stage_camera_);
            bool car_onscreen =
                (projected_pos.x >= ihw && projected_pos.x < window->width() - ihw) &&
                (projected_pos.y >= ihw && projected_pos.y < window->height() - ihh);

            if(car_onscreen || !camera_active) {
                indicator.indicator->set_visible(false);
            } else {
                projected_pos.x = smlt::clamp(projected_pos.x, ihw + m, window->width() - ihw - m);
                projected_pos.y = smlt::clamp(projected_pos.y, ihh + m, window->height() - ihh - m);
                indicator.indicator->set_visible(true);
                indicator.indicator->set_anchor_point(0.5f, 0.5f);
                indicator.indicator->move_to(projected_pos.x, projected_pos.y, 0.0f);
            }
        } else {
            indicator.indicator->set_visible(false);
        }
    }
}
