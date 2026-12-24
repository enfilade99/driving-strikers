#pragma once
#include <string>

/* DC99: the commentator. Plays on its own, not attached to a screen, so it carries on while the
 * menus move to the next one. Returns false if there is no such clip (then play the normal click) */
bool say(const std::string& name);
