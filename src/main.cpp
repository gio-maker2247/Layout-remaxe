#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <algorithm>

using namespace geode::prelude;

namespace {
enum class GeneratorMode { Layout, Deco };
GeneratorMode s_mode = GeneratorMode::Layout;
LevelEditorLayer* s_editorLayer = nullptr;
CCDrawNode* s_preview = nullptr;

int getBpm() { return Mod::get()->getSettingValue<int>("bpm"); }

constexpr float kStartX = 300.f;
constexpr float kGroundY = 105.f;
constexpr float kBasePixelsPerBeat = 60.f;
constexpr int kBarsToGenerate = 4;

float getPixelsPerBeat(int bpm) {
    return kBasePixelsPerBeat * (120.f / static_cast<float>(bpm));
}

void clearPreview() {
    if (s_preview) {
        s_preview->removeFromParentAndCleanup(true);
        s_preview = nullptr;
    }
}

void setModeVisual(CCMenu* menu, GeneratorMode mode) {
    if (!menu) return;
    if (auto layout = typeinfo_cast<CCMenuItemSpriteExtra*>(menu->getChildByID("layout-mode"_spr)))
        layout->setOpacity(mode == GeneratorMode::Layout ? 255 : 130);
    if (auto deco = typeinfo_cast<CCMenuItemSpriteExtra*>(menu->getChildByID("deco-mode"_spr)))
        deco->setOpacity(mode == GeneratorMode::Deco ? 255 : 130);
}

void drawPreviewObject(CCDrawNode* draw, float x, float y, bool spike, ccColor4F fill, ccColor4F outline) {
    if (spike) {
        CCPoint points[] = {{x - 15.f, y}, {x + 15.f, y}, {x, y + 30.f}};
        draw->drawPolygon(points, 3, fill, 2.f, outline);
    } else {
        CCPoint points[] = {
            {x - 15.f, y - 15.f}, {x + 15.f, y - 15.f},
            {x + 15.f, y + 15.f}, {x - 15.f, y + 15.f}
        };
        draw->drawPolygon(points, 4, fill, 2.f, outline);
    }
}
}

class $modify(LayoutRemakeEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;
        clearPreview();
        s_editorLayer = editorLayer;

        auto menu = CCMenu::create();
        if (!menu) return true;

        auto layoutButton = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("LAYOUT", 70, true, "goldFont.fnt", "GJ_button_01.png", 30.f, 0.7f),
            this, menu_selector(LayoutRemakeEditorUI::onSelectLayout));
        auto decoButton = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("DECO", 70, true, "goldFont.fnt", "GJ_button_02.png", 30.f, 0.7f),
            this, menu_selector(LayoutRemakeEditorUI::onSelectDeco));
        auto previewButton = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("PREVIEW", 82, true, "goldFont.fnt", "GJ_button_04.png", 30.f, 0.7f),
            this, menu_selector(LayoutRemakeEditorUI::onPreview));
        auto generateButton = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("GENERATE", 90, true, "goldFont.fnt", "GJ_button_03.png", 30.f, 0.7f),
            this, menu_selector(LayoutRemakeEditorUI::onGenerate));

        if (!layoutButton || !decoButton || !previewButton || !generateButton) return true;

        layoutButton->setID("layout-mode"_spr);
        decoButton->setID("deco-mode"_spr);
        previewButton->setID("preview"_spr);
        generateButton->setID("generate"_spr);
        layoutButton->setPosition({-150.f, 0.f});
        decoButton->setPosition({-55.f, 0.f});
        previewButton->setPosition({48.f, 0.f});
        generateButton->setPosition({158.f, 0.f});
        menu->addChild(layoutButton);
        menu->addChild(decoButton);
        menu->addChild(previewButton);
        menu->addChild(generateButton);
        menu->setPosition({CCDirector::sharedDirector()->getWinSize().width - 270.f, 45.f});
        menu->setID("layout-remake-controls"_spr);
        this->addChild(menu, 1000);
        setModeVisual(menu, s_mode);
        return true;
    }

    void onExit() {
        clearPreview();
        s_editorLayer = nullptr;
        EditorUI::onExit();
    }

    void onSelectLayout(CCObject*) {
        clearPreview();
        s_mode = GeneratorMode::Layout;
        setModeVisual(typeinfo_cast<CCMenu*>(this->getChildByID("layout-remake-controls"_spr)), s_mode);
    }

    void onSelectDeco(CCObject*) {
        clearPreview();
        s_mode = GeneratorMode::Deco;
        setModeVisual(typeinfo_cast<CCMenu*>(this->getChildByID("layout-remake-controls"_spr)), s_mode);
    }

    void onPreview(CCObject*) {
        clearPreview();
        if (!s_editorLayer) return;

        const int bpm = std::clamp(getBpm(), 40, 300);
        const float pixelsPerBeat = getPixelsPerBeat(bpm);
        s_preview = CCDrawNode::create();
        if (!s_preview) return;
        s_preview->setID("layout-remake-preview"_spr);
        s_editorLayer->addChild(s_preview, 10000);

        const ccColor4F layoutFill = {0.15f, 0.85f, 1.f, 0.35f};
        const ccColor4F layoutLine = {0.15f, 0.9f, 1.f, 0.95f};
        const ccColor4F decoFill = {1.f, 0.75f, 0.2f, 0.30f};
        const ccColor4F decoLine = {1.f, 0.8f, 0.25f, 0.9f};

        for (int beat = 0; beat < kBarsToGenerate * 4; ++beat) {
            const float x = kStartX + static_cast<float>(beat) * pixelsPerBeat;
            if (s_mode == GeneratorMode::Layout) {
                if (beat % 4 == 1 || beat % 4 == 3)
                    drawPreviewObject(s_preview, x, kGroundY, true, layoutFill, layoutLine);
                else if (beat % 4 == 2)
                    drawPreviewObject(s_preview, x, kGroundY + 30.f, false, layoutFill, layoutLine);
            } else {
                const float y = kGroundY + 105.f + ((beat % 2) ? 24.f : 0.f);
                drawPreviewObject(s_preview, x, y, false, decoFill, decoLine);
            }
        }

        FLAlertLayer::create("Layout Remake Preview",
            fmt::format("Preview only: {} mode, 4 bars, {} BPM. Press Generate to place the objects in your level.",
                s_mode == GeneratorMode::Layout ? "LAYOUT" : "DECO", bpm), "OK")->show();
    }

    void onGenerate(CCObject*) {
        clearPreview();
        const int bpm = std::clamp(getBpm(), 40, 300);
        const float pixelsPerBeat = getPixelsPerBeat(bpm);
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
