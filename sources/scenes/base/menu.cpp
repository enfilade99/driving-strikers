#include <cstring>
#include <algorithm>
#include "../../dc99_debug.h"
#include "../../constants.h"
#include "menu.h"

smlt::PlayingSoundPtr MENU_MUSIC;
std::string ACTIVE_TRACK;

struct {
    std::string family;
    uint16_t size;
    smlt::FontWeight weight;
    smlt::FontStyle style;
} MENU_FONTS [] = {
    {"Kanit", 20, smlt::FONT_WEIGHT_NORMAL, smlt::FONT_STYLE_NORMAL},
    {"Kanit", 20, smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC},
    {"Kanit", 30, smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC},
    {"Kanit", 30, smlt::FONT_WEIGHT_BOLD, smlt::FONT_STYLE_NORMAL},
    {"Kanit", 50, smlt::FONT_WEIGHT_BLACK, smlt::FONT_STYLE_ITALIC},
};

struct {
    std::string name;
    smlt::Path path;
} MENU_BINARIES [] = {
    {"en-us-arb", "assets/locales/en-us.arb"},
    {"es-arb", "assets/locales/es.arb"},
    {"fr-arb", "assets/locales/fr.arb"},
    {"it-arb", "assets/locales/it.arb"},
    {"de-arb", "assets/locales/de.arb"},
    {"pt-arb", "assets/locales/pt.arb"},
    {"pt-br-arb", "assets/locales/pt-br.arb"},
    {"vmu-vicon", "assets/ui/vmu-savefile.vicon"},
    {"vmu-vpal", "assets/ui/vmu-savefile.vpal"},
};

