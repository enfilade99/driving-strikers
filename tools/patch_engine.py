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


# DC99: debug switch - skip drawing big meshes (the stadium) to measure the
# frame rate ceiling a faster stadium renderer could reach.
p = root + "/simulant/renderers/gl1x/gl1x_render_queue_visitor.cpp"
s = open(p).read()
a = """    // Don't bother doing *anything* if there is nothing to render
    if(!element_count && !vertex_range_count) {
        return;
    }
"""
assert a in s, "do_visit anchor missing"
s = s.replace(a, a + """
    {
        extern int dc99_hide_big_meshes;
        if(dc99_hide_big_meshes && renderable->vertex_data && renderable->vertex_data->count() > 1500) {
            return;
        }
    }
""", 1)
s = s.replace("namespace smlt {", "int dc99_hide_big_meshes = 0;\nnamespace smlt {", 1)
open(p, "w").write(s)
print("patched", p, "(hide big meshes switch)")
