/* DC99: the SH4 has no atomic instructions, so libstdc++ guards every shared_ptr
 * copy and release with a mutex (behind another guard check). That happened about
 * 1,300 times a frame and cost close to 3 ms. The Dreamcast has one core, so
 * holding interrupts off for a few instructions does the same job.
 * These replace the two functions in libstdc++. */
#ifdef __DREAMCAST__
#include <ext/atomicity.h>

namespace __gnu_cxx {

__attribute__((used)) _Atomic_word
__exchange_and_add(volatile _Atomic_word* mem, int val) throw() {
    int old, sr;
    __asm__ volatile(
        "stc sr,%1\n\t"
        "mov %1,r0\n\t"
        "or #0xf0,r0\n\t"
        "ldc r0,sr\n\t"
        "mov.l @%2,%0\n\t"
        "mov %0,r0\n\t"
        "add %3,r0\n\t"
        "mov.l r0,@%2\n\t"
        "ldc %1,sr\n\t"
        : "=&r"(old), "=&r"(sr)
        : "r"(mem), "r"(val)
        : "r0", "memory");
    return old;
}

__attribute__((used)) void
__atomic_add(volatile _Atomic_word* mem, int val) throw() {
    __exchange_and_add(mem, val);
}

}
#endif
