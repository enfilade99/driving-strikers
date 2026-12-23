/* DC99 fast path, inner loop: read a baked vertex, transform by XMTRX, divide by
 * W, write it to a store queue and fire it at the graphics chip. */
static inline void dc99_send(const void* src, uint32_t n, uintptr_t dst) {
    const uint32_t* s = (const uint32_t*) src;
    uint32_t flags, col, ahead = (uint32_t) src + 64;
    const uint32_t flip = 32, w24 = 24;
    if(!n) return;
    __asm__ __volatile__(
        ".align 5\n"
        "1:\n\t"
        "mov.l   @%[s]+, %[fl]\n\t"
        "fmov.s  @%[s]+, fr4\n\t"
        "fmov.s  @%[s]+, fr5\n\t"
        "fmov.s  @%[s]+, fr6\n\t"
        "fldi1   fr7\n\t"
        "fmov.s  @%[s]+, fr8\n\t"
        "ftrv    xmtrx, fv4\n\t"
        "fmov.s  @%[s]+, fr9\n\t"
        "mov.l   @%[s]+, %[col]\n\t"
        "mov.l   %[fl], @%[d]\n\t"
        "pref    @%[ah]\n\t"
        "add     #4, %[s]\n\t"
        "mov.l   %[col], @(24,%[d])\n\t"
        "add     %[w], %[d]\n\t"
        "fmul    fr7, fr7\n\t"
        "add     #32, %[ah]\n\t"
        "fmov.s  fr9, @-%[d]\n\t"      /* v */
        "fmov.s  fr8, @-%[d]\n\t"      /* u */
        "fsrra   fr7\n\t"              /* 1/w */
        "fmul    fr7, fr4\n\t"
        "fmul    fr7, fr5\n\t"
        "fmov.s  fr7, @-%[d]\n\t"      /* z = 1/w */
        "dt      %[n]\n\t"
        "fmov.s  fr5, @-%[d]\n\t"      /* y */
        "fmov.s  fr4, @-%[d]\n\t"      /* x */
        "add     #-4, %[d]\n\t"
        "pref    @%[d]\n\t"
        "bf.s    1b\n\t"
        " xor    %[f], %[d]\n\t"
        : [s] "+r" (s), [d] "+r" (dst), [n] "+r" (n), [ah] "+r" (ahead), [fl] "=&r" (flags), [col] "=&r" (col)
        : [f] "r" (flip), [w] "r" (w24)
        : "fr4", "fr5", "fr6", "fr7", "fr8", "fr9", "t", "memory");
}

/* same, moving the texture by du,dv (lava, water, clouds) */
static inline void dc99_send_uv(const void* src, uint32_t n, uintptr_t dst, float du, float dv) {
    const uint32_t* s = (const uint32_t*) src;
    uint32_t flags, col, ahead = (uint32_t) src + 64;
    const uint32_t flip = 32, w24 = 24;
    if(!n) return;
    __asm__ __volatile__(
        ".align 5\n"
        "1:\n\t"
        "mov.l   @%[s]+, %[fl]\n\t"
        "fmov.s  @%[s]+, fr4\n\t"
        "fmov.s  @%[s]+, fr5\n\t"
        "fmov.s  @%[s]+, fr6\n\t"
        "fldi1   fr7\n\t"
        "fmov.s  @%[s]+, fr8\n\t"
        "ftrv    xmtrx, fv4\n\t"
        "fmov.s  @%[s]+, fr9\n\t"
        "mov.l   @%[s]+, %[col]\n\t"
        "mov.l   %[fl], @%[d]\n\t"
        "pref    @%[ah]\n\t"
        "add     #4, %[s]\n\t"
        "mov.l   %[col], @(24,%[d])\n\t"
        "add     %[w], %[d]\n\t"
        "fmul    fr7, fr7\n\t"
        "fadd    %[du], fr8\n\t"
        "fadd    %[dv], fr9\n\t"
        "add     #32, %[ah]\n\t"
        "fmov.s  fr9, @-%[d]\n\t"      /* v */
        "fmov.s  fr8, @-%[d]\n\t"      /* u */
        "fsrra   fr7\n\t"              /* 1/w */
        "fmul    fr7, fr4\n\t"
        "fmul    fr7, fr5\n\t"
        "fmov.s  fr7, @-%[d]\n\t"      /* z = 1/w */
        "dt      %[n]\n\t"
        "fmov.s  fr5, @-%[d]\n\t"      /* y */
        "fmov.s  fr4, @-%[d]\n\t"      /* x */
        "add     #-4, %[d]\n\t"
        "pref    @%[d]\n\t"
        "bf.s    1b\n\t"
        " xor    %[f], %[d]\n\t"
        : [s] "+r" (s), [d] "+r" (dst), [n] "+r" (n), [ah] "+r" (ahead), [fl] "=&r" (flags), [col] "=&r" (col)
        : [f] "r" (flip), [w] "r" (w24), [du] "f" (du), [dv] "f" (dv)
        : "fr4", "fr5", "fr6", "fr7", "fr8", "fr9", "t", "memory");
}
