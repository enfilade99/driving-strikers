#pragma once

#include <memory>
#include <vector>


#include <simulant/simulant.h>
#include <simulant/utils/random.h>
#include <simulant/generic/property.h>
#include <simulant/generic/optional.h>

#include "../config.h"


#define DEFINE_PROPERTY(name, member) \
    smlt::Property<decltype(member)> name = {this, member}

class GameConfigHolder {
public:
    GameConfig* _getter() const {
        return (::has_config()) ? get_config() : nullptr;
    }

    bool has_config() const {
        return ::has_config();
    }

    DEFINE_PROPERTY(config, &GameConfigHolder::_getter);
};
