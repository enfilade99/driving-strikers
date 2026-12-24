#include <simulant/simulant.h>
#include "voice.h"

#if defined(USE_VOICES) && !defined(DC99_SERVER)
static const struct { const char* name; const char* file; } CLIPS[] = {
    {"Congratulations", "Congratulations"}, {"Start", "StartYourEngines"},
    {"LetsGo", "LetsGo"},                   {"Strikers", "DrivingStrikers"},

    {"BSB", "Stadium_BlueSkyBeach"},   {"CSC", "Stadium_CobblestoneCastle"},
    {"LLV", "Stadium_LaplandVillage"}, {"MLC", "Stadium_MoonLightCity"},
    {"RHR", "Stadium_RedHotRocks"},    {"SHH", "Stadium_SkyHighHoops"},

    {"CRF", "Team_CruelFuel"},     {"ESQ", "Team_ElectricSquad"},
    {"FLW", "Team_FlamingWheels"}, {"FZT", "Team_FrozenThunder"},
    {"LVX", "Team_LuckyVixens"},   {"SKA", "Team_SkilledAllstars"},
    {"STR", "Team_SteelRebels"},   {"VNR", "Team_VenomousRhinos"},
};
#endif

bool say(const std::string& name) {
#if defined(USE_VOICES) && !defined(DC99_SERVER)
    static smlt::PlayingSoundPtr talking;
    static smlt::SoundPtr clip;   /* the clips are 2 MB together, so only the latest stays in memory */

    for(auto& c: CLIPS) {
        if(name != c.name) continue;

        auto app = smlt::get_app();
        const auto path = std::string("assets/audio/voice/riggs/") + c.file + ".wav";
        if(!app->vfs->locate_file(path)) return false;

        /* One line at a time: the latest choice wins */
        if(talking && !talking->is_destroyed()) talking->stop();
        talking.reset();

        smlt::SoundFlags flags;
        flags.stream_audio = false;
        clip = app->shared_assets->new_sound_from_file(path, flags);
        if(!clip) return false;
        talking = app->sound_driver->play_sound(clip);
        return true;
    }
#else
    (void) name;
#endif
    return false;
}
