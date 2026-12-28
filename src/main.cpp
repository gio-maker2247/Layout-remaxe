#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <algorithm>
#include <unordered_set>
#include <vector>
#include <utility>

using namespace geode::prelude;

namespace {
constexpr float kGroundY = 105.f;
constexpr float kSpawnLead = 900.f;
constexpr float kStepX = 60.f;
constexpr float kMaxGeneratedDistance = 60000.f;
constexpr int kSpikeID = 8;
constexpr int kBlockID = 1;

void showMessage(const char* title, const std::string& message) {
    FLAlertLayer::create(title, message, "OK")->show();
}
}

class $modify(LayoutRemakeEditorUI, EditorUI) {
    enum class WorkMode { None, LayoutPlaytest, DecoratePlaytest };

    struct Fields {
        CCLayerColor* m_progressPanel = nullptr;
        CCLayerColor* m_progressFill = nullptr;
        CCLabelBMFont* m_progressLabel = nullptr;
        WorkMode m_workMode = WorkMode::None;
        std::vector<std::pair<int, CCPoint>> m_decorTargets;
        std::unordered_set<GameObject*> m_seenObjects;
        size_t m_decorIndex = 0;
        int m_generatedObjects = 0;
        float m_startX = 0.f;
        float m_lastGeneratedX = 0.f;
        float m_endX = 0.f;
        float m_finishedSeconds = 0.f;
        bool m_playtestStarted = false;
        unsigned int m_musicStartMs = 0;
        unsigned int m_musicLengthMs = 0;
        bool m_musicClockReady = false;
    };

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
        // Keep the mod launcher in its own top-center area, away from editor build tools.
        launcherMenu->setPosition({win.width * 0.5f, win.height - 42.f});
        launcherMenu->setID("layout-remake-launcher-menu"_spr);
        this->addChild(launcherMenu, 1000);

