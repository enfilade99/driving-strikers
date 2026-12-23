#!/usr/bin/env python3
"""DC99 patches applied to the Simulant 'legacy' engine source before building."""
import sys
root = sys.argv[1]
p = root + "/simulant/utils/kfs.cpp"
s = open(p).read()
old = """    if(::stat(path.c_str(), &result) == -1) {
        return std::make_pair(ret, false);
    }"""
new = """    if(::stat(path.c_str(), &result) == -1) {
#ifdef __DREAMCAST__
        /* DC99: stat() can fail where open() works - check by opening */
        int fd = ::open(path.c_str(), O_RDONLY);
        if(fd >= 0) {
            ::close(fd);
            ret.mode = S_IFREG;
            return std::make_pair(ret, true);
        }
#endif
        return std::make_pair(ret, false);
    }"""
assert old in s, "kfs.cpp lstat block not found"
s = s.replace(old, new, 1)
if "#include <fcntl.h>" not in s:
    s = "#include <fcntl.h>\n#include <unistd.h>\n" + s
open(p, "w").write(s)
print("patched", p)

p = root + "/simulant/application.cpp"
s = open(p).read()
old = "bool Application::run_frame() {"
assert old in s, "run_frame not found"
s = "volatile unsigned long dc99_frame_counter = 0;  /* DC99 black box heartbeat */\n" + s
s = s.replace(old, old + "\n    ++dc99_frame_counter;", 1)
open(p, "w").write(s)
print("patched", p)



# DC99: quaternion * vector read q.x/y/z through a Vec3* cast (strict-aliasing
# violation). GCC 15 reorders those reads, giving garbage rotations -> cars
# flung into the air. Copy the components properly.
p = root + "/simulant/math/operators.h"
s = open(p).read()
old = """    const Vec3* quat_vector = (Vec3*) (&q.x);
    const Vec3 uv = quat_vector->cross(v);
    const Vec3 uuv = quat_vector->cross(uv);"""
assert old in s, "quaternion operator not found"
s = s.replace(old, """    const Vec3 quat_vector(q.x, q.y, q.z);  /* DC99: no aliasing cast */
    const Vec3 uv = quat_vector.cross(v);
    const Vec3 uuv = quat_vector.cross(uv);""", 1)
open(p, "w").write(s)
print("patched", p)


# DC99: NullPartitioner erased find_if() results without checking for end().
# Removing any non-light node did lights_.erase(end()) - undefined behaviour that
# GCC 15's libstdc++ turns into abort(). This froze the game after every goal.
p = root + "/simulant/partitioners/null_partitioner.cpp"
s = open(p).read()
old = """        geometry_.erase(std::find_if(geometry_.begin(), geometry_.end(),
                                     [=](const StageNode* ent) -> bool {
            return ent == write.node;
        }));
        lights_.erase(std::find_if(lights_.begin(), lights_.end(),
                                   [=](const Light* ent) -> bool {
            return ent == write.node;
        }));"""
new = """        auto git = std::find_if(geometry_.begin(), geometry_.end(),
                                [=](const StageNode* ent) -> bool { return ent == write.node; });
        if(git != geometry_.end()) geometry_.erase(git);   /* DC99: never erase end() */
        auto lit = std::find_if(lights_.begin(), lights_.end(),
                                [=](const Light* ent) -> bool { return ent == write.node; });
        if(lit != lights_.end()) lights_.erase(lit);"""
assert old in s, "null partitioner block not found"
s = s.replace(old, new, 1)
open(p, "w").write(s)
print("patched", p)


