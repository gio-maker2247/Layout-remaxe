#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/FMODAudioEngine.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <algorithm>
#include <vector>
#include <utility>
#include <cmath>
#include <cstdint>

using namespace geode::prelude;

namespace {
constexpr float kGroundY = 105.f;
constexpr float kMaxGeneratedDistance = 60000.f;
constexpr int kSpikeID = 8;
constexpr int kBlockID = 1;

void showMessage(const char* title, const std::string& message) {
    FLAlertLayer::create(title, message, "OK")->show();
}
}


class $modify(LayoutRemakeAudio, FMODAudioEngine) {
    struct Fields {
        FMOD::DSP* fft = nullptr;
        FMOD::Channel* fftChannel = nullptr;
        std::vector<float> bassHistory;
        float previousBass = 0.f;
        unsigned int lastBeatMs = 0;
    };

    void layoutRemakeEnsureFFT() {
        auto* channel = this->getActiveMusicChannel(0);
        if (!channel) return;
        bool playing = false;
        if (channel->isPlaying(&playing) != FMOD_OK || !playing) return;
        if (m_fields->fftChannel == channel && m_fields->fft) return;

        if (m_fields->fft && m_fields->fftChannel)
            m_fields->fftChannel->removeDSP(m_fields->fft);
        m_fields->fftChannel = channel;

        if (!m_fields->fft) {
            if (!m_system || m_system->createDSPByType(FMOD_DSP_TYPE_FFT, &m_fields->fft) != FMOD_OK)
                return;
            if (!m_fields->fft) return;
            m_fields->fft->setParameterInt(FMOD_DSP_FFT_WINDOWSIZE, 1024);
            m_fields->fft->setParameterInt(FMOD_DSP_FFT_WINDOWTYPE, FMOD_DSP_FFT_WINDOW_HANNING);
        }
        if (channel->addDSP(FMOD_CHANNELCONTROL_DSP_TAIL, m_fields->fft) != FMOD_OK)
            m_fields->fftChannel = nullptr;
        m_fields->bassHistory.clear();
        m_fields->previousBass = 0.f;
        m_fields->lastBeatMs = 0;
    }

    bool layoutRemakeConsumeBeat(float& strength) {
        strength = 0.f;
        layoutRemakeEnsureFFT();
        if (!m_fields->fft || !m_fields->fftChannel) return false;

        void* raw = nullptr;
        unsigned int length = 0;
        if (m_fields->fft->getParameterData(FMOD_DSP_FFT_SPECTRUMDATA, &raw, &length, nullptr, 0) != FMOD_OK ||
            !raw || length < sizeof(FMOD_DSP_PARAMETER_FFT)) return false;

        auto* fft = reinterpret_cast<FMOD_DSP_PARAMETER_FFT*>(raw);
        if (!fft->spectrum[0] || fft->length < 8) return false;

        // Measure low-frequency energy (roughly kick/bass region).
        const float nyquist = 22050.f;
        const int first = std::clamp(static_cast<int>(45.f / nyquist * fft->length), 1, fft->length - 1);
        const int last = std::clamp(static_cast<int>(180.f / nyquist * fft->length), first + 1, fft->length);
        float energy = 0.f;
        for (int i = first; i < last; ++i)
            energy += std::abs(fft->spectrum[0][i]);
        energy /= static_cast<float>(std::max(1, last - first));

        auto& history = m_fields->bassHistory;
        float average = 0.f;
        for (float sample : history) average += sample;
        if (!history.empty()) average /= static_cast<float>(history.size());

        const bool onset = history.size() >= 12 &&
            energy > std::max(0.012f, average * 1.45f) &&
            energy > m_fields->previousBass * 1.12f;

        history.push_back(energy);
        if (history.size() > 36) history.erase(history.begin());
        m_fields->previousBass = energy;

        if (!onset) return false;
        const int channelID = this->getMusicChannelID(0);
        const unsigned int now = channelID >= 0 ? this->getMusicTimeMS(channelID) : 0;
        if (now < m_fields->lastBeatMs) {
            m_fields->lastBeatMs = now;
            m_fields->bassHistory.clear();
            return false;
        }
        if (now - m_fields->lastBeatMs < 180) return false;

        m_fields->lastBeatMs = now;
        strength = energy / std::max(0.001f, average);
        return true;
    }
};

class $modify(LayoutRemakeEditorUI, EditorUI) {
    enum class WorkMode { None, LayoutPlaytest, DecoratePlaytest };

    struct Fields {
        WorkMode m_workMode = WorkMode::None;
        std::vector<std::pair<int, CCPoint>> m_decorTargets;
        size_t m_decorIndex = 0;
        int m_generatedObjects = 0;
        int m_beatCount = 0;
        float m_startX = 0.f;
        float m_lastGeneratedX = 0.f;
        float m_endX = 0.f;
        bool m_playtestStarted = false;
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

