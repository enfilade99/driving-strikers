#!/usr/bin/env python3
"""DC99: use fonts drawn beforehand (tools/fonts/bake.cpp) when the disc has them. Drawing them from their
outlines took the Dreamcast about 1.5 s per font and size, before every match and after it."""
import sys
p = sys.argv[1] + "/simulant/loaders/ttf_loader.cpp"
s = open(p).read()
old = "        font->font_size_ = font_size;\n"
assert s.count(old) == 1, "ttf_loader.cpp has changed"
s = s.replace(old, old + """
        if(!blur) {
            auto stem = filename_.str();
            stem = stem.substr(stem.find_last_of('/') + 1);
            stem = stem.substr(0, stem.find_last_of('.'));
            const auto baked = "assets/dc99/fonts/" + stem + "-" + smlt::to_string(font_size) + ".dcf";
            std::shared_ptr<std::istream> in;
            if(get_app()->vfs->locate_file(baked, true, true)) in = get_app()->vfs->read_file(baked);
            char magic[4] = {0};
            if(in && in->read(magic, 4) && memcmp(magic, "DCF1", 4) == 0) {
                int16_t head[6];    /* size, ascent, descent, line gap, texture width, characters */
                in->read((char*) head, sizeof(head));
                font->ascent_ = head[1];
                font->descent_ = head[2];
                font->line_gap_ = head[3];
                const uint16_t width = head[4];

                struct Entry { uint16_t code, page; float v[9]; };
                std::vector<Entry> entries(head[5]);
                in->read((char*) entries.data(), entries.size() * sizeof(Entry));
                for(auto& e: entries) {
                    auto& c = font->char_data_[e.code];
                    c.page = 0;
                    c.xy0 = Vec2(e.v[0], e.v[1]);
                    c.xy1 = Vec2(e.v[2], e.v[3]);
                    c.st0 = Vec2(e.v[4], e.v[5]);
                    c.st1 = Vec2(e.v[6], e.v[7]);
                    c.xadvance = e.v[8];
                }

                font->pages_.push_back(FontPage());
                auto& page = font->pages_[0];
                page.width = page.height = width;
                auto texture = page.texture = font->asset_manager().new_texture(width, width, TEXTURE_FORMAT_RGBA8_PALETTED4);
                texture->set_mipmap_generation(MIPMAP_GENERATE_NONE);
                texture->set_texture_filter(TEXTURE_FILTER_BILINEAR);
                texture->set_free_data_mode(TEXTURE_FREE_DATA_AFTER_UPLOAD);
                texture->mutate_data([&](uint8_t* out, uint16_t, uint16_t, TextureFormat) {
                    in->read((char*) out, 16 * 4 + width * width / 2);
                });
                texture->flush();

                page.material = font->asset_manager().new_material_from_file(Material::BuiltIns::TEXTURE_ONLY);
                page.material->set_diffuse_map(texture);
                page.material->set_blend_func(BLEND_ALPHA);
                page.material->set_depth_test_enabled(false);
                page.material->set_cull_mode(CULL_MODE_NONE);
                return;
            }
            printf("DC99FONT not baked: %s %d\\n", stem.c_str(), int(font_size));
        }
""", 1)
s = "#include <cstdio>\n#include <cstring>\n#include \"../vfs.h\"\n" + s
open(p, "w").write(s)
print("patched", p)