# DC99: per-stage frame timing for the on-screen performance readout
p = root + "/simulant/application.cpp"
s = open(p).read()
timing = """
#include "time_keeper.h"
float dc99_ms[6] = {0, 0, 0, 0, 0, 0};   /* fixed, update, late+gc, draw, swap, steps */
static inline uint64_t dc99_now_us() {
    return smlt::TimeKeeper::now_in_us();   /* steady_clock only ticks about once a second here */
}
"""
s = s.replace("volatile unsigned long dc99_frame_counter = 0;", "volatile unsigned long dc99_frame_counter = 0;" + timing, 1)
reps = [
  ("    run_fixed_updates();\n    run_update(dt);\n",
   "    uint64_t dc99_t0 = dc99_now_us();\n    run_fixed_updates();\n    uint64_t dc99_t1 = dc99_now_us();\n    run_update(dt);\n    uint64_t dc99_t2 = dc99_now_us();\n"),
  ("            S_PROFILE_SECTION(\"compositor\");\n",
   "            uint64_t dc99_t3 = dc99_now_us();\n            S_PROFILE_SECTION(\"compositor\");\n"),
  ("            signal_pre_swap_();\n",
   "            uint64_t dc99_t4 = dc99_now_us();\n            signal_pre_swap_();\n"),
  ("            window_->swap_buffers();\n",
   "            window_->swap_buffers();\n            uint64_t dc99_t5 = dc99_now_us();\n"
   "            const float k = 0.05f; /* smoothed, in ms */\n"
   "            dc99_ms[0] += k * ((dc99_t1 - dc99_t0) / 1000.0f - dc99_ms[0]);\n"
   "            dc99_ms[1] += k * ((dc99_t2 - dc99_t1) / 1000.0f - dc99_ms[1]);\n"
   "            dc99_ms[2] += k * ((dc99_t3 - dc99_t2) / 1000.0f - dc99_ms[2]);\n"
   "            dc99_ms[3] += k * ((dc99_t4 - dc99_t3) / 1000.0f - dc99_ms[3]);\n"
   "            dc99_ms[4] += k * ((dc99_t5 - dc99_t4) / 1000.0f - dc99_ms[4]);\n"),
]
for a, b in reps:
    assert a in s, "timing anchor missing: " + a[:40]
    s = s.replace(a, b, 1)
open(p, "w").write(s)
print("patched", p, "(frame timing)")


# DC99: audio thread - sleep instead of busy-yield, and measure its CPU use
p = root + "/simulant/sound.cpp"
s = open(p).read()
a = """        if(dt < update_rate) {
            thread::yield();
            continue;
        }
"""
assert a in s, "audio wait anchor missing"
s = s.replace(a, """        if(dt < update_rate) {
            thread::sleep(5);
            continue;
        }
        uint64_t dc99_a0 = get_app()->time_keeper->now_in_us();
""", 1)
b = """        last_time = now;
    }

    S_INFO("Stopping audio thread");"""
assert b in s, "audio loop end anchor missing"
s = s.replace(b, """        last_time = now;
        {
            static uint64_t win_start = 0, busy = 0;
            uint64_t a1 = get_app()->time_keeper->now_in_us();
            busy += a1 - dc99_a0;
            if(!win_start) win_start = a1;
            if(a1 - win_start >= 1000000) {
                ::dc99_audio_pct = 100.0f * float(busy) / float(a1 - win_start);
                busy = 0; win_start = a1;
            }
        }
    }

    S_INFO("Stopping audio thread");""", 1)
s = s.replace("namespace smlt {", "float dc99_audio_pct = 0.0f;\nnamespace smlt {", 1)
open(p, "w").write(s)
print("patched", p, "(audio thread)")


# DC99: log calls below the current level used to build their text (string
# formatting + allocations) before being thrown away - hundreds per frame in
# the renderer. Check the level first.
import re
p = root + "/simulant/logging.h"
s = open(p).read()
n = 0
for lvl, fn in (("VERBOSE", "verbose"), ("DEBUG", "debug"), ("INFO", "info")):
    pat = re.compile(r"#define S_%s\(str, \.\.\.\) \\\n    smlt::%s\((_F\(str\)\.format\(__VA_ARGS__\)[^\n]*)\)\n" % (lvl, fn))
    s, k = pat.subn(lambda m: "#define S_%s(str, ...) \\\n    do { if(smlt::dc99_log_level >= smlt::LOG_LEVEL_%s) smlt::%s(%s); } while(0)\n" % (lvl, lvl, fn, m.group(1)), s)
    n += k