    void finishWork(const std::string& text) {
        m_fields->m_workMode = WorkMode::None;
        m_fields->m_playtestStarted = false;
        this->unschedule(schedule_selector(LayoutRemakeEditorUI::updateWork));
        if (auto panel = this->getChildByID("layout-remake-panel"_spr)) panel->setVisible(true);
        showMessage("Layout Remake", text);
    }

    void failWork(const std::string& text) {
        m_fields->m_workMode = WorkMode::None;
        m_fields->m_playtestStarted = false;
        this->unschedule(schedule_selector(LayoutRemakeEditorUI::updateWork));
        if (auto panel = this->getChildByID("layout-remake-panel"_spr)) panel->setVisible(true);
        showMessage("Layout Remake", text);
    }

    float playerX() {
        auto layer = LevelEditorLayer::get();
        if (!layer || !layer->m_player1) return m_fields->m_startX;
        return layer->m_player1->getPositionX();
    }

    void beginAutomaticPlaytest(WorkMode mode) {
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
        m_fields->m_endX = m_fields->m_startX + kMaxGeneratedDistance;
        m_fields->m_playtestStarted = false;
        m_fields->m_beatCount = 0;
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
        beginAutomaticPlaytest(WorkMode::LayoutPlaytest);
    }

    void onDecoMode(CCObject*) {
        if (m_fields->m_workMode != WorkMode::None) return;
        auto layer = LevelEditorLayer::get();
        if (!layer || !layer->m_level) {
            showMessage("Layout Remake", "Open a level in the editor first.");
            return;
        }

        m_fields->m_decorTargets.clear();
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
            if (type == GameObjectType::Solid || type == GameObjectType::Slope) {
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
        beginAutomaticPlaytest(WorkMode::DecoratePlaytest);
    }

    void updateLayoutDuringPlaytest(LevelEditorLayer* layer) {
        const float x = playerX();
        auto* audio = static_cast<LayoutRemakeAudio*>(FMODAudioEngine::sharedEngine());
        float beatStrength = 0.f;

        // A new obstacle group is created only when the live audio spectrum detects
        // a transient beat. Its X position is based on the player's current progress,
        // so the distance between groups follows the actual rhythm of the song.
        if (audio && audio->layoutRemakeConsumeBeat(beatStrength)) {
            const float objectX = std::max(x + 300.f, m_fields->m_lastGeneratedX);
            const int pattern = m_fields->m_beatCount++ % 4;
            if (pattern == 0) {
                if (this->createObject(kSpikeID, {objectX, kGroundY}))
                    ++m_fields->m_generatedObjects;
                m_fields->m_lastGeneratedX = objectX + 90.f;
            } else if (pattern == 1) {
                if (this->createObject(kBlockID, {objectX, kGroundY + 30.f}))
                    ++m_fields->m_generatedObjects;
                m_fields->m_lastGeneratedX = objectX + 90.f;
            } else if (pattern == 2) {
                if (this->createObject(kSpikeID, {objectX, kGroundY}))
                    ++m_fields->m_generatedObjects;
                if (this->createObject(kSpikeID, {objectX + 45.f, kGroundY}))
                    ++m_fields->m_generatedObjects;
                m_fields->m_lastGeneratedX = objectX + 135.f;
            } else {
                const int id = beatStrength > 1.8f ? kBlockID : kSpikeID;
                const float y = id == kBlockID ? kGroundY + 30.f : kGroundY;
                if (this->createObject(id, {objectX, y}))
                    ++m_fields->m_generatedObjects;
                m_fields->m_lastGeneratedX = objectX + 90.f;
            }
        }

        if (x >= m_fields->m_endX - 120.f) {
            this->onStopPlaytest(nullptr);
            finishWork(fmt::format("Layout generated. {} objects placed.", m_fields->m_generatedObjects));
        }
    }

    void updateDecorationDuringPlaytest(LevelEditorLayer* layer) {
        const float x = playerX();
        const float inspectRange = x + 300.f;
        size_t made = 0;
        while (m_fields->m_decorIndex < m_fields->m_decorTargets.size() && made < 8) {
            auto const& target = m_fields->m_decorTargets[m_fields->m_decorIndex];
            if (target.second.x > inspectRange) break;
            const auto p = target.second;

            // Place the decorative pieces within the block footprint, not just around it.
            auto a = this->createObject(233, {p.x - 8.f, p.y});
            auto b = this->createObject(245, {p.x + 8.f, p.y});
            auto c = this->createObject(277, {p.x, p.y + 8.f});
            for (auto deco : {a, b, c}) {
                if (deco) {
                    deco->setScale(0.55f);
                    deco->setOpacity(210);
                    ++m_fields->m_generatedObjects;
                }
            }
            ++m_fields->m_decorIndex;
            ++made;
        }

        if (m_fields->m_decorIndex >= m_fields->m_decorTargets.size() &&
            (m_fields->m_decorTargets.empty() ||
             x >= m_fields->m_decorTargets.back().second.x - 120.f)) {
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

    }
};
