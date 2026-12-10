#pragma once
/* DC99: convert old (version 0) .dcm models to version 1 in memory.
 *
 * Driving Strikers' retail disc ships v0 models; the Simulant engine changed
 * the format in Jan 2024 (commit 2fb99622) and only reads v1. The two loaders
 * read the same data, only the headers/layout differ, so we rewrite the
 * bytes and let the normal v1 loader parse the result.
 *
 * Returns an empty string if the input isn't a valid v0 file.
 */
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace dc99 {

static inline size_t slen(const char* s, size_t max) {
    size_t n = 0; while(n < max && s[n]) ++n; return n;
}
static inline uint32_t rd32(const std::string& s, size_t o) {
    uint32_t v; std::memcpy(&v, s.data() + o, 4); return v;
}
static inline uint16_t rd16(const std::string& s, size_t o) {
    uint16_t v; std::memcpy(&v, s.data() + o, 2); return v;
}
static inline void put32(std::string& o, uint32_t v) { o.append((const char*) &v, 4); }
static inline void put16(std::string& o, uint16_t v) { o.append((const char*) &v, 2); }
static inline void put_data_header(std::string& o, uint8_t local_id, const char* name, size_t name_len) {
    o.push_back(0);                 /* flags */
    o.push_back((char) local_id);   /* local id */
    char path[128] = {0};
    std::memcpy(path, name, name_len < 127 ? name_len : 127);
    o.append(path, 128);
}

inline std::string dcm_v0_to_v1(const std::string& in) {
    const size_t HDR = 26, MAT = 228, MESH = 48, SUB = 9;
    if(in.size() < HDR || in.compare(0, 3, "DCM") != 0 || (uint8_t) in[3] != 0) return {};

    uint8_t mat_count = in[4], mesh_count = in[5];
    uint8_t pos = in[6], tex0 = in[7], color = in[8], ocolor = in[9], tex1 = in[10], normal = in[11];
    uint8_t index_size = in[13];
    uint32_t mesh_offset = rd32(in, 14);
    if(mesh_count < 1) return {};

    std::string out;
    out.reserve(in.size() + 1024);
    /* v1 FileHeader (16 bytes) */
    out.append("DCM", 3);
    out.push_back(1);                        /* version */
    out.push_back((char) mat_count);
    out.push_back(1);                        /* mesh_count: loader reads one mesh */
    out.push_back(0); out.push_back(0);      /* armature/animation count */
    out.push_back((char) (pos + 1));         /* POSITION_FORMAT gained NONE=0 */
    out.push_back((char) tex0);
    out.push_back((char) tex1);
    out.push_back((char) color);
    out.push_back((char) ocolor);
    out.push_back((char) normal);
    out.push_back((char) index_size);
    out.push_back(0);                        /* bone weights */

    /* Materials: name[32] -> DataHeader, rest identical (196 bytes) */
    size_t p = HDR;
    for(int i = 0; i < mat_count; ++i) {
        if(p + MAT > in.size()) return {};
        const char* name = in.data() + p;
        put_data_header(out, (uint8_t) i, name, slen(name, 32));
        out.append(in, p + 32, MAT - 32);
        p += MAT;
    }

    /* Mesh header */
    p = mesh_offset;
    if(p + MESH > in.size()) return {};
    const char* mname = in.data() + p;
    uint8_t sub_count = in[p + 32];
    uint32_t vcount = rd32(in, p + 36);
    uint32_t first_sub = rd32(in, p + 40);

    size_t pos_sz = (pos == 0) ? 8 : (pos == 1) ? 12 : 16;
    size_t tex_sz = (tex0 == 1) ? 8 : 0;
    size_t col_sz = (color == 1) ? 4 : (color == 2) ? 12 : (color == 3) ? 16 : 0;
    size_t nrm_sz = (normal == 1) ? 12 : 0;
    size_t vsz = pos_sz + tex_sz + col_sz + nrm_sz;

    size_t sub_count_at = out.size() + 130;  /* patched after we know the real count */
    put_data_header(out, 0, mname, slen(mname, 32));
    out.push_back((char) sub_count);
    put32(out, vcount);

    /* Vertices (v0 4UB colours are stored B,G,R,A; v1 reads R,G,B,A) */
    size_t vstart = p + MESH;
    if(vstart + (size_t) vcount * vsz > in.size()) return {};
    for(uint32_t v = 0; v < vcount; ++v) {
        size_t vo = out.size();
        out.append(in, vstart + (size_t) v * vsz, vsz);
        if(color == 1) std::swap(out[vo + pos_sz + tex_sz], out[vo + pos_sz + tex_sz + 2]);
    }

    /* Submeshes */
    p = first_sub;
    uint8_t written = 0;
    for(int i = 0; i < sub_count; ++i) {
        if(p + SUB > in.size()) return {};
        uint8_t mat = in[p], arr = in[p + 1], type = in[p + 2];
        uint16_t n = rd16(in, p + 3);
        uint32_t next = rd32(in, p + 5);
        put_data_header(out, (uint8_t) i, "", 0);
        out.push_back((char) mat);
        out.push_back((char) (arr + 1));      /* SUB_MESH_ARRANGEMENT gained NONE=0 */
        out.push_back((char) (type + 1));     /* SUB_MESH_TYPE gained NONE=0 */
        put16(out, n);
        size_t body = (type == 0) ? (size_t) n * 8 : (size_t) n * index_size;
        if(p + SUB + body > in.size()) return {};
        out.append(in, p + SUB, body);
        ++written;
        if(type == 0) {                       /* ranged: old loader followed next offset */
            if(!next) break;
            p = next;
        } else {
            p = p + SUB + body;               /* indexed: old loader read sequentially */
        }
    }
    out[sub_count_at] = (char) written;
    return out;
}

}  // namespace dc99
