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


# ---- DC99: less bookkeeping per frame (Dec 23) ----
R = root + "/simulant/"

# Text and particles were sent one glDrawArrays call per letter / per particle.
# GLdc: optional "end a strip every N vertices" so many quads go in one call.
sub(gl + "/draw.c", [
    ("GL_FORCE_INLINE void genTriangleStrip(Vertex* output, GLuint count) {\n",
     "int dc99_strip_len = 0;   /* DC99: >0 = the vertices are many strips of this length */\n"
     "GL_FORCE_INLINE void genTriangleStrip(Vertex* output, GLuint count) {\n"
     "    if(dc99_strip_len > 0) {\n"
     "        for(GLuint i = dc99_strip_len - 1; i < count; i += dc99_strip_len) output[i].flags = GPU_CMD_VERTEX_EOL;\n"
     "        return;\n"
     "    }\n"),
])
sub(vis_dir + "/gl1x_render_queue_visitor.cpp", [
    ("        for(std::size_t i = 0; i < renderable->vertex_range_count; ++i, ++range) {\n",
     """        for(std::size_t i = 0; i < renderable->vertex_range_count; ++i, ++range) {
#ifdef __DREAMCAST__
            if(!::dc99_no_fast && renderable->arrangement == MESH_ARRANGEMENT_TRIANGLE_STRIP && range->count == 4) {
                /* DC99: join neighbouring quads into one call */
                const auto first = range->start;
                uint32_t count = 4;
                while(i + 1 < renderable->vertex_range_count && range[1].count == 4 && range[1].start == first + count) {
                    count += 4; ++i; ++range;
                }
                ::dc99_strip_len = 4;
                GLCheck(glDrawArrays, arrangement, first, count);
                ::dc99_strip_len = 0;
                total += count;
                continue;
            }
#endif
"""),
    ("int dc99_no_fast = 0;  ", 'extern "C" { extern int dc99_strip_len; }\nint dc99_no_fast = 0;  '),
])

# The render queue has 501 priority lists and nearly all are empty, but every
# view walked all of them three times (28 KB, more than the CPU's data cache).
sub(R + "renderers/batching/render_queue.h", [
    ("    void clean_empty_batches();\n",
     "    void clean_empty_batches();\n\n"
     "    uint32_t dc99_used_[(RENDER_PRIORITY_MAX - RENDER_PRIORITY_MIN + 31) / 32] = {0};   /* DC99: lists in use */\n"),
])
sub(R + "renderers/batching/render_queue.cpp", [
    ("        auto& priority_queue = priority_queues_[queue_number];\n",
     "        auto& priority_queue = priority_queues_[queue_number];\n"
     "        dc99_used_[queue_number >> 5] |= 1u << (queue_number & 31);\n"),
    ("    for(auto& queue: priority_queues_) {\n        queue.clear();\n    }\n",
     "    for(std::size_t w = 0; w < sizeof(dc99_used_) / sizeof(dc99_used_[0]); ++w) {\n"
     "        if(!dc99_used_[w]) continue;\n"
     "        for(int b = 0; b < 32; ++b) if(dc99_used_[w] & (1u << b)) priority_queues_[w * 32 + b].clear();\n"
     "        dc99_used_[w] = 0;\n"
     "    }\n"),
    ("    for(auto& queue: priority_queues_) {\n        IterationType",
     "    for(std::size_t qi = 0; qi < priority_queues_.size(); ++qi) {\n"
     "        if(!dc99_used_[qi >> 5]) { qi |= 31; continue; }\n"
     "        if(!(dc99_used_[qi >> 5] & (1u << (qi & 31)))) continue;\n"
     "        auto& queue = priority_queues_[qi];\n"
     "        IterationType"),
])

# A new list of lights was allocated for every object, every frame.
sub(R + "compositor.cpp", [
    ("""            auto renderable_lights =
                filter(lights, [&node](const LightPtr& light) -> bool {
""", """            static std::vector<Light*> renderable_lights;   /* DC99: reuse the memory */
            renderable_lights.clear();
            auto dc99_affects = [&node](const Light* light) -> bool {
"""),
    ("""                        light->absolute_position(), light->range() * 2);
                }
            });
""", """                        light->absolute_position(), light->range() * 2);
                }
            };
            for(auto light: lights) if(dc99_affects(light)) renderable_lights.push_back(light);
"""),
    ("            std::partial_sort(renderable_lights.begin(),",
     "            if(renderable_lights.size() > 1) std::partial_sort(renderable_lights.begin(),"),
])