assert n == 6, "log macro patch matched %d" % n
s = s.replace("class Logger;", "class Logger;\nextern int dc99_log_level;", 1)
a = """    void set_level(LogLevel level) {
        level_ = level;"""
assert a in s
s = s.replace(a, a + """
        if(name_ == "/") dc99_log_level = level;""", 1)
open(p, "w").write(s)
p = root + "/simulant/logging.cpp"
s = open(p).read()
s = s.replace("namespace smlt {", "namespace smlt {\nint dc99_log_level = LOG_LEVEL_DEBUG;", 1)
open(p, "w").write(s)
print("patched logging (level check before formatting)")


# DC99 fast path for static triangle meshes (stadiums, cars, ball).
# tools/engine/: dc99_bake.h (mesh -> chip-format strips), dc99_loop.h (SH4 loop),
# dc99_fast.h (interface). Static meshes are baked once, then each frame sent to
# the graphics chip in one pass instead of through GLdc's copy/convert/clip steps.
import os, shutil
here = os.path.dirname(os.path.abspath(__file__))
gl = root + "/deps/libgl/GL"
if not os.path.isdir(gl):
    gl = root + "/simulant/deps/libgl/GL"
vis_dir = root + "/simulant/renderers/gl1x"
for f in ("dc99_fast.h", "dc99_loop.h"):
    shutil.copy(here + "/engine/" + f, gl + "/" + f)
for f in ("dc99_fast.h", "dc99_bake.h"):
    shutil.copy(here + "/engine/" + f, vis_dir + "/" + f)

def sub(path, pairs):
    t = open(path).read()
    for a, b in pairs:
        assert t.count(a) == 1, "%s: anchor found %d times: %s" % (path, t.count(a), a[:70])
        t = t.replace(a, b)
    open(path, "w").write(t)
    print("patched", path, "(fast path)")

# --- GLdc: queue a baked mesh as a marker inside the normal polygon list
open(gl + "/draw.c", "a").write("""
/* ---- DC99 fast path ---- */
#include "dc99_fast.h"
#define DC99_MARK 0xDC990001u
#define DC99_ARENA (64 * 1024)
typedef struct { Matrix4x4 mat; const void* verts; uint32_t nruns; float du, dv; uint32_t pad[4]; DC99Run runs[]; } DC99Record;
static uint8_t __attribute__((aligned(32))) dc99_arena[DC99_ARENA];
static uint32_t dc99_arena_used = 0;

void dc99GLFrameReset(void) { dc99_arena_used = 0; }

int dc99GLDrawBaked(const void* verts, const DC99Run* runs, uint32_t nruns, float du, float dv) {
    if(!nruns) return 1;
    if(_glIsLightingEnabled()) return 0;
    uint32_t bytes = (sizeof(DC99Record) + nruns * sizeof(DC99Run) + 31) & ~31u;
    if(dc99_arena_used + bytes > DC99_ARENA) return 0;

    PolyList* out = _glActivePolyList();
    uint32_t size = aligned_vector_size(&out->vector);
    GLboolean header = (size == 0) || _glGPUStateIsDirty();
    aligned_vector_extend(&out->vector, 1 + (header ? 1 : 0));
    Vertex* v = (Vertex*) aligned_vector_at(&out->vector, size);
    if(header) {
        apply_poly_header((PolyHeader*) v, GL_FALSE, out, 0);
        _glGPUStateMarkClean();
        ++v;
    }

    DC99Record* rec = (DC99Record*) (dc99_arena + dc99_arena_used);
    dc99_arena_used += bytes;
    _glMatrixLoadModelViewProjection();
    DownloadMatrix4x4(&rec->mat);
    rec->verts = verts;
    rec->nruns = nruns;
    rec->du = du; rec->dv = dv;
    for(uint32_t i = 0; i < nruns; ++i) rec->runs[i] = runs[i];

    v->flags = DC99_MARK;
    *((DC99Record**) &v->xyz[0]) = rec;
    return 1;
}
""")

