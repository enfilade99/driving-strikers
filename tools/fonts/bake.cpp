/* Draws a font once, here, instead of on the Dreamcast before every match (1.5 s per size there).
 * Same layout as Simulant's TTF loader: Latin-1, white with 16 levels of alpha, 4 bits per pixel.
 *
 * g++ -O2 -I SIMULANT/simulant/deps -o bake bake.cpp && ./bake Kanit-Bold.ttf 30 out.dcf */
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
#define STB_RECT_PACK_IMPLEMENTATION
#include "stb_rect_pack/stb_rect_pack.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype/stb_truetype.h"

int main(int argc, char** argv) {
    if(argc != 4) return 1;
    FILE* f = fopen(argv[1], "rb");
    if(!f) return 2;
    std::vector<unsigned char> ttf;
    for(int c; (c = fgetc(f)) != EOF;) ttf.push_back(c);
    fclose(f);

    const uint16_t size = atoi(argv[2]);
    stbtt_fontinfo info;
    stbtt_InitFont(&info, ttf.data(), stbtt_GetFontOffsetForIndex(ttf.data(), 0));
    const float scale = stbtt_ScaleForPixelHeight(&info, size);
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);

    const int first[2] = {0x20, 0xA0}, count[2] = {0x7F - 0x20, 0x100 - 0xA0};
    std::vector<stbtt_packedchar> chars(count[0] + count[1]);
    stbtt_pack_range ranges[2] = {};
    for(int i = 0; i < 2; ++i) {
        ranges[i].font_size = size;
        ranges[i].first_unicode_codepoint_in_range = first[i];
        ranges[i].num_chars = count[i];
        ranges[i].chardata_for_range = &chars[i ? count[0] : 0];
    }

    int width = 256;
    std::vector<unsigned char> px;
    for(;; width *= 2) {
        if(width > 1024) return 3;
        px.assign(width * width, 0);
        stbtt_pack_context ctx;
        stbtt_PackBegin(&ctx, px.data(), width, width, 0, 1, nullptr);
        const int ok = stbtt_PackFontRanges(&ctx, ttf.data(), 0, ranges, 2);
        stbtt_PackEnd(&ctx);
        if(ok) break;
    }

    FILE* o = fopen(argv[3], "wb");
    auto u16 = [&](int v) { fputc(v & 255, o); fputc((v >> 8) & 255, o); };
    auto f32 = [&](float v) { fwrite(&v, 4, 1, o); };
    fwrite("DCF1", 4, 1, o);
    const int ascent = int16_t(float(asc) * scale);
    u16(size); u16(ascent); u16(int16_t(float(desc) * scale)); u16(int16_t(float(gap) * scale));
    u16(width); u16(chars.size());
    for(int r = 0, n = 0; r < 2; ++r) for(int i = 0; i < count[r]; ++i, ++n) {
        stbtt_aligned_quad q;
        float x = 0, y = 0;
        stbtt_GetPackedQuad(&chars[r ? count[0] : 0], width, width, i, &x, &y, &q, 1);
        u16(first[r] + i); u16(0);
        /* upside down compared to stb, and measured from the ascent, as the loader does it */
        f32(q.x0); f32(-q.y1 - ascent); f32(q.x1); f32(-q.y0 - ascent);
        f32(q.s0); f32(q.t1); f32(q.s1); f32(q.t0);
        f32(chars[n].xadvance);
    }
    for(int i = 0; i < 16; ++i) { fputc(255, o); fputc(255, o); fputc(255, o); fputc(i * 17, o); }
    for(size_t i = 0; i < px.size(); i += 2) fputc((px[i] >> 4) << 4 | px[i + 1] >> 4, o);
    fclose(o);
    printf("%s %d: %dx%d\n", argv[1], size, width, width);
}