# Materials: every change re-read ~25 properties and re-sent ~35 settings.
# Remember each material's settings and only send what is different.
sub(R + "assets/materials/core/material_property_overrider.h", [
    ("    template<typename T>\n    bool set_property_value(MaterialPropertyNameHash hsh, const char* name, const T& value) {\n",
     """    /* DC99: changes whenever a property is set or cleared */
    static uint32_t dc99_next_rev() { static uint32_t n = 0; return ++n; }
    uint32_t dc99_rev = dc99_next_rev();
    struct DC99Snap {
        uint32_t rev = 0, parent_rev = 0;
        const void* parent = nullptr;
        bool plain = false, lit = false, tex = false, depth_test = false, depth_write = false;
        uint8_t depth_func = 0, cull = 0, blend = 0, shade = 0;
    };
    mutable DC99Snap dc99_snap;
    bool dc99_snap_ok() const {
        return dc99_snap.rev == dc99_rev && dc99_snap.parent == parent_ &&
               (!parent_ || dc99_snap.parent_rev == parent_->dc99_rev);
    }
    void dc99_snap_mark() const {
        dc99_snap.rev = dc99_rev; dc99_snap.parent = parent_;
        dc99_snap.parent_rev = parent_ ? parent_->dc99_rev : 0;
    }

    template<typename T>
    bool set_property_value(MaterialPropertyNameHash hsh, const char* name, const T& value) {
        dc99_rev = dc99_next_rev();
"""),
])
sub(R + "assets/materials/core/material_property_overrider.cpp", [
    ("bool MaterialPropertyOverrider::clear_override(const unsigned hsh) {\n",
     "bool MaterialPropertyOverrider::clear_override(const unsigned hsh) {\n    dc99_rev = dc99_next_rev();\n"),
])
sub(vis_dir + "/gl1x_render_queue_visitor.h", [
    ("    const MaterialPass* pass_ = nullptr;\n",
     "    const MaterialPass* pass_ = nullptr;\n"
     "    MaterialPass::DC99Snap dc99_now_;      /* DC99: settings GL has at the moment */\n"
     "    bool dc99_now_valid_ = false;\n"
     "    bool dc99_change_pass(const MaterialPass* next);\n"),
])
sub(vis_dir + "/gl1x_render_queue_visitor.cpp", [
    ("    pass_ = next;\n",
     """    pass_ = next;
#ifdef __DREAMCAST__
    if(!::dc99_no_fast && dc99_change_pass(next)) return;
    dc99_now_valid_ = false;
#endif
"""),
    ("void GL1RenderQueueVisitor::change_material_pass(const MaterialPass* prev, const MaterialPass* next) {\n",
     """#ifdef __DREAMCAST__
bool GL1RenderQueueVisitor::dc99_change_pass(const MaterialPass* next) {
    if(!next->dc99_snap_ok()) {
        auto& s = next->dc99_snap;
        const auto textures = next->textures_enabled();
        s.lit = next->is_lighting_enabled();
        s.tex = textures & 1;
        s.depth_test = next->is_depth_test_enabled();
        s.depth_write = next->is_depth_write_enabled();
        s.depth_func = next->depth_func();
        s.cull = next->cull_mode();
        s.blend = next->blend_func();
        s.shade = next->shade_model();
        /* Lit or foggy materials take the full route */
        s.plain = !s.lit && next->fog_mode() == FOG_MODE_NONE;
        next->dc99_snap_mark();
    }
    const auto& s = next->dc99_snap;
    if(!s.plain) return false;
    auto& c = dc99_now_;
    const bool all = !dc99_now_valid_;

    if(all) {
        glDisable(GL_LIGHTING);
        glDisable(GL_FOG);
    }
    if(all || s.depth_test != c.depth_test) { if(s.depth_test) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST); }
    if(all || s.depth_write != c.depth_write) glDepthMask(s.depth_write ? GL_TRUE : GL_FALSE);
    if(all || s.depth_func != c.depth_func) {
        switch(s.depth_func) {
            case DEPTH_FUNC_NEVER: glDepthFunc(GL_NEVER); break;
            case DEPTH_FUNC_LEQUAL: glDepthFunc(GL_LEQUAL); break;
            case DEPTH_FUNC_ALWAYS: glDepthFunc(GL_ALWAYS); break;
            case DEPTH_FUNC_EQUAL: glDepthFunc(GL_EQUAL); break;
            case DEPTH_FUNC_GEQUAL: glDepthFunc(GL_GEQUAL); break;
            case DEPTH_FUNC_GREATER: glDepthFunc(GL_GREATER); break;
            case DEPTH_FUNC_LESS: glDepthFunc(GL_LESS); break;
        }
    }
    if(all || s.tex != c.tex) {
        if(s.tex) {
            glEnable(GL_TEXTURE_2D);
        } else {
            glBindTexture(GL_TEXTURE_2D, 0);
            glDisable(GL_TEXTURE_2D);
        }
    }
    if(s.tex) bind_texture(0, next->diffuse_map(), next->diffuse_map_matrix());
    if(all || s.cull != c.cull) {
        if(s.cull == CULL_MODE_NONE) {
            glDisable(GL_CULL_FACE);
        } else {
            glEnable(GL_CULL_FACE);
            glCullFace(s.cull == CULL_MODE_FRONT_FACE ? GL_FRONT : s.cull == CULL_MODE_BACK_FACE ? GL_BACK : GL_FRONT_AND_BACK);
        }
    }
    if(all || s.blend != c.blend) {
        if(s.blend == BLEND_NONE) glDisable(GL_BLEND); else glEnable(GL_BLEND);
        switch(s.blend) {
            case BLEND_ADD: glBlendFunc(GL_ONE, GL_ONE); break;
            case BLEND_ALPHA: glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); break;
            case BLEND_COLOUR: glBlendFunc(GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR); break;
            case BLEND_MODULATE: glBlendFunc(GL_DST_COLOR, GL_ZERO); break;
            case BLEND_ONE_ONE_MINUS_ALPHA: glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
            default: break;
        }
    }
    if(all || s.shade != c.shade) glShadeModel(s.shade == SHADE_MODEL_SMOOTH ? GL_SMOOTH : GL_FLAT);
    c = s;
    dc99_now_valid_ = true;
    return true;
}
#endif

void GL1RenderQueueVisitor::change_material_pass(const MaterialPass* prev, const MaterialPass* next) {
"""),
    ("void GL1RenderQueueVisitor::apply_lights(const LightPtr* lights, const uint8_t count) {\n",
     "void GL1RenderQueueVisitor::apply_lights(const LightPtr* lights, const uint8_t count) {\n"
     "#ifdef __DREAMCAST__\n"
     "    if(!::dc99_no_fast && dc99_now_valid_) return;   /* DC99: this material ignores lights */\n"
     "#endif\n"),
])