# --- GLdc: skip copying normals and second texture coords nobody uses
sub(gl + "/draw_fastpath.inc", [
    ("        start = aligned_vector_at(target->extras, min);\n",
     "        if(!_glIsLightingEnabled()) continue;   /* DC99: the rest is only used for lighting */\n\n"
     "        start = aligned_vector_at(target->extras, min);\n"),
])

# --- GLdc: play the markers back when the lists are sent to the chip
sh4 = gl + "/platforms/sh4.c"
sub(sh4, [
    ("""void SceneListSubmit(Vertex* vertices, int n) {
    TRACE();

    /* You need at least a header, and 3 vertices to render anything */
    if(n < 4) {
        return;
    }

    PVR_SET(SPAN_SORT_CFG, 0x0);

    //Set PVR DMA registers
    *PVR_LMMODE0 = 0;
    *PVR_LMMODE1 = 0;
""", """#include "../dc99_fast.h"
#include "../dc99_loop.h"
#define DC99_MARK 0xDC990001u
typedef struct { Matrix4x4 mat; const void* verts; uint32_t nruns; float du, dv; uint32_t pad[4]; DC99Run runs[]; } DC99Record;
static void dc99_replay(const Vertex* mark);

static void dc99_submit_core(Vertex* vertices, int n) {
"""),
    ("    int visible_mask = 0;\n    sq_dest_addr = (uintptr_t)SQ_MASK_DEST(PVR_TA_INPUT);\n",
     "    int visible_mask = 0;\n"),
    ("""        if(is_header(v0)) {
            _glPushHeaderOrVertex(v0, 1);
""", """        if(is_header(v0)) {
            if(v0->flags == DC99_MARK) dc99_replay(v0);
            else _glPushHeaderOrVertex(v0, 1);
"""),
    ("""        assert(!is_header(v1));
""", """        assert(!is_header(v1));

        /* DC99: a separate, fully visible triangle (the common case) in one go */
        if(!queued_vertex && v2 && v2->flags == GPU_CMD_VERTEX_EOL && v0->flags == GPU_CMD_VERTEX &&
           v1->flags == GPU_CMD_VERTEX && v0->xyz[2] >= -v0->w && v1->xyz[2] >= -v1->w && v2->xyz[2] >= -v2->w) {
            _glPerspectiveDivideVertex(v0, 3);
            _glPushHeaderOrVertex(v0, 3);
            i += 2; v0 += 2;
            visible_mask = 0;
            continue;
        }
"""),
    ("""    SUBMIT_QUEUED_VERTEX(GPU_CMD_VERTEX_EOL);

    sq_wait();
}
""", """    SUBMIT_QUEUED_VERTEX(GPU_CMD_VERTEX_EOL);
    if(n > 0 && vertices[n - 1].flags == DC99_MARK) dc99_replay(&vertices[n - 1]);
}

/* Strips that may cross the near plane. Most turn out not to: those are sent as
 * they are. The rest become separate triangles for the normal clipping code. */
static void dc99_clip_run(const Vertex* s, uint32_t n, float du, float dv) {
    static Vertex __attribute__((aligned(32))) strip[48];      /* baked strips are 42 at most */
    static Vertex __attribute__((aligned(32))) tri[3];
    while(n) {
        uint32_t k = 0, behind = 0, last;
        do {
            Vertex* o = &strip[k];
            PREFETCH(s + 2);
            last = (s->flags == GPU_CMD_VERTEX_EOL);
            o->flags = s->flags;
            o->uv[0] = s->uv[0] + du; o->uv[1] = s->uv[1] + dv;
            *((uint32_t*) o->bgra) = *((const uint32_t*) s->bgra);
            TransformVertex(s->xyz[0], s->xyz[1], s->xyz[2], 1.0f, o->xyz, &o->w);
            behind += (o->xyz[2] < -o->w);
            ++k; ++s; --n;
        } while(n && !last && k < 48);

        if(!behind) {
            _glPerspectiveDivideVertex(strip, k);
            _glPushHeaderOrVertex(strip, k);
        } else if(behind < k) {
            for(uint32_t i = 0; i + 2 < k; ++i) {
                tri[0] = strip[i + (i & 1)];
                tri[1] = strip[i + 1 - (i & 1)];
                tri[2] = strip[i + 2];
                tri[0].flags = tri[1].flags = GPU_CMD_VERTEX;
                tri[2].flags = GPU_CMD_VERTEX_EOL;
                dc99_submit_core(tri, 3);
            }
        }
    }
}

static void dc99_replay(const Vertex* mark) {
    const DC99Record* rec = *((DC99Record* const*) &mark->xyz[0]);
    const Vertex* verts = (const Vertex*) rec->verts;
    UploadMatrix4x4(&rec->mat);
    for(uint32_t i = 0; i < rec->nruns; ++i) {
        const DC99Run* r = &rec->runs[i];
        if(r->clip) dc99_clip_run(verts + r->start, r->count, rec->du, rec->dv);
        else if(rec->du != 0.0f || rec->dv != 0.0f) dc99_send_uv(verts + r->start, r->count, sq_dest_addr, rec->du, rec->dv);
        else dc99_send(verts + r->start, r->count, sq_dest_addr);
    }
}

void SceneListSubmit(Vertex* vertices, int n) {
    if(n < 2) return;
    PVR_SET(SPAN_SORT_CFG, 0x0);

    //Set PVR DMA registers
    *PVR_LMMODE0 = 0;
    *PVR_LMMODE1 = 0;

    sq_dest_addr = (uintptr_t)SQ_MASK_DEST(PVR_TA_INPUT);
    dc99_submit_core(vertices, n);
    sq_wait();
}
"""),
])
t = open(gl + "/flush.c").read()
assert t.count("->size > 2)") == 3 and t.count("    _glApplyScissor(true);\n}") == 1
t = t.replace("->size > 2)", "->size > 1)")
t = t.replace("    _glApplyScissor(true);\n}", "    { extern void dc99GLFrameReset(void); dc99GLFrameReset(); }\n    _glApplyScissor(true);\n}")
open(gl + "/flush.c", "w").write(t)

