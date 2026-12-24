#pragma once
#include <string>

namespace smlt { class SceneManager; class ArgParser; }

/* One line on stdout for the lobby program (tools/server/ds_lobby.py) */
void dc99_server_log(const std::string& line);

#ifdef DC99_SERVER
std::string dc99_server_first_scene();
void dc99_server_register(smlt::SceneManager* scenes, smlt::ArgParser* args);
#endif
