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
