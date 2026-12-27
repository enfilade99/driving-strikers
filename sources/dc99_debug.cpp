#include "dc99_debug.h"
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <algorithm>

float dc99_drive_time = -1.0f;
static bool DRIVING = false;

bool dc99_driving() {
#ifndef __DREAMCAST__
    static const bool env = getenv("DC99_DRIVE") != nullptr;
    return env;
#else
    return DRIVING;
#endif
}

void dc99_drive(float t, float& x, float& y, float& boost) {
    x = y = boost = 0.0f;
    if(t < 1.0f) return;
#ifndef __DREAMCAST__
    if(atoi(getenv("DC99_DRIVE")) == 2) {
        /* Like a person: the stick swings to a new direction every third of a second or so, boost button now and then */
        const int n = int(t / 0.37f);
        auto way = [](int n) { return float((uint32_t(n) * 2654435761u) >> 16) * (6.2831853f / 65536.0f); };
        const float in = std::min(1.0f, (t - n * 0.37f) / 0.06f);
        const float a = way(n - 1), b = way(n);
        x = std::cos(a) * (1.0f - in) + std::cos(b) * in;
        y = std::sin(a) * (1.0f - in) + std::sin(b) * in;
        static const bool ramp = getenv("DC99_RAMP") != nullptr;
        const float bt = std::fmod(t, 2.0f);
        boost = bt < 1.0f ? (ramp ? std::min(1.0f, bt * 3.0f) : 1.0f) : 0.0f;
        return;
    }
#endif
    static const struct { float until, x, y, boost; } PLAN[] = {
        {2.0f, 0.8f, 0.6f, 0.0f}, {3.0f, 0.8f, 0.6f, 1.0f},      /* straight, then boost */
        {4.5f, 0.0f, -1.0f, 0.0f}, {5.5f, -1.0f, 0.0f, 0.0f},    /* two sharp turns */
        {6.5f, -1.0f, 0.0f, 1.0f}, {8.0f, 0.0f, 1.0f, 0.0f},
        {10.0f, 0.0f, 0.0f, 0.0f},                               /* roll out */
    };
    t = std::fmod(t - 1.0f, 10.0f);
    for(auto& p: PLAN) {
        if(t < p.until) { x = p.x; y = p.y; boost = p.boost; return; }
    }
}

#ifndef __DREAMCAST__
void dc99_debug_start() {}
void dc99_run_tests() {}
void dc99_doing(const char*) {}
void dc99_expect_done_in(int) {}
#else

#include <cstdio>
#include <cstring>
#include <malloc.h>
#include <cstdarg>
#include <simulant/simulant.h>
#include "networking/dc99_online.h"
#include "scenes/base/netconnect.h"
#include <kos.h>
#include <dc/biosfont.h>
#include "version.h"

extern volatile unsigned long dc99_frame_counter;
extern "C" {
    /* tools/kos/06-stack-watch.patch: least free stack any finished thread had, and which one */
    extern volatile uint32_t dc99_stack_low;
    extern char dc99_stack_low_name[];
}

static char DOING[64] = "starting";
static volatile uint64_t DUE = 0;

void dc99_doing(const char* what) {
    const size_t n = strlen(what);
    snprintf(DOING, sizeof(DOING), "%s", n < sizeof(DOING) ? what : what + n - sizeof(DOING) + 1);
}

void dc99_expect_done_in(int seconds) {
    DUE = seconds ? timer_ms_gettime64() + seconds * 1000 : 0;
}

/* The console's own font, copied at the start: after a crash nothing can be asked for any more */
static uint8_t GLYPHS[95][36];

/* Draws straight into the picture the TV is showing right now, below the top edge */
static int LINE = 0;
static void line(const char* fmt, ...) {
    char text[64];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    text[50] = 0;
    printf("DC99DBG %s\n", text);

    if(LINE > 16) return;
    const uint32_t shown = *(volatile uint32_t*) 0xa05f8050 & 0x7fffff;
    uint16_t* at = (uint16_t*) (0xa5000000 + shown) + (24 + 26 * LINE++) * 640 + 20;
    for(int i = 0; i < 50; ++i, at += 12) {
        const bool more = i < (int) strlen(text);
        const uint8_t* g = GLYPHS[more && text[i] > 32 && text[i] < 127 ? text[i] - 32 : 0];
        for(int y = 0; y < 24; ++y) {
            /* two rows of 12 pixels in three bytes */
            const uint8_t* r = g + (y / 2) * 3;
            const int bits = (y & 1) ? ((r[1] & 15) << 8) | r[2] : (r[0] << 4) | (r[1] >> 4);
            for(int x = 0; x < 12; ++x) at[y * 640 + x] = (bits & (0x800 >> x)) ? 0xffff : 0x0010;
        }
    }
}