# Which stage made the slowest frame slow? Kept until the readout collects it.
sub(R + "application.cpp", [
    ("float dc99_ms[6] = {0, 0, 0, 0, 0, 0};",
     "float dc99_worst[7] = {0, 0, 0, 0, 0, 0, 0};   /* total, then the five stages, then physics steps */\n"
     "static int dc99_steps = 0;\n"
     "float dc99_ms[6] = {0, 0, 0, 0, 0, 0};"),
    ("    uint64_t dc99_t0 = dc99_now_us();\n", "    dc99_steps = 0;\n    uint64_t dc99_t0 = dc99_now_us();\n"),
    ("        stats_->increment_fixed_steps();\n", "        stats_->increment_fixed_steps();\n        ++dc99_steps;\n"),
    ("            const float k = 0.05f; /* smoothed, in ms */\n",
     "            if((dc99_t5 - dc99_t0) / 1000.0f > dc99_worst[0]) {\n"
     "                const uint64_t t[6] = {dc99_t0, dc99_t1, dc99_t2, dc99_t3, dc99_t4, dc99_t5};\n"
     "                dc99_worst[0] = (dc99_t5 - dc99_t0) / 1000.0f;\n"
     "                for(int i = 0; i < 5; ++i) dc99_worst[i + 1] = (t[i + 1] - t[i]) / 1000.0f;\n"
     "                dc99_worst[6] = dc99_steps;\n"
     "            }\n"
     "            const float k = 0.05f; /* smoothed, in ms */\n"),
])


