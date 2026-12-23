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
#include <chrono>
float dc99_ms[6] = {0, 0, 0, 0, 0, 0};   /* fixed, update, late+gc, draw, swap, steps */
static inline uint64_t dc99_now_us() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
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


# DC99: chunk culling for big static meshes (the stadiums).
# Each vertex range of a big triangle mesh is split into chunks of 96 vertices
# (32 triangles) with a bounding sphere, computed once. Every frame only the
# chunks inside the camera's view are sent to GLdc, merged into runs so the
# number of draw calls stays low. dc99_no_chunk_cull = 1 turns it off (third
# cheat entry) to compare on the same boot.
p = root + "/simulant/renderers/gl1x/gl1x_render_queue_visitor.cpp"
s = open(p).read()
s = s.replace('#include "gl1x_render_queue_visitor.h"', """#include "gl1x_render_queue_visitor.h"
#include <unordered_map>
#include <vector>
#include <cmath>""", 1)
helpers = """
int dc99_no_chunk_cull = 0;
namespace {
struct DC99ChunkKey {
    const void* vd; uint32_t start, count;
    bool operator==(const DC99ChunkKey& o) const { return vd == o.vd && start == o.start && count == o.count; }
};
struct DC99ChunkKeyHash {
    size_t operator()(const DC99ChunkKey& k) const { return (size_t) k.vd ^ (k.start * 2654435761u) ^ (k.count << 7); }
};
struct DC99Sphere { float x, y, z, r; };
static const uint32_t DC99_CHUNK = 96;
static std::unordered_map<DC99ChunkKey, std::vector<DC99Sphere>, DC99ChunkKeyHash> dc99_chunks;
}
"""
s = s.replace("namespace smlt {", helpers + "namespace smlt {", 1)
old = """        auto range = renderable->vertex_ranges;
        auto total = 0;
        for(std::size_t i = 0; i < renderable->vertex_range_count; ++i, ++range) {
            GLCheck(
                glDrawArrays,
                arrangement, range->start, range->count
            );

            total += range->count;
        }
"""
assert old in s, "range loop anchor missing"
new = """        auto range = renderable->vertex_ranges;
        auto total = 0;
        const VertexData* vd = renderable->vertex_data;
        const bool cull = !::dc99_no_chunk_cull && arrangement == GL_TRIANGLES && vd &&
            vd->count() > 1500 && vd->vertex_specification().position_attribute == VERTEX_ATTRIBUTE_3F;
        float planes[6][4];
        if(cull) {
            /* Frustum planes in model space from the model-view-projection matrix */
            Mat4 mvp = projection * modelview;
            const float* m = mvp.data();
            for(int p = 0; p < 6; ++p) {
                int row = p / 2; float sgn = (p & 1) ? -1.0f : 1.0f;
                float a = m[3] + sgn * m[row], b = m[7] + sgn * m[4 + row];
                float c = m[11] + sgn * m[8 + row], d = m[15] + sgn * m[12 + row];
                float len = sqrtf(a * a + b * b + c * c);
                if(len > 0.0f) { a /= len; b /= len; c /= len; d /= len; }
                planes[p][0] = a; planes[p][1] = b; planes[p][2] = c; planes[p][3] = d;
            }
        }
        for(std::size_t i = 0; i < renderable->vertex_range_count; ++i, ++range) {
            if(!cull || range->count <= DC99_CHUNK) {
                GLCheck(glDrawArrays, arrangement, range->start, range->count);
                total += range->count;
                continue;
            }
            DC99ChunkKey key{vd, (uint32_t) range->start, (uint32_t) range->count};
            auto it = dc99_chunks.find(key);
            if(it == dc99_chunks.end()) {
                std::vector<DC99Sphere> spheres;
                for(uint32_t c0 = 0; c0 < range->count; c0 += DC99_CHUNK) {
                    uint32_t n = std::min(DC99_CHUNK, (uint32_t) range->count - c0);
                    float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
                    for(uint32_t v = 0; v < n; ++v) {
                        const Vec3* pos = vd->position_at<Vec3>(range->start + c0 + v);
                        float q[3] = {pos->x, pos->y, pos->z};
                        for(int k = 0; k < 3; ++k) { mn[k] = std::min(mn[k], q[k]); mx[k] = std::max(mx[k], q[k]); }
                    }
                    DC99Sphere sp;
                    sp.x = 0.5f * (mn[0] + mx[0]); sp.y = 0.5f * (mn[1] + mx[1]); sp.z = 0.5f * (mn[2] + mx[2]);
                    float r2 = 0.0f;
                    for(uint32_t v = 0; v < n; ++v) {
                        const Vec3* pos = vd->position_at<Vec3>(range->start + c0 + v);
                        float dx = pos->x - sp.x, dy = pos->y - sp.y, dz = pos->z - sp.z;
                        r2 = std::max(r2, dx * dx + dy * dy + dz * dz);
                    }
                    sp.r = sqrtf(r2);
                    spheres.push_back(sp);
                }
                it = dc99_chunks.emplace(key, std::move(spheres)).first;
            }
            const auto& spheres = it->second;
            uint32_t run_start = 0, run_len = 0;
            for(uint32_t c = 0; c < spheres.size(); ++c) {
                const DC99Sphere& sp = spheres[c];
                bool visible = true;
                for(int p = 0; p < 6; ++p) {
                    if(planes[p][0] * sp.x + planes[p][1] * sp.y + planes[p][2] * sp.z + planes[p][3] < -sp.r) { visible = false; break; }
                }
                uint32_t c0 = c * DC99_CHUNK;
                uint32_t n = std::min(DC99_CHUNK, (uint32_t) range->count - c0);
                if(visible) {
                    if(!run_len) run_start = c0;
                    run_len += n;
                } else if(run_len) {
                    GLCheck(glDrawArrays, arrangement, range->start + run_start, run_len);
                    total += run_len; run_len = 0;
                }
            }
            if(run_len) {
                GLCheck(glDrawArrays, arrangement, range->start + run_start, run_len);
                total += run_len;
            }
        }
"""
s = s.replace(old, new, 1)
open(p, "w").write(s)
print("patched", p, "(chunk culling)")