static void head(const char* why) {
    LINE = 0;
    struct mallinfo mi = {};
    if(!irq_inside_int()) mi = mallinfo();     /* it takes a lock */
    line("DC99: %s", why);
    line("build %s  frame %lu  %lus", DC99_BUILD, dc99_frame_counter, (unsigned long) (timer_ms_gettime64() / 1000));
    line("doing: %s", DOING);
    line("mem used %dk of %dk  stack low %lu %s", mi.uordblks / 1024, mi.arena / 1024,
         (unsigned long) dc99_stack_low, dc99_stack_low_name);
}

/* Return addresses still on a stack: roughly who called whom, newest first */
extern "C" char etext;
static void callers(uint32_t sp, int most) {
    char text[64] = "<";
    int n = 0;
    sp &= ~3u;
    if(sp < 0x8c010000 || sp > 0x8cfffff0) return;
    for(uint32_t p = sp; p < sp + 2400 && p < 0x8cfffffc && n < most; p += 4) {
        const uint32_t v = *(uint32_t*) p;
        if(v <= 0x8c010000 || v >= (uint32_t) &etext || (v & 1)) continue;
        /* the instruction two before a return address is a call: jsr @rn, bsr or bsrf */
        const uint16_t op = *(uint16_t*) (v - 4);
        if((op & 0xf0ff) != 0x400b && (op & 0xf000) != 0xb000 && (op & 0xf0ff) != 0x0003) continue;
        snprintf(text + strlen(text), sizeof(text) - strlen(text), " %lx", (unsigned long) v);
        if(++n % 5 == 0) {
            line("%s", text);
            strcpy(text, "<");
        }
    }
    if(n % 5) line("%s", text);
}

static int show_thread(kthread_t* t, void*) {
    if(strcmp(t->label, "[idle]") == 0 || strcmp(t->label, "[reaper]") == 0 || t == thd_current) return 0;
    line("%d %.10s %d %08lx %08lx %.14s", (int) t->tid, t->label, (int) t->state,
         (unsigned long) t->context.pc, (unsigned long) t->context.pr, t->wait_msg ? t->wait_msg : "");
    callers(t->context.r[15], 10);
    return 0;
}

static void on_crash(irq_t code, irq_context_t* c, void*) {
    static bool again = false;
    if(!again) {
        again = true;
        head("CRASH - please take a photo");
        line("code %x  in %s", (unsigned) code, thd_current ? thd_current->label : "?");
        line("pc %08lx  pr %08lx  sp %08lx", (unsigned long) c->pc, (unsigned long) c->pr, (unsigned long) c->r[15]);
        for(int i = 0; i < 12; i += 4) {
            line("r%-2d %08lx %08lx %08lx %08lx", i, (unsigned long) c->r[i], (unsigned long) c->r[i + 1],
                 (unsigned long) c->r[i + 2], (unsigned long) c->r[i + 3]);
        }
        callers(c->r[15], 16);
    }
    for(;;) {}   /* keep the picture */
}

static void* watch(void*) {
    unsigned long last = 0;
    int still = 0;
    for(;;) {
        thd_sleep(500);
        const unsigned long f = dc99_frame_counter;
        still = f == last ? still + 1 : 0;
        last = f;
        const bool late = DUE && timer_ms_gettime64() > DUE;
        /* 40 s without a picture (loading a stadium can take a while); again every 5 s */
        if((still >= 80 && still % 10 == 0) || (late && still < 80)) {
            head(late && still < 80 ? "STUCK LOADING - please take a photo" : "FROZEN - please take a photo");
            thd_each(show_thread, nullptr);
            if(late) DUE = timer_ms_gettime64() + 1000;
        }
    }
    return nullptr;
}

/* For our own testing: a file assets/dc99/test.txt on the disc holding one of these words */
void dc99_run_tests() {
    static bool ran = false;
    auto app = smlt::get_app();
    if(ran || !app->vfs->locate_file("assets/dc99/test.txt")) return;
    ran = true;
    std::string what;
    *app->vfs->read_file("assets/dc99/test.txt") >> what;
    printf("DC99TEST %s\n", what.c_str());

    if(what == "drive") {
        DRIVING = true;
    } else if(what == "crash") {
        thd_sleep(1000);
        asm volatile(".word 0xfffd");
    } else if(what == "freeze") {
        for(;;) thd_sleep(100);
    } else if(what == "net") {
        smlt::cr_async([]() {
            start_lan();
            int bad = 0;
            for(int i = 1; i <= 2000; ++i) {
                if(!find_server()) ++bad;
                if(i % 25 == 0) printf("DC99TEST %d asked, %d failed, stack low %lu %s\n", i, bad,
                                       (unsigned long) dc99_stack_low, dc99_stack_low_name);
            }
            printf("DC99TEST net done\n");
        });
    }
}

void dc99_debug_start() {
    for(int i = 1; i < 95; ++i) memcpy(GLYPHS[i], bfont_find_char(32 + i), 36);
    irq_set_handler(EXC_UNHANDLED_EXC, on_crash, nullptr);
    kthread_attr_t attr = {};
    attr.create_detached = true;
    attr.prio = 2;          /* above everything the game runs */
    attr.label = "dc99watch";
    thd_create_ex(&attr, watch, nullptr);
}
#endif