# ---- DC99: audio library (ALdc) ----
al = root + "/deps/libAL/src"
# The mixer thread slept 10 ms per playing sound *while holding the lock* every
# other audio call needs, so starting a sound stalled the game several times over.
# It also locked and unlocked all 256 sound slots every pass, used or not.
sub(al + "/context.c", [
    ("""                    SCOPED_LOCK(&ctx->mutex);
                    Source* s = &ctx->sources[j];
                    if(!s->is_dead) {
                        _alUpdateSource(s);
                        ThreadPass();
                    }
""", """                    Source* s = &ctx->sources[j];
                    if(s->is_dead) continue;    /* DC99: checked again below, under the lock */
                    SCOPED_LOCK(&ctx->mutex);
                    if(!s->is_dead) {
                        _alUpdateSource(s);
                    }
"""),
])
# Short sounds were copied to the sound chip again on every play (a goal explosion
# is 122 KB over a slow bus). Keep them there and share between buffers.
sub(al + "/private.h", [
    ("typedef struct Buffer {\n", "typedef struct Buffer {\n    int dc99_shared;   /* DC99: 1 + index of the shared sound this buffer borrows, or 0 */\n"),
])
sub(al + "/buffer.c", [
    ("void _alInitBuffer(Buffer* buffer) {\n", """/* ---- DC99: shared sounds ---- */
#define DC99_SHARED 64
#define DC99_SHARED_MAX (1024 * 1024)
typedef struct { unsigned key, offset, bytes, used; int refs, data; } DC99Shared;
static DC99Shared dc99_shared[DC99_SHARED];
static unsigned dc99_shared_bytes = 0, dc99_shared_clock = 0;
static pthread_mutex_t dc99_shared_lock = PTHREAD_MUTEX_INITIALIZER;

/* Drop the unused sound that was played longest ago. Lock held. */
static int dc99_evict(void) {
    int best = -1;
    for(int i = 0; i < DC99_SHARED; ++i) {
        DC99Shared* e = &dc99_shared[i];
        if(e->data && !e->refs && (best < 0 || e->used < dc99_shared[best].used)) best = i;
    }
    if(best < 0) return 0;
    free_spu_ram(dc99_shared[best].data);
    dc99_shared_bytes -= dc99_shared[best].bytes;
    dc99_shared[best].data = 0;
    return 1;
}

static int dc99_alloc(int size) {
    int p = alloc_spu_ram(size);
    if(!p) {
        pthread_mutex_lock(&dc99_shared_lock);
        while(!p && dc99_evict()) p = alloc_spu_ram(size);
        pthread_mutex_unlock(&dc99_shared_lock);
    }
    return p;
}

static void dc99_release(Buffer* b) {
    if(!b->dc99_shared) return;
    pthread_mutex_lock(&dc99_shared_lock);
    dc99_shared[b->dc99_shared - 1].refs--;
    pthread_mutex_unlock(&dc99_shared_lock);
    b->dc99_shared = 0;
    b->data = 0; b->data_size = 0; b->alloc_size = 0;
}

static int dc99_find(unsigned key, unsigned offset) {
    for(int i = 0; i < DC99_SHARED; ++i)
        if(dc99_shared[i].data && dc99_shared[i].key == key && dc99_shared[i].offset == offset) return i;
    return -1;
}

/* Put a piece of a sound on the chip ahead of time. */
int dc99ALPreload(unsigned key, unsigned offset, const void* data, unsigned size) {
    unsigned bytes = (size + 3) & ~3u;
    int ok = 0, slot = -1;
    if(!_alContext()) return 0;
    pthread_mutex_lock(&dc99_shared_lock);
    if(dc99_find(key, offset) >= 0) { pthread_mutex_unlock(&dc99_shared_lock); return 1; }
    while(dc99_shared_bytes + bytes > DC99_SHARED_MAX && dc99_evict()) {}
    for(int i = 0; i < DC99_SHARED && slot < 0; ++i) if(!dc99_shared[i].data) slot = i;
    if(slot < 0 && dc99_evict())
        for(int i = 0; i < DC99_SHARED && slot < 0; ++i) if(!dc99_shared[i].data) slot = i;
    if(slot >= 0 && dc99_shared_bytes + bytes <= DC99_SHARED_MAX) {
        int p = alloc_spu_ram(bytes);
        while(!p && dc99_evict()) p = alloc_spu_ram(bytes);
        if(p) {
            copy_to_spu(p, (void*) data, size);
            DC99Shared e = {key, offset, bytes, ++dc99_shared_clock, 0, p};
            dc99_shared[slot] = e;
            dc99_shared_bytes += bytes;
            ok = 1;
        }
    }
    pthread_mutex_unlock(&dc99_shared_lock);
    return ok;
}

/* Point a buffer at a sound that is already on the chip. 0 = not there. */
int dc99ALShare(ALuint buffer, unsigned key, unsigned offset, int bits, unsigned size, unsigned freq) {
    Buffer* b = _alBuffer(buffer);
    if(!b) return 0;
    pthread_mutex_lock(&dc99_shared_lock);
    int i = dc99_find(key, offset);
    if(i >= 0) { dc99_shared[i].refs++; dc99_shared[i].used = ++dc99_shared_clock; }
    pthread_mutex_unlock(&dc99_shared_lock);
    if(i < 0) return 0;
    dc99_release(b);
    if(b->data) free_spu_ram(b->data);
    b->dc99_shared = i + 1;
    b->data = dc99_shared[i].data;
    b->data_size = size;
    b->alloc_size = dc99_shared[i].bytes;
    b->format = (bits == 16) ? AL_FORMAT_MONO16 : AL_FORMAT_MONO8;
    b->freq = freq;
    b->sample_count = (bits == 16) ? size / 2 : size;
    return 1;
}

void _alInitBuffer(Buffer* buffer) {
    buffer->dc99_shared = 0;
"""),
    ("        s->is_dead = true;\n", "        dc99_release(s);\n        s->is_dead = true;\n"),
    ("    /* If we have data, and the size is different than what we want\n",
     "    dc99_release(obj);   /* DC99 */\n\n    /* If we have data, and the size is different than what we want\n"),
    ("        obj->data = alloc_spu_ram(obj->alloc_size);\n", "        obj->data = dc99_alloc(obj->alloc_size);\n"),
])
sub(R + "loaders/wav_loader.cpp", [
    ("    std::weak_ptr<Sound> wptr = sound->shared_from_this();\n",
     """    std::weak_ptr<Sound> wptr = sound->shared_from_this();
    uint32_t dc99_key = 0;
#ifdef __DREAMCAST__
    /* DC99: short mono effects go to the sound chip once, now, not on every play */
    const bool dc99_16bit = sound->format() == AUDIO_DATA_FORMAT_MONO16;
    if((dc99_16bit || sound->format() == AUDIO_DATA_FORMAT_MONO8) && sound->stream_length() <= 200 * 1024) {
        static uint32_t counter = 0;
        dc99_key = ++counter;
        std::vector<uint8_t> piece;
        auto view = StreamView(sound->input_stream());
        for(uint32_t o = 0; o < sound->stream_length(); o += piece.size()) {
            piece.resize(std::min<std::size_t>(sound->buffer_size(), sound->stream_length() - o));
            view.seekg(o, std::ios_base::beg);
            view.read((char*) &piece[0], piece.size());
            if(!dc99ALPreload(dc99_key, o, &piece[0], piece.size())) break;
        }
    }
#endif
"""),
    ("    sound->set_playing_sound_init_function([wptr](PlayingSound& source) {\n",
     "    sound->set_playing_sound_init_function([wptr, dc99_key](PlayingSound& source) {\n"),
    ("        source.set_stream_func([state, stream](AudioBufferID id) -> int32_t {\n",
     "        source.set_stream_func([state, stream, dc99_key](AudioBufferID id) -> int32_t {\n"),
    ("                std::vector<uint8_t> buffer;\n                stream->seekg",
     """#ifdef __DREAMCAST__
                if(dc99_key && remaining_in_bytes) {
                    const uint32_t size = std::min(buffer_size, remaining_in_bytes);
                    if(dc99ALShare(id, dc99_key, state->offset, sound->format() == AUDIO_DATA_FORMAT_MONO16 ? 16 : 8,
                                   size, sound->sample_rate())) {
                        state->offset += size;
                        return size;
                    }
                }
#endif
                std::vector<uint8_t> buffer;
                stream->seekg"""),
])
t = open(R + "loaders/wav_loader.cpp").read()
i = t.index("namespace smlt")
t = t[:i] + """#ifdef __DREAMCAST__
extern "C" int dc99ALPreload(unsigned key, unsigned offset, const void* data, unsigned size);
extern "C" int dc99ALShare(unsigned buffer, unsigned key, unsigned offset, int bits, unsigned size, unsigned freq);
#endif

""" + t[i:]
open(R + "loaders/wav_loader.cpp", "w").write(t)
print("patched wav_loader.cpp")


