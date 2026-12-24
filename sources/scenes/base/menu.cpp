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
#ifdef USE_VOICES
    {"Congratulations", "assets/audio/voice/riggs/Congratulations.wav"          },
    {"Start",           "assets/audio/voice/riggs/StartYourEngines.wav"         },
    {"LetsGo",          "assets/audio/voice/riggs/LetsGo.wav"                   },
    {"Strikers",        "assets/audio/voice/riggs/DrivingStrikers.wav"          },

    {"BSB",             "assets/audio/voice/riggs/Stadium_BlueSkyBeach.wav"     },
    {"CSC",             "assets/audio/voice/riggs/Stadium_CobblestoneCastle.wav"},
    {"LLV",             "assets/audio/voice/riggs/Stadium_LaplandVillage.wav"   },
    {"MLC",             "assets/audio/voice/riggs/Stadium_MoonLightCity.wav"    },
    {"RHR",             "assets/audio/voice/riggs/Stadium_RedHotRocks.wav"      },
    {"SHH",             "assets/audio/voice/riggs/Stadium_SkyHighHoops.wav"     },

    {"CRF",             "assets/audio/voice/riggs/Team_CruelFuel.wav"           },
    {"ESQ",             "assets/audio/voice/riggs/Team_ElectricSquad.wav"       },
    {"FLW",             "assets/audio/voice/riggs/Team_FlamingWheels.wav"       },
    {"FZT",             "assets/audio/voice/riggs/Team_FrozenThunder.wav"       },
    {"LVX",             "assets/audio/voice/riggs/Team_LuckyVixens.wav"         },
    {"SKA",             "assets/audio/voice/riggs/Team_SkilledAllstars.wav"     },
    {"STR",             "assets/audio/voice/riggs/Team_SteelRebels.wav"         },
    {"VNR",             "assets/audio/voice/riggs/Team_VenomousRhinos.wav"      },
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
        smlt::FontFlags flags;
        flags.size = font.size * ui_scale();
        flags.weight = font.weight;
        flags.style = font.style;

        std::string name = smlt::Font::generate_name(font.family, flags.size, flags.weight, flags.style);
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

void load_menu_assets_2() {
    auto assets = smlt::get_app()->shared_assets.get();

    S_INFO("Loading sounds...");

    for(auto& snd: MENU_SOUNDS) {
        smlt::SoundFlags flags;
        flags.stream_audio = false;

        if(!assets->find_sound(snd.name)) {
            auto newtex = assets->new_sound_from_file(
                snd.path, flags,
                smlt::GARBAGE_COLLECT_NEVER
                );
            newtex->set_name(snd.name);
        }

        do_yield();
    }

    smlt::MeshLoadOptions opts;
#ifdef __DREAMCAST__
    opts.override_texture_extension = ".dtex";
#endif

    S_INFO("Loading meshes...");
    for(auto& msh: MENU_MESHES) {
        if(!assets->find_mesh(msh.name)) {
            auto newtex = assets->new_mesh_from_file(
                msh.path, smlt::VertexSpecification::DEFAULT, opts,
                smlt::GARBAGE_COLLECT_NEVER
                );
            newtex->set_name(msh.name);
        }

        do_yield();
    }
}

void load_menu_assets_3() {
    auto assets = smlt::get_app()->shared_assets.get();

    smlt::TextureFlags flags;
    flags.mipmap = smlt::MIPMAP_GENERATE_NONE;
    flags.filter = smlt::TEXTURE_FILTER_BILINEAR;

    S_INFO("Loading images...");

    for(auto& tex: MENU_IMAGES) {
        if(!assets->find_texture(tex.name)) {
            bool is_persistent = std::find_if(
             std::begin(PERSISTENT_TEXTURES),
             std::end(PERSISTENT_TEXTURES),
             [&](auto& it) -> bool { return it.name == tex.name;}
            ) != std::end(PERSISTENT_TEXTURES);

            if(is_persistent) {
                auto flags2 = flags;
                flags2.auto_upload = false;
                auto newtex = assets->new_texture_from_file(tex.path, flags2, smlt::GARBAGE_COLLECT_NEVER);
                newtex->set_name(tex.name);
            } else {
                auto newtex = assets->new_texture_from_file(tex.path, flags, smlt::GARBAGE_COLLECT_NEVER);
                newtex->set_name(tex.name);
                newtex->flush();
            }
        }

        do_yield();
    }

    S_INFO("Assets loaded.");
    menu_assets_loaded = true;
}

void load_menu_assets(bool read_block_finalize) {
    if(menu_assets_loaded) {
        return;
    }

    load_menu_assets_1();
    load_menu_assets_2();
    load_menu_assets_3();

    if(read_block_finalize) {
        smlt::get_app()->vfs->enable_read_blocking();
    }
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

    for(auto& bin: MENU_BINARIES) {
        auto b = assets->find_binary(bin.name);
        if(b) {
            b->set_garbage_collection_method(smlt::GARBAGE_COLLECT_PERIODIC);
        }
    }

    for(auto& tex: MENU_IMAGES) {
        auto t = assets->find_texture(tex.name);
        if(t) {
            t->set_garbage_collection_method(smlt::GARBAGE_COLLECT_PERIODIC);
        }
    }

    for(auto& snd: MENU_SOUNDS) {
        auto s = assets->find_sound(snd.name);
        if(s) {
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



