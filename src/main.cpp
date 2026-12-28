#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>

#include "GameObjectPool/GameObjectPool.hpp"
#include "LayoutGenerator/LayoutGeneratorLayer.hpp"
#include "Settings/ObjectSettings.hpp"
#include "LevelEditorLayer.cpp"

using namespace geode::prelude;

// The original Layout Generator engine builds from live PlayerObject data while
// the editor playtest is running. This keeps that gameplay-aware engine intact,
// while exposing it through Layout Remake's own separate menu.
class $modify(LayoutRemakeEditorUI, EditorUI) {
    LayoutGeneratorLayer* getBuilder() {
        auto layer = static_cast<MyLevelEditorLayer*>(m_editorLayer);
        return layer ? layer->m_fields->m_builder : nullptr;
    }

    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

        auto win = CCDirector::sharedDirector()->getWinSize();
        auto launcherMenu = CCMenu::create();
        auto launcher = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("LR", 42, true, "goldFont.fnt", "GJ_button_04.png", 30.f, 0.8f),
            this, menu_selector(LayoutRemakeEditorUI::onTogglePanel)
        );
        if (!launcherMenu || !launcher) return true;

        launcher->setID("layout-remake-launcher"_spr);
        launcherMenu->addChild(launcher);
        launcherMenu->setPosition({win.width * 0.5f, win.height - 42.f});
        launcherMenu->setID("layout-remake-launcher-menu"_spr);
        this->addChild(launcherMenu, 1000);

        auto panel = CCMenu::create();
        if (!panel) return true;
        panel->setID("layout-remake-panel"_spr);
        panel->setVisible(false);

        auto layoutButton = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("LAYOUT", 86, true, "goldFont.fnt", "GJ_button_01.png", 30.f, 0.7f),
            this, menu_selector(LayoutRemakeEditorUI::onLayoutMode)
        );
        if (!layoutButton) return true;
        panel->addChild(layoutButton);
        panel->setPosition({win.width * 0.5f, win.height - 92.f});
        this->addChild(panel, 1000);
        return true;
    }

    void onTogglePanel(CCObject*) {
        auto builder = getBuilder();
        if (builder && builder->getIsBuilding()) return;
        if (auto panel = this->getChildByID("layout-remake-panel"_spr))
            panel->setVisible(!panel->isVisible());
    }

    void onLayoutMode(CCObject*) {
        auto builder = getBuilder();
        if (!builder) {
            FLAlertLayer::create("Layout Remake", "The layout engine is not ready.", "OK")->show();
            return;
        }
        if (auto panel = this->getChildByID("layout-remake-panel"_spr))
            panel->setVisible(false);
        // Original engine: starts editor playtest and generates around the
        // actual player trail, movement, gamemode, gravity, speed and clicks.
        builder->onBuildButton(nullptr);
    }
};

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
