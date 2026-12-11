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


# DC99: read retail-disc v0 .dcm models by converting them to v1 in memory
import os, shutil
here = os.path.dirname(os.path.abspath(__file__))
shutil.copy(os.path.join(here, "engine", "dcm_v0.h"), root + "/simulant/loaders/dcm_v0.h")
p = root + "/simulant/loaders/dcm_loader.cpp"
s = open(p).read()
s = s.replace('#include "dcm.h"', '#include "dcm.h"\n#include "dcm_v0.h"\n#include <sstream>\n#include <iterator>', 1)
old = "    if(fheader.version != DCM_CURRENT_VERSION) {"
assert old in s, "dcm version check not found"
new = """    if(fheader.version == 0) {
        /* DC99: old model format from the retail disc - convert to v1 */
        data_->clear();
        data_->seekg(0);
        std::string raw((std::istreambuf_iterator<char>(*data_)), std::istreambuf_iterator<char>());
        std::string conv = dc99::dcm_v0_to_v1(raw);
        if(!conv.empty()) {
            data_ = std::make_shared<std::istringstream>(conv);
            data_->read((char*) &fheader, sizeof(FileHeader));
        }
    }

""" + old
s = s.replace(old, new, 1)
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
