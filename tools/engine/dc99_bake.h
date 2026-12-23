/* DC99 fast path, part 1: bake a static triangle mesh into the Dreamcast
 * graphics chip's own 32-byte vertex format, joined into triangle strips and
 * grouped into chunks with bounding spheres. Done once per mesh. */
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include <algorithm>
#ifdef __DREAMCAST__
#include <malloc.h>
#endif

namespace dc99 {

static const uint32_t CMD_VERTEX = 0xe0000000u, CMD_VERTEX_EOL = 0xf0000000u;

struct BVert { uint32_t flags; float x, y, z, u, v; uint32_t argb; uint32_t pad; };  /* 32 bytes */
struct Chunk { uint32_t start, count, tris; float x, y, z, r; };

struct Baked {
    BVert* verts = nullptr;
    uint32_t count = 0, tris = 0;
    std::vector<Chunk> chunks;
    Baked() = default;
    Baked(const Baked&) = delete;
    Baked& operator=(const Baked&) = delete;
    ~Baked() { free(verts); }
};

struct SrcVert { float x, y, z, u, v; uint32_t argb; };

/* tri_verts: 3 per triangle. keep_order: don't join or reorder (alpha blended meshes). */
inline bool bake(const std::vector<SrcVert>& tri_verts, bool keep_order, Baked& out,
                 uint32_t max_strip = 42, uint32_t chunk_target = 72) {
    const uint32_t ntri = tri_verts.size() / 3;
    if(!ntri) return false;

    /* 1. give identical vertices the same number */
    std::vector<uint32_t> order(ntri * 3), id(ntri * 3);
    for(uint32_t i = 0; i < order.size(); ++i) order[i] = i;
    auto cmp = [&](uint32_t a, uint32_t b) { return memcmp(&tri_verts[a], &tri_verts[b], sizeof(SrcVert)); };
    std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { int c = cmp(a, b); return c ? c < 0 : a < b; });
    uint32_t rep = order[0];
    for(uint32_t i = 0; i < order.size(); ++i) {
        if(cmp(order[i], rep) != 0) rep = order[i];
        id[order[i]] = rep;
    }
    std::vector<uint32_t>().swap(order);

    /* 2. directed edge -> triangle lookup */
    struct Edge { uint32_t a, b, tri; };
    std::vector<Edge> edges;
    std::vector<uint8_t> used(ntri, 0);
    auto eless = [](const Edge& p, const Edge& q) { return p.a != q.a ? p.a < q.a : p.b != q.b ? p.b < q.b : p.tri < q.tri; };
    if(!keep_order) {
        edges.reserve(ntri * 3);
        for(uint32_t t = 0; t < ntri; ++t)
            for(int k = 0; k < 3; ++k) edges.push_back({id[t * 3 + k], id[t * 3 + (k + 1) % 3], t});
        std::sort(edges.begin(), edges.end(), eless);
    }
    std::vector<uint32_t> mark(ntri, 0);
    uint32_t stamp = 0;
    /* unused triangle containing the directed edge a->b; returns its third vertex */
    auto find = [&](uint32_t a, uint32_t b, uint32_t& tri, uint32_t& third) {
        Edge key{a, b, 0};
        for(auto it = std::lower_bound(edges.begin(), edges.end(), key, eless); it != edges.end() && it->a == a && it->b == b; ++it) {
            if(used[it->tri] || mark[it->tri] == stamp) continue;
            tri = it->tri;
            for(int k = 0; k < 3; ++k)
                if(id[tri * 3 + k] == a && id[tri * 3 + (k + 1) % 3] == b) { third = id[tri * 3 + (k + 2) % 3]; return true; }
        }
        return false;
    };

    std::vector<uint32_t> seq;          /* vertex numbers, strips back to back */
    std::vector<uint32_t> lens;         /* length of each strip */
    std::vector<uint32_t> strip, tris, best, best_tris;
    seq.reserve(ntri * 2);
    for(uint32_t t = 0; t < ntri; ++t) {
        if(used[t]) continue;
        best.clear();
        for(int rot = 0; rot < (keep_order ? 1 : 3); ++rot) {
            ++stamp;
            strip.clear(); tris.clear();
            for(int k = 0; k < 3; ++k) strip.push_back(id[t * 3 + (rot + k) % 3]);
            tris.push_back(t); mark[t] = stamp;
            while(!keep_order && strip.size() < max_strip) {
                uint32_t p = strip[strip.size() - 2], q = strip.back(), nt, third;
                bool odd = (strip.size() - 2) & 1;        /* number of the triangle being added */
                if(!(odd ? find(q, p, nt, third) : find(p, q, nt, third))) break;
                mark[nt] = stamp; tris.push_back(nt); strip.push_back(third);
            }
            if(strip.size() > best.size()) { best = strip; best_tris = tris; }
        }
        for(uint32_t x : best_tris) used[x] = 1;
        seq.insert(seq.end(), best.begin(), best.end());
        lens.push_back(best.size());
    }

    /* 3. write the chip-format vertices */
#ifdef __DREAMCAST__
    out.verts = (BVert*) memalign(32, seq.size() * sizeof(BVert));
#else
    out.verts = (BVert*) aligned_alloc(32, seq.size() * sizeof(BVert));
#endif
    if(!out.verts) return false;
    out.count = seq.size(); out.tris = ntri;
    uint32_t w = 0;
    for(uint32_t len : lens) {
        for(uint32_t k = 0; k < len; ++k, ++w) {
            const SrcVert& s = tri_verts[seq[w]];
            out.verts[w] = {k + 1 == len ? CMD_VERTEX_EOL : CMD_VERTEX, s.x, s.y, s.z, s.u, s.v, s.argb, 0};
        }
    }

    /* 4. chunks of whole strips, each with a bounding sphere */
    uint32_t start = 0, n = 0, ct = 0;
    for(uint32_t i = 0; i < lens.size(); ++i) {
        n += lens[i]; ct += lens[i] - 2;
        if(n < chunk_target && i + 1 < lens.size()) continue;
        float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
        for(uint32_t k = start; k < start + n; ++k) {
            const float* q = &out.verts[k].x;
            for(int a = 0; a < 3; ++a) { mn[a] = std::min(mn[a], q[a]); mx[a] = std::max(mx[a], q[a]); }
        }
        Chunk c{start, n, ct, (mn[0] + mx[0]) * 0.5f, (mn[1] + mx[1]) * 0.5f, (mn[2] + mx[2]) * 0.5f, 0.0f};
        float r2 = 0.0f;
        for(uint32_t k = start; k < start + n; ++k) {
            float dx = out.verts[k].x - c.x, dy = out.verts[k].y - c.y, dz = out.verts[k].z - c.z;
            r2 = std::max(r2, dx * dx + dy * dy + dz * dz);
        }
        c.r = sqrtf(r2) * 1.001f + 0.001f;
        out.chunks.push_back(c);
        start += n; n = 0; ct = 0;
    }
    return true;
}

}