struct {
    std::string name;
    smlt::Path path;
} MENU_IMAGES[] = {
    // General
    {"selector",          "assets/ui/selector.dtex"                           },
    {"realityjump",       "assets/logos/realityjump.dtex"                     },
    {"buttonA",           "assets/ui/button_A_32.dtex"                        },
    {"buttonB",           "assets/ui/button_B_32.dtex"                        },
    {"chevron_right",     "assets/dc99/chevron_right.png"                       },
    {"chevron_left",      "assets/dc99/chevron_left.png"                        },
    {"cpu",               "assets/dc99/cpu.png"                                 },
#if defined(__DREAMCAST__) || defined(__PSP__) || defined(DC99_SERVER)
#ifdef TEST_BUILD
    {"Background[Title]", "assets/${RENDERER}/ui/cover_test.dtex"             },
#else
    {"Background[Title]", "assets/${RENDERER}/ui/cover.dtex"},
#endif
    {"Background[Menu]",  "assets/${RENDERER}ui/menu_512.dtex"                },
#else
    {"Background[Title]", "assets/ui/cover_2048.png"},
    {"Background[Menu]", "assets/ui/menu_1024.png"},
#endif
    // VMU
    {"vmu",               "assets/ui/vmu.dtex"                                },
    {"vmu-shadow",        "assets/ui/vmu-shadow.dtex"                         },
    {"vmu-icon",          "assets/ui/vmu-icon2.dtex"                          },
    {"vmu-lcd",           "assets/ui/vmu-icon2.png"                           }, // FIXME: Don't upload!
    {"vmu-no-space",      "assets/ui/vmu-no-space.dtex"                       },

    // Language select
    {"en-us",             "assets/ui/flags/uk.dtex"                           },
    {"es",                "assets/ui/flags/spain.dtex"                        },
    {"fr",                "assets/ui/flags/france.dtex"                       },
    {"it",                "assets/ui/flags/italy.dtex"                        },
    {"de",                "assets/ui/flags/germany.dtex"                      },
    {"pt",                "assets/ui/flags/portugal.dtex"                     },
    {"pt-br",             "assets/ui/flags/brazil.dtex"                       },

    // Controller select
#ifdef __DREAMCAST__
    {"controller",        "assets/ui/dc_64.dtex"                              },
#else
    {"controller", "assets/ui/pc_64.png"},
#endif

    // Team select
    {"question",          "assets/ui/question.dtex"                           },

    // Lobby
    {"unknown",           "assets/ui/platforms/unknown.dtex"                  },
    {"linux",             "assets/ui/platforms/linux.dtex"                    },
    {"windows",           "assets/ui/platforms/windows.dtex"                  },
    {"apple",             "assets/ui/platforms/apple.dtex"                    },
    {"raspberrypi",       "assets/ui/platforms/raspberrypi.dtex"              },
    {"android",           "assets/ui/platforms/android.dtex"                  },
    {"ios",               "assets/ui/platforms/apple.dtex"                    },
    {"dreamcast",         "assets/ui/platforms/dreamcast.dtex"                },
    {"psp",               "assets/ui/platforms/psp.dtex"                      },
    {"ps2",               "assets/ui/platforms/ps2.dtex"                      },
    {"ps5",               "assets/ui/platforms/ps5.dtex"                      },
    {"xbox",              "assets/ui/platforms/xbox.dtex"                     },
    {"360",               "assets/ui/platforms/xbox.dtex"                     },
    {"wii",               "assets/ui/platforms/wii.dtex"                      },
    {"wiiu",              "assets/ui/platforms/wiiu.dtex"                     },
    {"switch",            "assets/ui/platforms/switch.dtex"                   },

    // Clubs
    {"FZT_logo",          "assets/${RENDERER}/ui/logo_frozen_thunder_512.dtex"},
    {"FZT_shield",        "assets/${RENDERER}/ui/frozen_thunder_shield.dtex"  },
    {"FLW_logo",          "assets/${RENDERER}/ui/logo_flaming_wheels_512.dtex"},
    {"FLW_shield",        "assets/${RENDERER}/ui/flaming_wheels_shield.dtex"  },
    {"STR_logo",          "assets/${RENDERER}/ui/logo_steel_rebels_512.dtex"  },
    {"STR_shield",        "assets/${RENDERER}/ui/steel_rebels_shield.dtex"    },
    {"LVX_logo",          "assets/${RENDERER}/ui/logo_vixens_512.dtex"        },
    {"LVX_shield",        "assets/${RENDERER}/ui/lucky_vixens_shield.dtex"    },
    {"ESQ_logo",          "assets/${RENDERER}/ui/logo_electric_squad_512.dtex"},
    {"ESQ_shield",        "assets/${RENDERER}/ui/electric_squad_shield.dtex"  },
    {"CRF_logo",          "assets/${RENDERER}/ui/logo_cruel_fuel_512.dtex"    },
    {"CRF_shield",        "assets/${RENDERER}/ui/cruel_fuel_shield.dtex"      },
    {"VNR_logo",          "assets/${RENDERER}/ui/logo_rhinos_512.dtex"        },
    {"VNR_shield",        "assets/${RENDERER}/ui/venomous_rhinos_shield.dtex" },
    {"SKA_logo",          "assets/${RENDERER}/ui/logo_allstars_512.dtex"      },
    {"SKA_shield",        "assets/${RENDERER}/ui/skilled_allstars_shield.dtex"},

    // Stadiums
    {"BSB_preview",       "assets/${RENDERER}/ui/stadiums/BSB_preview.dtex"   },
    {"SHH_preview",       "assets/${RENDERER}/ui/stadiums/SHH_preview.dtex"   },
    {"RHR_preview",       "assets/${RENDERER}/ui/stadiums/RHR_preview.dtex"   },
    {"MLC_preview",       "assets/${RENDERER}/ui/stadiums/MLC_preview.dtex"   },
    {"LLV_preview",       "assets/${RENDERER}/ui/stadiums/LLV_preview.dtex"   },
    {"CSC_preview",       "assets/${RENDERER}/ui/stadiums/CSC_preview.dtex"   },
    {"RND_preview",
     "assets/${RENDERER}/ui/stadiums/RND_preview.dtex"                        }, // Random
    {"UNL_preview",       "assets/${RENDERER}/ui/stadiums/UNL_preview.dtex"   },
};

struct {
    std::string name;
    smlt::Path path;
} MENU_SOUNDS[] = {
    {"chime",           "assets/audio/chime.wav"                                },
    {"SFXNavigate",     "assets/audio/menu_navigate.wav"                        },
    {"SFXConfirm",      "assets/audio/menu_confirm.wav"                         },
#ifndef __DREAMCAST__
    {"Music[Menu]",     "assets/audio/music/1.select.ogg"                       },
    {"Music[Lobby]",    "assets/audio/music/6.connect.ogg"                      },
    {"Music[Theme]",    "assets/audio/music/7.theme.ogg"                        },
#endif
};