# ---- DC99: housekeeping that ran every frame (Dec 23, from the cycle profile) ----
# Visited every material and texture (copying a shared_ptr each) to call empty functions.
sub(R + "asset_manager.cpp", [
    ("void AssetManager::update(float dt) {\n",
     "void AssetManager::update(float dt) {\n#ifdef __DREAMCAST__\n    (void) dt; return;   /* DC99: Material::update and Texture::update do nothing */\n#endif\n"),
])
# Looking for unused assets: 4 times a second is plenty. Scene changes still ask directly.
sub(R + "application.cpp", [
    ("        asset_manager_->run_garbage_collection();\n",
     "        static int dc99_gc = 0;\n        if(++dc99_gc >= 15) {\n            dc99_gc = 0;\n            asset_manager_->run_garbage_collection();\n        }\n"),
])
# Button states were looked up by name several times per input per frame.
sub(R + "input/input_manager.h", [
    ("    std::unordered_map<std::string, bool> axis_states_;\n",
     "    std::unordered_map<std::string, bool> axis_states_;\n"
     "    /* DC99: addresses inside the two maps above (these never move) */\n"
     "    std::vector<std::pair<bool*, bool*>> dc99_states_;\n"
     "    std::vector<std::pair<InputAxis*, bool*>> dc99_axes_;\n"),
])
sub(R + "input/input_manager.cpp", [
    ("    for(auto& it: axis_states_) {\n        prev_axis_states_[it.first] = it.second;\n        it.second = false;\n    }\n",
     """    /* DC99: look the names up only when the set of inputs changed */
    bool dc99_same = dc99_axes_.size() == axises_.size();
    if(dc99_same) {
        std::size_t n = 0;
        for(auto& axis: axises_) {
            if(dc99_axes_[n++].first != axis.second.get()) { dc99_same = false; break; }
        }
    }
    if(!dc99_same) {
        dc99_axes_.clear();
        dc99_states_.clear();
        for(auto& axis: axises_) dc99_axes_.push_back(std::make_pair(axis.second.get(), &axis_states_[axis.first]));
        for(auto& it: axis_states_) dc99_states_.push_back(std::make_pair(&it.second, &prev_axis_states_[it.first]));
    }
    for(auto& it: dc99_states_) {
        *it.second = *it.first;
        *it.first = false;
    }
    std::size_t dc99_n = 0;
"""),
    ("        const auto& name = axis.first;\n\n        bool new_state = false;\n", "        bool new_state = false;\n"),
    ("        axis_states_[name] = axis_states_[name] || new_state;\n",
     "        bool* dc99_state = dc99_axes_[dc99_n++].second;\n        *dc99_state = *dc99_state || new_state;\n"),
])
# The mixer thread looked at all 256 sound slots 200 times a second.
sub(al + "/source.c", [
    ("            sources[c++] = s[i].name = i + 1;\n",
     "            sources[c++] = s[i].name = i + 1;\n            if(i + 1 > dc99_src_top) dc99_src_top = i + 1;\n"),
    ('#include "private.h"\n', '#include "private.h"\n\nint dc99_src_top = 0;   /* DC99: highest source slot used so far */\n'),
])
sub(al + "/context.c", [
    ("                for(int j = 0; j < MAX_SOURCES_PER_CONTEXT; ++j) {\n",
     "                for(int j = 0; j < dc99_src_top; ++j) {\n"),
    ('#include "private.h"\n', '#include "private.h"\n\nextern int dc99_src_top;\n'),
])

# A picture that couldn't be loaded crashed the game the moment something tried to show it.
sub(root + "/simulant/nodes/ui/image.cpp", [
    ("    clear_layers();\n    set_background_image(texture);\n",
     "    if(!texture) return;   /* DC99 */\n    clear_layers();\n    set_background_image(texture);\n"),
])

# With a keyboard plugged in, letting go of a key typed the letter again: KOS reports "no key pressed" as key 0
# going down, and here 0 is also every key KOS has no code for (left ctrl = "press the highlighted letter", and the
# default jump and boost keys). Also stay inside the driver's table, which has 256 keys, not 512.
sub(root + "/simulant/platforms/dreamcast/kos_window.cpp", [
    ("for(uint32_t j = 0; j < MAX_KEYBOARD_CODES; ++j) {", "for(uint32_t j = 1; j < KBD_MAX_KEYS; ++j) {   /* DC99 */"),
    ("std::copy(key_state, key_state + MAX_KEYBOARD_CODES, previous_key_state_);",
     "std::copy(key_state, key_state + KBD_MAX_KEYS, previous_key_state_);"),
])