        auto panel = CCMenu::create();
        if (!panel) return true;
        panel->setID("layout-remake-panel"_spr);
        panel->setVisible(false);
        auto layoutButton = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("LAYOUT", 78, true, "goldFont.fnt", "GJ_button_01.png", 30.f, 0.7f),
            this, menu_selector(LayoutRemakeEditorUI::onLayoutMode)
        );
        auto decoratedButton = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("DECO", 78, true, "goldFont.fnt", "GJ_button_02.png", 30.f, 0.7f),
            this, menu_selector(LayoutRemakeEditorUI::onDecoMode)
        );
        if (!layoutButton || !decoratedButton) return true;
        layoutButton->setPosition({-62.f, 0.f});
        decoratedButton->setPosition({62.f, 0.f});
        panel->addChild(layoutButton);
        panel->addChild(decoratedButton);
        // The dedicated mode menu opens directly beneath the launcher.
        panel->setPosition({win.width * 0.5f, win.height - 92.f});
        this->addChild(panel, 1000);
        return true;
    }

    void onTogglePanel(CCObject*) {
        if (m_fields->m_workMode != WorkMode::None) return;
        if (auto panel = this->getChildByID("layout-remake-panel"_spr))
            panel->setVisible(!panel->isVisible());
    }

    void showProgress(const std::string& text) {
        if (m_fields->m_progressPanel) m_fields->m_progressPanel->removeFromParent();
        auto win = CCDirector::sharedDirector()->getWinSize();
        m_fields->m_progressPanel = CCLayerColor::create(ccc4(18, 22, 32, 235), 340.f, 104.f);
        if (!m_fields->m_progressPanel) return;
        m_fields->m_progressPanel->setPosition({(win.width - 340.f) / 2.f, (win.height - 104.f) / 2.f});
        m_fields->m_progressPanel->setID("layout-remake-progress"_spr);
        m_fields->m_progressLabel = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
        if (m_fields->m_progressLabel) {
            m_fields->m_progressLabel->setScale(0.48f);
            m_fields->m_progressLabel->setPosition({170.f, 70.f});
            m_fields->m_progressPanel->addChild(m_fields->m_progressLabel);
        }
        auto back = CCLayerColor::create(ccc4(75, 82, 96, 255), 300.f, 12.f);
        back->setAnchorPoint({0.f, 0.f});
        back->setPosition({20.f, 28.f});
        m_fields->m_progressPanel->addChild(back);
        m_fields->m_progressFill = CCLayerColor::create(ccc4(72, 205, 120, 255), 1.f, 12.f);
        m_fields->m_progressFill->setAnchorPoint({0.f, 0.f});
        m_fields->m_progressFill->setPosition({20.f, 28.f});
        m_fields->m_progressPanel->addChild(m_fields->m_progressFill);
        this->addChild(m_fields->m_progressPanel, 2000);
        setProgress(0.f);
    }

    void setProgress(float value) {
        value = std::clamp(value, 0.f, 1.f);
        if (m_fields->m_progressFill)
            m_fields->m_progressFill->setContentSize({300.f * value, 12.f});
    }

    void setProgressText(const std::string& text) {
        if (m_fields->m_progressLabel) m_fields->m_progressLabel->setString(text.c_str());
    }

    void clearProgress() {
        if (m_fields->m_progressPanel) m_fields->m_progressPanel->removeFromParent();
        m_fields->m_progressPanel = nullptr;
        m_fields->m_progressFill = nullptr;
        m_fields->m_progressLabel = nullptr;
    }

    void finishWork(const std::string& text) {
        setProgress(1.f);
        setProgressText(text);
        m_fields->m_workMode = WorkMode::None;
        m_fields->m_finishedSeconds = 2.5f;
        m_fields->m_playtestStarted = false;
        if (auto panel = this->getChildByID("layout-remake-panel"_spr)) panel->setVisible(true);
    }

    void failWork(const std::string& text) {
        clearProgress();
        m_fields->m_workMode = WorkMode::None;
        m_fields->m_playtestStarted = false;
        this->unschedule(schedule_selector(LayoutRemakeEditorUI::updateWork));
        showMessage("Layout Remake", text);
        if (auto panel = this->getChildByID("layout-remake-panel"_spr)) panel->setVisible(true);
    }

    float playerX() {
        auto layer = LevelEditorLayer::get();
        if (!layer || !layer->m_player1) return m_fields->m_startX;
        return layer->m_player1->getPositionX();
    }

    unsigned int currentMusicTimeMs() {
        auto audio = FMODAudioEngine::sharedEngine();
        if (!audio) return 0;
        const int channel = audio->getMusicChannelID(0);
        if (channel < 0) return 0;
        return audio->getMusicTimeMS(channel);
    }

    void updateMusicClock() {
        auto audio = FMODAudioEngine::sharedEngine();
        if (!audio) return;
        const int channel = audio->getMusicChannelID(0);
        if (channel < 0) return;

        const unsigned int now = audio->getMusicTimeMS(channel);
        const unsigned int length = audio->getMusicLengthMS(channel);
        if (length == 0) return;

        if (!m_fields->m_musicClockReady) {
            m_fields->m_musicStartMs = now;
            m_fields->m_musicLengthMs = length;
            m_fields->m_musicClockReady = true;
        }
    }

    float musicProgress() {
        updateMusicClock();
        if (!m_fields->m_musicClockReady || m_fields->m_musicLengthMs == 0) return -1.f;

        const unsigned int now = currentMusicTimeMs();
        const unsigned int elapsed = now >= m_fields->m_musicStartMs
            ? now - m_fields->m_musicStartMs : 0;
        return std::clamp(
            static_cast<float>(elapsed) / static_cast<float>(m_fields->m_musicLengthMs),
            0.f, 1.f
        );
    }

    float musicDrivenX() {
        const float progress = musicProgress();
        if (progress < 0.f) return playerX();
        return m_fields->m_startX + progress * (m_fields->m_endX - m_fields->m_startX);
    }

    void beginAutomaticPlaytest(WorkMode mode, const std::string& label) {
        auto layer = LevelEditorLayer::get();
        if (!layer || !layer->m_level) {
            showMessage("Layout Remake", "Open a level in the editor first.");
            return;
        }
        if (layer->m_playbackMode == PlaybackMode::Playing) {
            showMessage("Layout Remake", "Stop the current editor playtest first.");
            return;
        }

        m_fields->m_workMode = mode;
        m_fields->m_generatedObjects = 0;
        m_fields->m_startX = layer->m_player1 ? layer->m_player1->getPositionX() : 0.f;
        m_fields->m_lastGeneratedX = m_fields->m_startX + 240.f;
        float existingEnd = layer->getLastObjectX();
        m_fields->m_endX = std::max(existingEnd, m_fields->m_startX + 6000.f);
        m_fields->m_endX = std::min(m_fields->m_endX, m_fields->m_startX + kMaxGeneratedDistance);
        m_fields->m_playtestStarted = false;
        m_fields->m_musicStartMs = 0;
        m_fields->m_musicLengthMs = 0;
        m_fields->m_musicClockReady = false;

        showProgress(label);
        if (auto panel = this->getChildByID("layout-remake-panel"_spr)) panel->setVisible(false);

        // Start the editor's own playtest, not a separate PlayLayer or an offline generator.
        this->onPlaytest(nullptr);
        m_fields->m_playtestStarted = (layer->m_playbackMode == PlaybackMode::Playing);
        if (!m_fields->m_playtestStarted) {
            failWork("The editor playtest could not be started.");
            return;
        }
        this->schedule(schedule_selector(LayoutRemakeEditorUI::updateWork), 0.03f);
    }

    void onLayoutMode(CCObject*) {
        if (m_fields->m_workMode != WorkMode::None) return;
        auto layer = LevelEditorLayer::get();
        if (!layer || !layer->m_level) {
            showMessage("Layout Remake", "Open a level in the editor first.");
            return;
        }
        beginAutomaticPlaytest(WorkMode::LayoutPlaytest, "Inspecting level...");
    }

    void onDecoMode(CCObject*) {
        if (m_fields->m_workMode != WorkMode::None) return;
        auto layer = LevelEditorLayer::get();
        if (!layer || !layer->m_level) {
            showMessage("Layout Remake", "Open a level in the editor first.");
            return;
        }

        m_fields->m_decorTargets.clear();
        m_fields->m_seenObjects.clear();
        auto objects = layer->getAllObjects();
        if (!objects || objects->count() == 0) {
            showMessage("Layout Remake", "No layout found in this level.");
            return;
        }

        // Inspect the complete existing layout; selection is not required.
        for (auto object : CCArrayExt<GameObject*>(objects)) {
            if (!object) continue;
            const int id = object->m_objectID;
            // Decorate only objects with real collision geometry: solid blocks and slopes.
            // Hazards, triggers, portals and non-solid decoration are deliberately excluded.
            const auto type = object->m_objectType;
            if (type == GameObjectType::Solid || type == GameObjectType::Slope ||
                type == GameObjectType::CollisionObject) {
                m_fields->m_decorTargets.push_back({id, object->getPosition()});
            }
        }
        if (m_fields->m_decorTargets.empty()) {
            showMessage("Layout Remake", "No layout found in this level.");
            return;
        }
        std::sort(m_fields->m_decorTargets.begin(), m_fields->m_decorTargets.end(),
            [](auto const& a, auto const& b) { return a.second.x < b.second.x; });
        m_fields->m_decorIndex = 0;
        beginAutomaticPlaytest(WorkMode::DecoratePlaytest, "Inspecting layout...");
    }

    void updateLayoutDuringPlaytest(LevelEditorLayer* layer) {
        const float x = playerX();
        const float timelineX = musicDrivenX();
        const float spawnUntil = std::min(std::min(x + kSpawnLead, timelineX + kSpawnLead), m_fields->m_endX);
        int batch = 0;
        while (m_fields->m_lastGeneratedX <= spawnUntil && batch++ < 10) {
            const float objectX = m_fields->m_lastGeneratedX;
            const int step = static_cast<int>((objectX - m_fields->m_startX) / kStepX);
            int objectID = 0;
            float y = kGroundY;
            // Rhythm is emitted against the live playtest timeline; each object is placed
            // ahead of the player so it becomes part of the editor level before being reached.
            if (step % 4 == 1 || step % 4 == 3) objectID = kSpikeID;
            else if (step % 8 == 6) { objectID = kBlockID; y += 30.f; }
            if (objectID) {
                if (this->createObject(objectID, {objectX, y})) ++m_fields->m_generatedObjects;
            }
            m_fields->m_lastGeneratedX += kStepX;
        }
        const float span = std::max(1.f, m_fields->m_endX - m_fields->m_startX);
        setProgress(0.05f + 0.95f * std::clamp((x - m_fields->m_startX) / span, 0.f, 1.f));
        if (x >= m_fields->m_endX - 120.f || musicProgress() >= 0.999f) {
            this->onStopPlaytest(nullptr);
            finishWork(fmt::format("Layout generated. {} objects placed.", m_fields->m_generatedObjects));
        }
    }

    void updateDecorationDuringPlaytest(LevelEditorLayer* layer) {
        const float x = playerX();
        const float timelineX = musicDrivenX();
        const float inspectRange = std::min(x + kSpawnLead, timelineX + kSpawnLead);
        size_t made = 0;
        while (m_fields->m_decorIndex < m_fields->m_decorTargets.size() && made < 10) {
            auto const& target = m_fields->m_decorTargets[m_fields->m_decorIndex];
            if (target.second.x > inspectRange) break;
            const auto p = target.second;
            // Three decorative pieces are attached to each existing layout object.
            auto a = this->createObject(233, {p.x - 15.f, p.y + 15.f});
            auto b = this->createObject(245, {p.x + 15.f, p.y + 15.f});
            auto c = this->createObject(277, {p.x, p.y - 15.f});
            for (auto deco : {a, b, c}) {
                if (deco) {
                    deco->setScale(0.65f);
                    deco->setOpacity(190);
                    ++m_fields->m_generatedObjects;
                }
            }
            ++m_fields->m_decorIndex;
            ++made;
        }
        const float progress = m_fields->m_decorTargets.empty() ? 1.f :
            static_cast<float>(m_fields->m_decorIndex) / static_cast<float>(m_fields->m_decorTargets.size());
        setProgress(progress);
        if (m_fields->m_decorIndex >= m_fields->m_decorTargets.size() &&
            (musicProgress() >= 0.999f || x >= m_fields->m_decorTargets.back().second.x - 120.f)) {
            this->onStopPlaytest(nullptr);
            finishWork(fmt::format("Decoration generated. {} decoration objects placed.", m_fields->m_generatedObjects));
        }
    }

    void updateWork(float dt) {
        auto layer = LevelEditorLayer::get();
        if (!layer) {
            failWork("The editor level was closed before the operation finished.");
            return;
        }

        if (m_fields->m_workMode != WorkMode::None && layer->m_playbackMode != PlaybackMode::Playing) {
            finishWork(m_fields->m_workMode == WorkMode::LayoutPlaytest
                ? fmt::format("Playtest ended. {} layout objects placed.", m_fields->m_generatedObjects)
                : fmt::format("Playtest ended. {} decoration objects placed.", m_fields->m_generatedObjects));
            return;
        }

        if (m_fields->m_workMode == WorkMode::LayoutPlaytest) {
            updateLayoutDuringPlaytest(layer);
            return;
        }
        if (m_fields->m_workMode == WorkMode::DecoratePlaytest) {
            updateDecorationDuringPlaytest(layer);
            return;
        }

        if (m_fields->m_workMode == WorkMode::None && m_fields->m_finishedSeconds > 0.f) {
            m_fields->m_finishedSeconds -= dt;
            if (m_fields->m_finishedSeconds <= 0.f) clearProgress();
        }
    }
};