struct {
    std::string name;
    smlt::Path path;
} MENU_MESHES [] = {
    {"ball", "assets/models/ball/mesh.dcm"},
};

struct {
    const char* name;
} PERSISTENT_TEXTURES [] = {
    {"vmu-lcd"},
};

static bool menu_assets_loaded = false;

#ifdef DC99_TIMING
/* How long each kind of thing takes, printed to the serial port */
struct Timed {
    const char* what; uint64_t from = smlt::TimeKeeper::now_in_us();
    explicit Timed(const char* w): what(w) {}
    ~Timed() { printf("DC99TIME %6d ms  %s\n", int((smlt::TimeKeeper::now_in_us() - from) / 1000), what); }
};
#define TIMED(x) Timed timed_(x)
#else
#define TIMED(x)
#endif

bool touch_mode_override() {
    return smlt::get_app()->args->arg_value<bool>("touch-mode").value_or(false);
}

static void do_yield() {
    smlt::cr_yield();
}

void load_menu_assets_1() {
    auto assets = smlt::get_app()->shared_assets.get();

    S_INFO("Loading fonts...");
    for(auto& font: MENU_FONTS) {
        TIMED("font");
        smlt::FontFlags flags;
        flags.size = font.size * ui_scale();
        flags.weight = font.weight;
        flags.style = font.style;

        std::string name = smlt::Font::generate_name(font.family, flags.size, flags.weight, flags.style);
        dc99_doing(name.c_str());
        if(!assets->find_font(name)) {
            auto newfnt = assets->new_font_from_family(font.family, flags, smlt::GARBAGE_COLLECT_NEVER);
            newfnt->set_name(name);
            for(auto i = 0u; i < newfnt->page_count(); ++i) {
                newfnt->page(i)->material->set_cull_mode(smlt::CULL_MODE_BACK_FACE);
            }
        }

        do_yield();
    }

    S_INFO("Loading binaries...");

    for(auto& bin: MENU_BINARIES) {
        TIMED(bin.name.c_str());
        if(!assets->find_binary(bin.name)) {
            auto newbin = assets->new_binary_from_file(bin.path, smlt::GARBAGE_COLLECT_NEVER);
            if(newbin) {
                newbin->set_name(bin.name);
            } else {
                S_INFO("Couldn't find file {0}", bin.name);
            }
        }

        do_yield();
    }
}

/* DC99: everything used to be loaded again after every match, 60 pictures and all, most of them for
 * screens nobody was going to. Now the first logos load most things as before, but after a match only the
 * basics come back, and each screen fetches what else it needs through menu_texture() and friends */
static smlt::TexturePtr load_image(const std::string& name, const smlt::Path& path) {
    auto assets = smlt::get_app()->shared_assets.get();
    dc99_doing(path.str().c_str());
    TIMED(name.c_str());

    smlt::TextureFlags flags;
    flags.mipmap = smlt::MIPMAP_GENERATE_NONE;
    flags.filter = smlt::TEXTURE_FILTER_BILINEAR;

    const bool is_persistent = std::any_of(
        std::begin(PERSISTENT_TEXTURES), std::end(PERSISTENT_TEXTURES),
        [&](auto& it) -> bool { return it.name == name; });
    if(is_persistent) flags.auto_upload = false;

    auto tex = assets->new_texture_from_file(path, flags, smlt::GARBAGE_COLLECT_NEVER);
    if(!tex) return tex;
    tex->set_name(name);
    if(!is_persistent) tex->flush();
    return tex;
}

smlt::TexturePtr menu_texture(const std::string& name) {
    auto found = smlt::get_app()->shared_assets->find_texture(name);
    if(found) return found;
    for(auto& tex: MENU_IMAGES) {
        if(tex.name == name) return load_image(tex.name, tex.path);
    }
    return smlt::TexturePtr();
}

static smlt::SoundPtr load_sound(const std::string& name, const smlt::Path& path) {
    dc99_doing(path.str().c_str());
    TIMED(name.c_str());
    smlt::SoundFlags flags;
    flags.stream_audio = false;
    auto snd = smlt::get_app()->shared_assets->new_sound_from_file(path, flags, smlt::GARBAGE_COLLECT_NEVER);
    if(snd) snd->set_name(name);
    return snd;
}

