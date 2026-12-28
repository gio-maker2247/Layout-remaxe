#include <Geode/Geode.hpp>

#include "GameObjectPool/GameObjectPool.hpp"
#include "Settings/ObjectSettings.hpp"

using namespace geode::prelude;

$on_mod(Loaded) {
    if (!Mod::get()->registerCustomSettingType("objects", &ObjectSettings::parse)) {
        log::error("Failed to register custom setting type");
    }
}

$on_game(Loaded) {
    std::unordered_map<std::string, uint32_t> customObjects;
    GameObjectPool::generatePool(customObjects);
    ObjectSettingsNode::generateLayout(customObjects);
}
