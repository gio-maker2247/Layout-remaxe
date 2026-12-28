#include <Geode/Geode.hpp>
#include <algorithm>
#include <Geode/modify/EditorUI.hpp>

using namespace geode::prelude;

namespace {
enum class GeneratorMode { Layout, Deco };
GeneratorMode s_mode = GeneratorMode::Layout;

int getBpm() { return Mod::get()->getSettingValue<int>("bpm"); }

constexpr float kStartX = 300.f;
constexpr float kGroundY = 105.f;
constexpr float kBasePixelsPerBeat = 60.f;
constexpr int kBarsToGenerate = 4;

void setModeVisual(CCMenu* menu, GeneratorMode mode) {
    if (!menu) return;
    if (auto layout = typeinfo_cast<CCMenuItemSpriteExtra*>(menu->getChildByID("layout-mode"_spr)))
        layout->setOpacity(mode == GeneratorMode::Layout ? 255 : 130);
    if (auto deco = typeinfo_cast<CCMenuItemSpriteExtra*>(menu->getChildByID("deco-mode"_spr)))
        deco->setOpacity(mode == GeneratorMode::Deco ? 255 : 130);
}
}

class $modify(LayoutRemakeEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;
        auto menu = CCMenu::create();
        if (!menu) return true;

        auto layoutButton = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("LAYOUT", 70, true, "goldFont.fnt", "GJ_button_01.png", 30.f, 0.7f),
            this, menu_selector(LayoutRemakeEditorUI::onSelectLayout));
        auto decoButton = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("DECO", 70, true, "goldFont.fnt", "GJ_button_02.png", 30.f, 0.7f),
            this, menu_selector(LayoutRemakeEditorUI::onSelectDeco));
        auto generateButton = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("GENERATE", 90, true, "goldFont.fnt", "GJ_button_03.png", 30.f, 0.7f),
            this, menu_selector(LayoutRemakeEditorUI::onGenerate));

        if (!layoutButton || !decoButton || !generateButton) return true;

        layoutButton->setID("layout-mode"_spr);
        decoButton->setID("deco-mode"_spr);
        generateButton->setID("generate"_spr);
        layoutButton->setPosition({-83.f, 0.f});
        decoButton->setPosition({0.f, 0.f});
        generateButton->setPosition({96.f, 0.f});
        menu->addChild(layoutButton);
        menu->addChild(decoButton);
        menu->addChild(generateButton);
        menu->setPosition({CCDirector::sharedDirector()->getWinSize().width - 205.f, 45.f});
        menu->setID("layout-remake-controls"_spr);
        this->addChild(menu, 1000);
        setModeVisual(menu, s_mode);
        return true;
    }

    void onSelectLayout(CCObject*) {
        s_mode = GeneratorMode::Layout;
        setModeVisual(typeinfo_cast<CCMenu*>(this->getChildByID("layout-remake-controls"_spr)), s_mode);
    }

    void onSelectDeco(CCObject*) {
        s_mode = GeneratorMode::Deco;
        setModeVisual(typeinfo_cast<CCMenu*>(this->getChildByID("layout-remake-controls"_spr)), s_mode);
    }

    void onGenerate(CCObject*) {
        const int bpm = std::clamp(getBpm(), 40, 300);
        const float pixelsPerBeat = kBasePixelsPerBeat * (120.f / static_cast<float>(bpm));
        const int totalBeats = kBarsToGenerate * 4;
        int created = 0;

        if (s_mode == GeneratorMode::Layout) {
            for (int beat = 0; beat < totalBeats; ++beat) {
                const float x = kStartX + static_cast<float>(beat) * pixelsPerBeat;
                if (beat % 4 == 1 || beat % 4 == 3) {
                    if (this->createObject(8, {x, kGroundY})) ++created;
                } else if (beat % 4 == 2) {
                    if (this->createObject(1, {x, kGroundY + 30.f})) ++created;
                }
            }
        } else {
            for (int beat = 0; beat < totalBeats; ++beat) {
                const float x = kStartX + static_cast<float>(beat) * pixelsPerBeat;
                const float y = kGroundY + 105.f + ((beat % 2) ? 24.f : 0.f);
                if (auto object = this->createObject(1, {x, y})) {
                    object->setScale(0.55f);
                    object->setOpacity(150);
                    ++created;
                }
            }
        }

        const char* modeName = s_mode == GeneratorMode::Layout ? "LAYOUT" : "DECO";
        FLAlertLayer::create("Layout Remake",
            fmt::format("{} mode added {} objects using {} BPM. Use Undo to remove this batch.",
                modeName, created, bpm), "OK")->show();
    }
};
