#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>

using namespace geode::prelude;

// First safe milestone: confirm that the mod loads in Geometry Dash.
// The generator itself will be implemented in later steps.
class $modify(LayoutRemakeMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) {
            return false;
        }

        log::info("Layout Remake loaded.");

        auto menu = this->getChildByID("bottom-menu");
        if (menu) {
            auto sprite = CCSprite::createWithSpriteFrameName("GJ_hammerIcon_001.png");
            if (sprite) {
                auto button = CCMenuItemSpriteExtra::create(
                    sprite,
                    this,
                    menu_selector(LayoutRemakeMenuLayer::onLayoutRemake)
                );

                if (button) {
                    button->setID("layout-remake-button"_spr);
                    menu->addChild(button);
                    menu->updateLayout();
                }
            }
        }

        return true;
    }

    void onLayoutRemake(CCObject*) {
        FLAlertLayer::create(
            "Layout Remake",
            "The project scaffold is loaded! Layout generation and music sync are coming next.",
            "OK"
        )->show();
    }
};