# --- engine: remember the baked version alongside the vertex data
sub(root + "/simulant/vertex_data.h", [
    ("    bool clone_into(VertexData& other);\n\nprivate:\n",
     "    bool clone_into(VertexData& other);\n\n"
     "    mutable std::shared_ptr<void> dc99_baked;   /* DC99 fast path cache */\n"
     "    /* DC99: texture scroll per submesh (by first vertex), applied while drawing */\n"
     "    struct DC99Scroll { uint32_t first; float u, v; };\n"
     "    std::vector<DC99Scroll> dc99_scroll;\n\nprivate:\n"),
    ("#include <vector>\n", "#include <vector>\n#include <memory>\n"),
])

# --- engine: draw static meshes through the fast path
sub(vis_dir + "/gl1x_render_queue_visitor.cpp", [
    ('#include "../../application.h"\n', """#include "../../application.h"
#ifdef __DREAMCAST__
#include "../../meshes/submesh.h"
#include "../../time_keeper.h"
#include "dc99_bake.h"
#include "dc99_fast.h"

int dc99_no_fast = 0;                       /* 1 = draw everything the old way */
unsigned dc99_fast_tris = 0, dc99_slow_tris = 0, dc99_bake_ms = 0;

namespace {
struct DC99Entry {
    const void* key = nullptr;              /* the submesh's range list or index data */
    uint32_t elements = 0, first = 0, hash = 0, stable = 0, needed = 3;
    uint64_t updated = 0;
    bool keep_order = false, failed = false;
    std::unique_ptr<dc99::Baked> baked;
};
typedef std::vector<DC99Entry> DC99Cache;

/* cheap fingerprint of five of the submesh's vertices, in case they are edited
 * without telling anyone */
uint32_t dc99_hash(const smlt::VertexData* vd, const uint32_t* idx, uint32_t n) {
    const uint32_t st = vd->stride();
    uint32_t h = n;
    for(uint32_t i = 0; i < n; ++i) {
        const uint32_t* w = (const uint32_t*) (vd->data() + st * idx[i]);
        for(uint32_t k = 0; k < st / 4; ++k) h = (h ^ w[k]) * 16777619u;
    }
    return h;
}
}
#endif
"""),
    ("    renderer_->prepare_to_render(renderable);\n", """    renderer_->prepare_to_render(renderable);

#ifdef __DREAMCAST__
    if(dc99_try_fast(renderable, pass_, projection, modelview)) {
        return;
    }
#endif
"""),
    ("void GL1RenderQueueVisitor::do_visit(const Renderable* renderable, const MaterialPass* material_pass, batcher::Iteration iteration) {\n", """#ifdef __DREAMCAST__
static bool dc99_try_fast(const Renderable* r, const MaterialPass* pass, const Mat4& projection, const Mat4& modelview) {
    const VertexData* vd = r->vertex_data;
    if(::dc99_no_fast || !vd || !pass || r->arrangement != MESH_ARRANGEMENT_TRIANGLES) return false;

    const auto& spec = vd->vertex_specification();
    const bool white = !spec.has_diffuse();
    if(spec.position_attribute != VERTEX_ATTRIBUTE_3F || spec.texcoord0_attribute != VERTEX_ATTRIBUTE_2F ||
       (!white && spec.diffuse_attribute != VERTEX_ATTRIBUTE_4UB_BGRA)) return false;
    if(pass->is_lighting_enabled() || pass->shade_model() != SHADE_MODEL_SMOOTH) return false;
    if(projection.data()[11] == 0.0f) return false;     /* flat (UI) projection */

    uint32_t elements = r->index_element_count, first = 0;
    const void* key = r->index_data;
    if(!elements) {
        key = r->vertex_ranges;
        first = r->vertex_ranges[0].start;
        for(std::size_t i = 0; i < r->vertex_range_count; ++i) elements += r->vertex_ranges[i].count;
    }
    float du = 0.0f, dv = 0.0f;
    bool scrolls = false;
    for(const auto& sc : vd->dc99_scroll) {
        if(!r->index_element_count && sc.first == first) { du = sc.u; dv = sc.v; scrolls = true; break; }
    }
    if(elements < 30 && !scrolls) return false;

    /* Find (or start) this submesh's entry */
    if(!vd->dc99_baked) vd->dc99_baked = std::make_shared<DC99Cache>();
    DC99Cache& cache = *std::static_pointer_cast<DC99Cache>(vd->dc99_baked);
    const bool keep_order = pass->blend_func() == BLEND_ALPHA;
    DC99Entry* e = nullptr;
    for(auto& c : cache) {
        if(c.key == key && c.first == first && c.keep_order == keep_order) { e = &c; break; }
    }
    if(!e) {
        cache.emplace_back();
        e = &cache.back();
        e->key = key; e->first = first; e->keep_order = keep_order;
    }

    /* Only bake meshes that hold still */
    uint32_t sample[5], ns = 0;
    if(r->index_element_count) {
        sample[ns++] = 0; sample[ns++] = vd->count() / 2; sample[ns++] = vd->count() - 1;
    } else {
        const uint32_t n0 = r->vertex_ranges[0].count;
        for(uint32_t i = 0; i < 5; ++i) sample[ns++] = first + (n0 - 1) * i / 4;
    }
    const uint32_t hash = dc99_hash(vd, sample, ns);
    if(e->hash != hash || e->updated != vd->last_updated() || e->elements != elements) {
        if(e->baked) { e->baked.reset(); e->needed = 120; }
        e->hash = hash; e->updated = vd->last_updated(); e->elements = elements;
        e->stable = 0; e->failed = false;
        return false;
    }
    if(e->failed) return false;
    if(!e->baked) {
        if(++e->stable < e->needed) return false;
        const uint64_t t0 = TimeKeeper::now_in_us();
        std::vector<dc99::SrcVert> tv;
        tv.reserve(elements);
        const uint8_t* data = vd->data();
        const uint32_t st = vd->stride(), po = spec.position_offset(false), to = spec.texcoord0_offset(false),
            co = white ? 0 : spec.diffuse_offset(false);
        auto add = [&](uint32_t i) {
            dc99::SrcVert s;
            const uint8_t* q = data + i * st;
            memcpy(&s.x, q + po, 12); memcpy(&s.u, q + to, 8);
            if(white) s.argb = 0xffffffffu; else memcpy(&s.argb, q + co, 4);
            tv.push_back(s);
        };
        if(r->index_element_count) {
            uint32_t k = 0;
            for(uint32_t i : *r->index_data) { if(k++ == elements) break; add(i); }
        } else {
            for(std::size_t i = 0; i < r->vertex_range_count; ++i)
                for(uint32_t k = 0; k < r->vertex_ranges[i].count; ++k) add(r->vertex_ranges[i].start + k);
        }
        std::unique_ptr<dc99::Baked> b(new dc99::Baked());
        if(!dc99::bake(tv, keep_order, *b)) { e->failed = true; return false; }
        e->baked = std::move(b);
        ::dc99_bake_ms += (unsigned) ((TimeKeeper::now_in_us() - t0) / 1000);
    }

    /* Skip chunks outside the view; flag the ones that touch the near plane */
    float pl[6][4];
    {
        Mat4 mvp = projection * modelview;
        const float* m = mvp.data();
        for(int p = 0; p < 6; ++p) {
            const int row = p / 2; const float s = (p & 1) ? -1.0f : 1.0f;
            float a = m[3] + s * m[row], b = m[7] + s * m[4 + row], c = m[11] + s * m[8 + row], d = m[15] + s * m[12 + row];
            const float len = sqrtf(a * a + b * b + c * c);
            if(len > 0.0f) { const float i = 1.0f / len; a *= i; b *= i; c *= i; d *= i; }
            pl[p][0] = a; pl[p][1] = b; pl[p][2] = c; pl[p][3] = d;
        }
    }
    static std::vector<DC99Run> runs;
    runs.clear();
    uint32_t tris = 0;
    for(const auto& c : e->baked->chunks) {
        bool out = false;
        float near_d = 0.0f;
        for(int p = 0; p < 6; ++p) {
            const float d = pl[p][0] * c.x + pl[p][1] * c.y + pl[p][2] * c.z + pl[p][3];
            if(d < -c.r) { out = true; break; }
            if(p == 4) near_d = d;
        }
        if(out) continue;
        const uint32_t clip = near_d < c.r;
        tris += c.tris;
        if(!runs.empty() && runs.back().clip == clip && runs.back().start + runs.back().count == c.start) {
            runs.back().count += c.count;
        } else {
            runs.push_back(DC99Run{c.start, c.count, clip});
        }
    }
    if(!runs.empty() && !dc99GLDrawBaked(e->baked->verts, &runs[0], runs.size(), du, dv)) return false;
    ::dc99_fast_tris += tris;
    get_app()->stats->increment_polygons_rendered(r->arrangement, tris * 3);
    return true;
}
#endif

void GL1RenderQueueVisitor::do_visit(const Renderable* renderable, const MaterialPass* material_pass, batcher::Iteration iteration) {
"""),
])
