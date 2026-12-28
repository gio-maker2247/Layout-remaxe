#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <algorithm>

using namespace geode::prelude;

namespace {
constexpr float kStartX = 300.f;
constexpr float kGroundY = 105.f;
constexpr float kBasePixelsPerBeat = 60.f;
constexpr int kBarsToGenerate = 4;

int getBpm() {
    return std::clamp(Mod::get()->getSettingValue<int>("bpm"), 40, 300);
}

float getPixelsPerBeat(int bpm) {
    return kBasePixelsPerBeat * (120.f / static_cast<float>(bpm));
}

void showMessage(const char* title, const std::string& message) {
    FLAlertLayer::create(title, message, "OK")->show();
}
}

class $modify(LayoutRemakeEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

        // A dedicated launcher keeps Layout Remake separate from the editor tools.
        auto launcherMenu = CCMenu::create();
        auto launcher = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("LR", 42, true, "goldFont.fnt", "GJ_button_04.png", 30.f, 0.8f),
            this, menu_selector(LayoutRemakeEditorUI::onTogglePanel)
        );
        if (!launcherMenu || !launcher) return true;

        launcher->setID("layout-remake-launcher"_spr);
        launcherMenu->addChild(launcher);
        launcherMenu->setPosition({CCDirector::sharedDirector()->getWinSize().width - 34.f, 90.f});
        launcherMenu->setID("layout-remake-launcher-menu"_spr);
        this->addChild(launcherMenu, 1000);

        auto panel = CCMenu::create();
        if (!panel) return true;
        panel->setID("layout-remake-panel"_spr);
        panel->setVisible(false);

        auto layoutButton = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("LAYOUT", 78, true, "goldFont.fnt", "GJ_button_01.png", 30.f, 0.7f),
            this, menu_selector(LayoutRemakeEditorUI::onGenerateLayout)
        );
        auto decoratedButton = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("DECORATED", 105, true, "goldFont.fnt", "GJ_button_02.png", 30.f, 0.65f),
            this, menu_selector(LayoutRemakeEditorUI::onGenerateDecorated)
        );
        if (!layoutButton || !decoratedButton) return true;

        layoutButton->setPosition({-62.f, 0.f});
        decoratedButton->setPosition({62.f, 0.f});
        panel->addChild(layoutButton);
        panel->addChild(decoratedButton);
        panel->setPosition({CCDirector::sharedDirector()->getWinSize().width - 150.f, 90.f});
        this->addChild(panel, 1000);
        return true;
    }

    void onTogglePanel(CCObject*) {
        if (auto panel = this->getChildByID("layout-remake-panel"_spr))
            panel->setVisible(!panel->isVisible());
    }

    void generate(bool decorated) {
        const int bpm = getBpm();
        const float pixelsPerBeat = getPixelsPerBeat(bpm);
        const int totalBeats = kBarsToGenerate * 4;
        int layoutObjects = 0;
        int decoObjects = 0;

        for (int beat = 0; beat < totalBeats; ++beat) {
            const float x = kStartX + static_cast<float>(beat) * pixelsPerBeat;
            float obstacleY = kGroundY;
            int obstacleID = 0;

            if (beat % 4 == 1 || beat % 4 == 3) {
                obstacleID = 8; // spike
            } else if (beat % 4 == 2) {
                obstacleID = 1; // block
                obstacleY = kGroundY + 30.f;
            }

            if (obstacleID == 0) continue;
            if (this->createObject(obstacleID, {x, obstacleY})) {
                ++layoutObjects;

                if (decorated) {
                    // Put decoration on the opposite side of the obstacle's height.
                    const float decoY = obstacleY >= kGroundY + 20.f
                        ? obstacleY + 45.f
                        : obstacleY - 45.f;
                    if (auto deco = this->createObject(1, {x, decoY})) {
                        deco->setScale(0.55f);
                        deco->setOpacity(150);
                        ++decoObjects;
                    }
                }
            }
        }

        if (decorated) {
            showMessage("Layout Remake",
                fmt::format("Decorated layout created: {} gameplay objects and {} decoration blocks ({} BPM). Use Undo to remove this batch.",
                    layoutObjects, decoObjects, bpm));
        } else {
            showMessage("Layout Remake",
                fmt::format("Layout created: {} gameplay objects ({} BPM). Use Undo to remove this batch.",
                    layoutObjects, bpm));
        }
    }

    void onGenerateLayout(CCObject*) {
        this->generate(false);
    }

    void onGenerateDecorated(CCObject*) {
        this->generate(true);
    }
};