smlt::SoundPtr menu_sound(const std::string& name) {
    auto found = smlt::get_app()->shared_assets->find_sound(name);
    if(found) return found;
    for(auto& snd: MENU_SOUNDS) {
        if(snd.name == name) return load_sound(snd.name, snd.path);
    }
    return smlt::SoundPtr();
}

static smlt::MeshPtr load_mesh(const std::string& name, const smlt::Path& path) {
    dc99_doing(path.str().c_str());
    TIMED(name.c_str());
    smlt::MeshLoadOptions opts;
#ifdef __DREAMCAST__
    opts.override_texture_extension = ".dtex";
#endif
    auto msh = smlt::get_app()->shared_assets->new_mesh_from_file(
        path, smlt::VertexSpecification::DEFAULT, opts, smlt::GARBAGE_COLLECT_NEVER);
    if(msh) msh->set_name(name);
    return msh;
}

smlt::MeshPtr menu_mesh(const std::string& name) {
    auto found = smlt::get_app()->shared_assets->find_mesh(name);
    if(found) return found;
    for(auto& msh: MENU_MESHES) {
        if(msh.name == name) return load_mesh(msh.name, msh.path);
    }
    return smlt::MeshPtr();
}

void load_menu_assets_2() {
    for(auto& snd: MENU_SOUNDS) {
        menu_sound(snd.name);
        do_yield();
    }
    for(auto& msh: MENU_MESHES) {
        menu_mesh(msh.name);
        do_yield();
    }
}

static bool starts_with(const smlt::Path& path, const char* dir) {
    return path.str().compare(0, strlen(dir), dir) == 0;
}

/* While the logos are up. The flags and other consoles' badges wait until somebody needs them */
void load_menu_assets_3() {
    for(auto& tex: MENU_IMAGES) {
        if(starts_with(tex.path, "assets/ui/flags/") || starts_with(tex.path, "assets/ui/platforms/")) continue;
        menu_texture(tex.name);
        do_yield();
    }
    S_INFO("Assets loaded.");
    menu_assets_loaded = true;
}

void load_menu_assets(bool read_block_finalize) {
    if(menu_assets_loaded) {
        return;
    }

    {
        TIMED("ALL MENU ASSETS");
        load_menu_assets_1();
        for(auto name: {"SFXNavigate", "SFXConfirm"}) menu_sound(name);
        for(auto name: {"selector", "buttonA", "buttonB", "Background[Menu]", "vmu-lcd", "unknown", "dreamcast"}) menu_texture(name);
        menu_assets_loaded = true;
    }

    /* DC99: this used to forbid reading the disc from here on. Pictures are fetched when needed now, so after
     * a match every one that wasn't loaded yet failed (and the language screen crashed on its flags) */
    (void) read_block_finalize;
}

void unload_menu_assets() {
    menu_assets_loaded = false;
    smlt::get_app()->vfs->disable_read_blocking();

    auto assets = smlt::get_app()->shared_assets.get();
    for(auto& font: MENU_FONTS) {
        smlt::FontFlags flags;
        flags.size = font.size * ui_scale();
        flags.weight = font.weight;
        flags.style = font.style;

        std::string name = smlt::Font::generate_name(font.family, flags.size, flags.weight, flags.style);

        auto fnt = assets->find_font(name);
        if(fnt) {
            fnt->set_garbage_collection_method(smlt::GARBAGE_COLLECT_PERIODIC);
        }
    }

    /* DC99: the languages and the two menu sounds are small enough to stay (200 KB) */

    for(auto& tex: MENU_IMAGES) {
        auto t = assets->find_texture(tex.name);
        if(t) {
            t->set_garbage_collection_method(smlt::GARBAGE_COLLECT_PERIODIC);
        }
    }

    for(auto& snd: MENU_SOUNDS) {
        auto s = assets->find_sound(snd.name);
        if(s && snd.name.compare(0, 3, "SFX") != 0) {
            s->set_garbage_collection_method(smlt::GARBAGE_COLLECT_PERIODIC);
        }
    }

    for(auto& msh: MENU_MESHES) {
        auto m = assets->find_mesh(msh.name);
        if(m) {
            m->set_garbage_collection_method(smlt::GARBAGE_COLLECT_PERIODIC);
        }
    }

    assets->run_garbage_collection();
}

float menu_aspect() {
    return 4.0f / 3.0f;
}



