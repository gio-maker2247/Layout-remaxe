#include <Geode/Geode.hpp>

#include "LayoutGenerator/LayoutGeneratorLayer.hpp"
#include "LevelEditorLayer.cpp"

using namespace geode::prelude;

#include <Geode/modify/EditorUI.hpp>
class $modify(EditorUI) {
    LayoutGeneratorLayer* getBuilder() {
        return static_cast<MyLevelEditorLayer*>(m_editorLayer)->m_fields->m_builder;
    }

    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) {
            return false;
        }

        auto buildSprite = ButtonSprite::create("LAYOUT", "goldFont.fnt", "GJ_button_01.png", 0.8f);
        buildSprite->setScale(0.83f);
        auto buildButton = CCMenuItemSpriteExtra::create(
            buildSprite, getBuilder(), menu_selector(LayoutGeneratorLayer::onBuildButton));
        buildButton->setID("build-button"_spr);


        auto decoSprite = ButtonSprite::create("DECO", "goldFont.fnt", "GJ_button_02.png", 0.8f);
        decoSprite->setScale(0.83f);
        auto decoButton = CCMenuItemSpriteExtra::create(
            decoSprite, getBuilder(), menu_selector(LayoutGeneratorLayer::onDecoButton));
        decoButton->setID("deco-button"_spr);

        auto settingsSprite = CircleButtonSprite::createWithSpriteFrameName(
            // @geode-ignore(unknown-resource)
            "geode.loader/settings.png", 1.f, CircleBaseColor::DarkAqua);
        settingsSprite->setScale(0.83f);
        auto settingsButton = CCMenuItemSpriteExtra::create(
            settingsSprite, getBuilder(), menu_selector(LayoutGeneratorLayer::onSettingsButton));
        settingsButton->setID("settings-button"_spr);

        auto menu = getChildByID("playback-menu");
        menu->addChild(buildButton);
        menu->addChild(decoButton);
        menu->addChild(settingsButton);
        m_uiItems->addObject(buildButton);
        m_uiItems->addObject(decoButton);
        m_uiItems->addObject(settingsButton);
        menu->updateLayout();

        return true;
    }
};
