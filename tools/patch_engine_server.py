#!/usr/bin/env python3
"""Patch Simulant (legacy) so the game runs with no screen, no sound and no graphics driver.

Used for the match server (Linux: x86-64 and Raspberry Pi aarch64). usage: patch_engine_server.py SIMULANT_DIR
"""
import sys, pathlib
root = pathlib.Path(sys.argv[1]) / "simulant"

def patch(name, pairs):
    p = root / name
    s = p.read_text()
    for old, new in pairs:
        if new in s:
            continue
        assert s.count(old) == 1, (name, s.count(old), old[:60])
        s = s.replace(old, new)
    p.write_text(s)
    print("patched", name)

# 1. Every OpenGL call becomes "do nothing"
patch("renderers/glad/glad.c", [("int gladLoadGLLoader(GLADloadproc load) {", """
/* DC99 server: no graphics driver at all */
static uintptr_t dc99_noop(void) { return 0; }
static const GLubyte* dc99_get_string(GLenum n) { return (const GLubyte*) (n == 0x1F02 ? "2.1 DC99 none" : "DC99"); }
static void dc99_gen(GLsizei n, GLuint* ids) { static GLuint next = 1; for(GLsizei i = 0; i < n; ++i) ids[i] = next++; }
static void dc99_get_int(GLenum n, GLint* v) { *v = (n == 0x0D33) ? 1024 : 8; }
static GLuint dc99_create(void) { static GLuint next = 1; return next++; }
static void* dc99_proc(const char* n) {
    if(!strcmp(n, "glGetString")) return (void*) dc99_get_string;
    if(!strncmp(n, "glGen", 5) && strncmp(n, "glGenerate", 10) && strcmp(n, "glGenLists")) return (void*) dc99_gen;
    if(!strcmp(n, "glGetIntegerv")) return (void*) dc99_get_int;
    if(!strncmp(n, "glCreate", 8)) return (void*) dc99_create;
    return (void*) dc99_noop;
}
int gladLoadGLLoader(GLADloadproc load) {
    load = dc99_proc;"""),
    ("    if(open_gl()) {\n        status = gladLoadGLLoader(&get_proc);\n        close_gl();\n    }",
     "    status = gladLoadGLLoader(dc99_proc_fwd);")])
p = root / "renderers/glad/glad.c"
s = p.read_text()
if "dc99_proc_fwd(const" not in s:
    s = s.replace("static void* get_proc(const char *namez);", "#include <stdint.h>\nstatic void* get_proc(const char *namez);\nstatic void* dc99_proc_fwd(const char* n) { (void) n; return 0; }", 1)
    p.write_text(s)

# 2. SDL opens a pretend window (SDL_VIDEODRIVER=dummy) without asking for OpenGL
patch("platforms/sdl/sdl2_window.cpp", [
    ("    auto default_flags = SDL_INIT_EVERYTHING & (~SDL_INIT_HAPTIC) & (~SDL_INIT_SENSOR);",
     "    setenv(\"SDL_VIDEODRIVER\", \"dummy\", 1); setenv(\"SDL_AUDIODRIVER\", \"dummy\", 1);\n"
     "    auto default_flags = SDL_INIT_VIDEO | SDL_INIT_EVENTS;"),
    ("    int32_t flags = SDL_WINDOW_OPENGL;", "    int32_t flags = 0;"),
    ("bool SDL2Window::_init_renderer(Renderer* renderer) {", "bool SDL2Window::_init_renderer(Renderer* renderer) {\n    set_has_context(true);\n    return true;\n"),
    ("    SDL_GL_SwapWindow(screen_);", "    /* DC99 server: nothing to show */"),
])
s = (root / "platforms/sdl/sdl2_window.cpp").read_text()
i = s.index("    std::string selected = (from_env)")
j = s.index("    } else {", i)
k = s.index("\n}\n", j)
s = s[:i] + "    (void) from_env; (void) from_config;\n    return std::make_shared<NullSoundDriver>(this);" + s[k:] if "(void) from_env" not in s else s
(root / "platforms/sdl/sdl2_window.cpp").write_text(s)

# 3. Skip drawing; sleep properly between frames instead of spinning the CPU
patch("application.cpp", [
    ("            window_->compositor->run();", "            /* DC99 server: no drawing */"),
    ("void Application::await_frame_time() {", """extern "C" { float dc99_server_fps = 60.0f; }
void Application::await_frame_time() {
    {   /* DC99 server: steady ticks, real sleep */
        static uint64_t due = 0;
        const uint64_t step = uint64_t(1000000.0f / dc99_server_fps);
        uint64_t now = time_keeper_->now_in_us();
        if(!due || now > due + 250000) due = now;
        if(now < due) { usleep(due - now); }
        due += step;
        return;
    }"""),
    ("#include \"application.h\"", "#include <unistd.h>\n#include \"application.h\""),
])

# 4. The sound thread wakes 20 times a second but spins in between: sleep instead
patch("sound.cpp", [("            thread::yield();\n            continue;", "            usleep(10000);   /* DC99 server */\n            continue;")])
p = root / "sound.cpp"
s = p.read_text()
if "<unistd.h>" not in s:
    p.write_text("#include <unistd.h>\n" + s)
