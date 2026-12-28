#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/MusicDownloadManager.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <fmod.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <thread>
#include <unordered_set>
#include <vector>

using namespace geode::prelude;

namespace {
constexpr float kStartX = 300.f;
constexpr float kGroundY = 105.f;
constexpr float kPixelsPerBeat = 60.f;
constexpr int kSpikeID = 8;
constexpr int kBlockID = 1;

// A small offline tempo analyzer. It decodes the selected level song with FMOD,
// measures 10 ms energy windows, and estimates the beat period by autocorrelation.
struct SongAnalysis {
    bool ok = false;
    std::string error;
    std::string songName;
    double bpm = 0.0;
    double firstBeatSeconds = 0.0;
    double durationSeconds = 0.0;
    int beatCount = 0;
};

float decodeSample(unsigned char const* p, FMOD_SOUND_FORMAT format) {
    switch (format) {
        case FMOD_SOUND_FORMAT_PCM8:
            return static_cast<float>(*reinterpret_cast<int8_t const*>(p)) / 128.f;
        case FMOD_SOUND_FORMAT_PCM16: {
            int16_t v;
            std::memcpy(&v, p, sizeof(v));
            return static_cast<float>(v) / 32768.f;
        }
        case FMOD_SOUND_FORMAT_PCM24: {
            int32_t v = static_cast<int32_t>(p[0]) |
                (static_cast<int32_t>(p[1]) << 8) |
                (static_cast<int32_t>(p[2]) << 16);
            if (v & 0x800000) v |= static_cast<int32_t>(0xff000000);
            return static_cast<float>(v) / 8388608.f;
        }
        case FMOD_SOUND_FORMAT_PCM32: {
            int32_t v;
            std::memcpy(&v, p, sizeof(v));
            return static_cast<float>(static_cast<double>(v) / 2147483648.0);
        }
        case FMOD_SOUND_FORMAT_PCMFLOAT: {
            float v;
            std::memcpy(&v, p, sizeof(v));
            return v;
        }
        default:
            return 0.f;
    }
}

SongAnalysis analyzeSong(std::filesystem::path const& path, std::string const& displayName,
                         std::atomic<float>& progress) {
    SongAnalysis result;
    result.songName = displayName;
    FMOD::System* system = nullptr;
    if (FMOD::System_Create(&system) != FMOD_OK || !system) {
        result.error = "Could not initialize the audio analyzer.";
        return result;
    }
    system->setOutput(FMOD_OUTPUTTYPE_NOSOUND_NRT);
    if (system->init(1, FMOD_INIT_NORMAL, nullptr) != FMOD_OK) {
        system->release();
        result.error = "Could not initialize the audio decoder.";
        return result;
    }

    auto cleanup = [&](FMOD::Sound* sound) {
        if (sound) sound->release();
        system->close();
        system->release();
    };

    FMOD::Sound* sound = nullptr;
    auto pathText = path.string();
    auto openResult = system->createSound(pathText.c_str(),
        FMOD_OPENONLY | FMOD_ACCURATETIME | FMOD_CREATESTREAM, nullptr, &sound);
    if (openResult != FMOD_OK || !sound) {
        cleanup(nullptr);
        result.error = "The selected song file could not be opened.";
        return result;
    }

    FMOD_SOUND_FORMAT format = FMOD_SOUND_FORMAT_NONE;
    int channels = 0, bits = 0;
    float sampleRate = 44100.f;
    unsigned int totalFrames = 0;
    sound->getFormat(nullptr, &format, &channels, &bits);
    sound->getDefaults(&sampleRate, nullptr);
    sound->getLength(&totalFrames, FMOD_TIMEUNIT_PCM);

    int bytesPerSample = bits / 8;
    if (channels <= 0 || totalFrames == 0 || bytesPerSample <= 0 ||
        (format != FMOD_SOUND_FORMAT_PCM8 && format != FMOD_SOUND_FORMAT_PCM16 &&
         format != FMOD_SOUND_FORMAT_PCM24 && format != FMOD_SOUND_FORMAT_PCM32 &&
         format != FMOD_SOUND_FORMAT_PCMFLOAT)) {
        cleanup(sound);
        result.error = "This song uses an audio format that cannot be analyzed.";
        return result;
    }

    const size_t frameBytes = static_cast<size_t>(bytesPerSample) * channels;
    std::vector<unsigned char> buffer(1u << 20);
    std::vector<unsigned char> carry;
    std::vector<float> mono;
    mono.reserve(totalFrames);
    while (true) {
        unsigned int readBytes = 0;
        FMOD_RESULT readResult = sound->readData(buffer.data(),
            static_cast<unsigned int>(buffer.size()), &readBytes);
        if (readBytes == 0) break;
        carry.insert(carry.end(), buffer.begin(), buffer.begin() + readBytes);
        size_t frames = carry.size() / frameBytes;
        for (size_t f = 0; f < frames; ++f) {
            float sum = 0.f;
            for (int c = 0; c < channels; ++c) {
                auto sample = carry.data() + f * frameBytes + c * bytesPerSample;
                sum += decodeSample(sample, format);
            }
            mono.push_back(sum / static_cast<float>(channels));
        }
        carry.erase(carry.begin(), carry.begin() + frames * frameBytes);
        progress.store(0.55f * std::min(1.f,
            static_cast<float>(mono.size()) / static_cast<float>(totalFrames)));
        if (readResult != FMOD_OK && readResult != FMOD_ERR_FILE_EOF) break;
    }
    cleanup(sound);

    if (mono.size() < static_cast<size_t>(sampleRate * 2.f)) {
        result.error = "The selected song is too short or could not be decoded.";
        return result;
    }

    constexpr int kWindowSamples = 441; // 10 ms at 44.1 kHz; adjusted below for actual rate
    const int windowSamples = std::max(1, static_cast<int>(std::lround(sampleRate * 0.01f)));
    (void)kWindowSamples;
    std::vector<float> energy;
    energy.reserve(mono.size() / windowSamples + 1);
    for (size_t start = 0; start < mono.size(); start += windowSamples) {
        size_t end = std::min(mono.size(), start + windowSamples);
        double sum = 0.0;
        for (size_t i = start; i < end; ++i) sum += mono[i] * mono[i];
        energy.push_back(static_cast<float>(std::sqrt(sum / static_cast<double>(end - start))));
    }
    result.durationSeconds = static_cast<double>(mono.size()) / sampleRate;
    mono.clear();
    mono.shrink_to_fit();

    if (energy.size() < 400) {
        result.error = "The selected song is too short to detect a reliable beat.";
        return result;
    }

    std::vector<float> onset(energy.size(), 0.f);
    float maxOnset = 0.f;
    for (size_t i = 1; i < energy.size(); ++i) {
        onset[i] = std::max(0.f, energy[i] - energy[i - 1]);
        maxOnset = std::max(maxOnset, onset[i]);
    }
    if (maxOnset < 1e-5f) {
        result.error = "No clear beats were detected in this song.";
        return result;
    }
    for (auto& v : onset) v /= maxOnset;
    progress.store(0.62f);

    // Search 60-200 BPM. A harmonic-weighted score helps avoid half/double tempo.
    const int minLag = 30;  // 200 BPM
    const int maxLag = 100; // 60 BPM
    auto correlation = [&](int lag) {
        if (lag < 1 || static_cast<size_t>(lag) >= onset.size()) return 0.0;
        double sum = 0.0, a = 0.0, b = 0.0;
        const size_t limit = onset.size() - static_cast<size_t>(lag);
        for (size_t i = static_cast<size_t>(lag); i < limit; i += 2) {
            double x = onset[i], y = onset[i - lag];
            sum += x * y;
            a += x * x;
            b += y * y;
        }
        return sum / (std::sqrt(a * b) + 1e-9);
    };

    int bestLag = 0;
    double bestScore = -1.0;
    for (int lag = minLag; lag <= maxLag; ++lag) {
        double score = correlation(lag) +
            0.45 * correlation(lag * 2) +
            0.20 * correlation(std::max(1, lag / 2));
        if (score > bestScore) {
            bestScore = score;
            bestLag = lag;
        }
    }
    if (bestLag == 0 || bestScore < 0.015) {
        result.error = "The song's beat could not be detected reliably.";
        return result;
    }

    result.bpm = 6000.0 / bestLag;
    // The first strong transient anchors the beat grid; ignore a tiny encoder lead-in.
    size_t first = 0;
    const size_t searchEnd = std::min(onset.size(), static_cast<size_t>(500));
    for (size_t i = 0; i < searchEnd; ++i) {
        if (onset[i] >= 0.22f) { first = i; break; }
    }
    result.firstBeatSeconds = static_cast<double>(first) * 0.01;
    const double beatSeconds = 60.0 / result.bpm;
    result.beatCount = std::clamp(
        static_cast<int>((result.durationSeconds - result.firstBeatSeconds) / beatSeconds),
        1, 6000);
    result.ok = true;
    progress.store(0.70f);
    return result;
}

std::filesystem::path selectedSongPath(int songID) {
    // Prefer the file currently selected/loaded by the game's music engine (covers local songs/NONGs).
    auto active = std::string(FMODAudioEngine::get()->getActiveMusic(0));
    std::error_code ec;
    if (!active.empty() && std::filesystem::exists(active, ec)) return active;

    if (songID >= 0) {
        auto downloaded = std::filesystem::path(
            std::string(MusicDownloadManager::sharedState()->pathForSong(songID)));
        ec.clear();
        if (!downloaded.empty() && std::filesystem::exists(downloaded, ec)) return downloaded;
    }
    return {};
}

void showMessage(const char* title, const std::string& message) {
    FLAlertLayer::create(title, message, "OK")->show();
}
}

class $modify(LayoutRemakeEditorUI, EditorUI) {
    enum class WorkMode { None, AnalyzeSong, GenerateLayout, InspectLayout, GenerateDecoration };

    struct Fields {
        CCLayerColor* m_progressPanel = nullptr;
        CCLayerColor* m_progressFill = nullptr;
        CCLabelBMFont* m_progressLabel = nullptr;
        std::atomic<float> m_analysisProgress{0.f};
        bool m_analysisDone = false;
        bool m_analysisFailed = false;
        std::string m_analysisError;
        SongAnalysis m_songAnalysis;
        WorkMode m_workMode = WorkMode::None;
        std::vector<CCPoint> m_decoAnchors;
        std::vector<std::pair<int, CCPoint>> m_decoObjects;
        size_t m_workIndex = 0;
        int m_generatedObjects = 0;
        float m_finishedSeconds = 0.f;
    };

    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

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
        if (m_fields->m_progressFill) m_fields->m_progressFill->setContentSize({300.f * value, 12.f});
    }

    void setProgressText(const std::string& text) {
        if (m_fields->m_progressLabel) m_fields->m_progressLabel->setString(text.c_str());
    }

    void finishWork(const std::string& text) {
        setProgress(1.f);
        setProgressText(text);
        m_fields->m_workMode = WorkMode::None;
        m_fields->m_finishedSeconds = 2.5f;
        if (auto panel = this->getChildByID("layout-remake-panel"_spr)) panel->setVisible(true);
    }

    void failWork(const std::string& text) {
        if (m_fields->m_progressPanel) m_fields->m_progressPanel->removeFromParent();
        m_fields->m_progressPanel = nullptr;
        m_fields->m_progressFill = nullptr;
        m_fields->m_progressLabel = nullptr;
        m_fields->m_workMode = WorkMode::None;
        this->unschedule(schedule_selector(LayoutRemakeEditorUI::updateWork));
        showMessage("Layout Remake", text);
        if (auto panel = this->getChildByID("layout-remake-panel"_spr)) panel->setVisible(true);
    }

    void onGenerateLayout(CCObject*) {
        if (m_fields->m_workMode != WorkMode::None) return;
        auto level = LevelEditorLayer::get();
        if (!level || !level->m_level) {
            showMessage("Layout Remake", "Open a level in the editor first.");
            return;
        }

        auto path = selectedSongPath(level->m_level->m_songID);
        if (path.empty()) {
            showMessage("Layout Remake", "The selected level song is not available as a local audio file. Download it or select a local song first.");
            return;
        }

        std::string songName = path.stem().string();
        if (level->m_level->m_songID == 0) songName = "Stereo Madness";
        m_fields->m_workMode = WorkMode::AnalyzeSong;
        m_fields->m_analysisProgress.store(0.f);
        m_fields->m_analysisDone = false;
        m_fields->m_analysisFailed = false;
        m_fields->m_analysisError.clear();
        showProgress("Analyzing the song...");
        if (auto panel = this->getChildByID("layout-remake-panel"_spr)) panel->setVisible(false);
        this->schedule(schedule_selector(LayoutRemakeEditorUI::updateWork), 0.03f);

        Ref<LayoutRemakeEditorUI> self(this);
        std::thread([self, path, songName] {
            auto analysis = analyzeSong(path, songName, self->m_fields->m_analysisProgress);
            queueInMainThread([self, analysis = std::move(analysis)]() mutable {
                self->m_fields->m_songAnalysis = std::move(analysis);
                self->m_fields->m_analysisFailed = !self->m_fields->m_songAnalysis.ok;
                self->m_fields->m_analysisError = self->m_fields->m_songAnalysis.error;
                self->m_fields->m_analysisDone = true;
            });
        }).detach();
    }

    void onGenerateDecorated(CCObject*) {
        if (m_fields->m_workMode != WorkMode::None) return;
        std::unordered_set<GameObject*> seen;
        std::vector<GameObject*> selected;
        if (m_selectedObject && seen.insert(m_selectedObject).second) selected.push_back(m_selectedObject);
        if (m_selectedObjects) {
            for (auto object : CCArrayExt<GameObject*>(m_selectedObjects)) {
                if (object && seen.insert(object).second) selected.push_back(object);
            }
        }
        if (selected.empty()) {
            showMessage("Layout Remake", "Select the layout objects you want to decorate first.");
            return;
        }

        m_fields->m_decoAnchors.clear();
        m_fields->m_decoObjects.clear();
        for (auto object : selected) m_fields->m_decoAnchors.push_back(object->getPosition());
        m_fields->m_workIndex = 0;
        m_fields->m_generatedObjects = 0;
        m_fields->m_workMode = WorkMode::InspectLayout;
        showProgress("Inspecting layout...");
        if (auto panel = this->getChildByID("layout-remake-panel"_spr)) panel->setVisible(false);
        this->schedule(schedule_selector(LayoutRemakeEditorUI::updateWork), 0.03f);
    }

    void updateWork(float dt) {
        if (m_fields->m_workMode == WorkMode::AnalyzeSong) {
            setProgress(m_fields->m_analysisProgress.load() * 0.70f);
            if (!m_fields->m_analysisDone) return;
            if (m_fields->m_analysisFailed) {
                failWork(m_fields->m_analysisError.empty() ? "Song analysis failed." : m_fields->m_analysisError);
                return;
            }
            m_fields->m_workMode = WorkMode::GenerateLayout;
            m_fields->m_workIndex = 0;
            m_fields->m_generatedObjects = 0;
            setProgressText(fmt::format("Song: {} — layout is generating", m_fields->m_songAnalysis.songName));
        }

        if (m_fields->m_workMode == WorkMode::GenerateLayout) {
            const int total = m_fields->m_songAnalysis.beatCount;
            const int batch = 6;
            for (int n = 0; n < batch && m_fields->m_workIndex < static_cast<size_t>(total); ++n, ++m_fields->m_workIndex) {
                int beat = static_cast<int>(m_fields->m_workIndex);
                int objectID = 0;
                float y = kGroundY;
                // A repeating gameplay rhythm: spikes on odd beats, blocks on selected offbeats.
                if (beat % 4 == 1 || beat % 4 == 3) objectID = kSpikeID;
                else if (beat % 8 == 6) { objectID = kBlockID; y += 30.f; }
                if (objectID) {
                    float x = kStartX + static_cast<float>(beat) * kPixelsPerBeat;
                    if (this->createObject(objectID, {x, y})) ++m_fields->m_generatedObjects;
                }
            }
            float p = total > 0 ? static_cast<float>(m_fields->m_workIndex) / total : 1.f;
            setProgress(0.70f + 0.30f * p);
            if (m_fields->m_workIndex >= static_cast<size_t>(total)) {
                finishWork(fmt::format("Layout generated. {} objects placed.", m_fields->m_generatedObjects));
            }
            return;
        }

        if (m_fields->m_workMode == WorkMode::InspectLayout) {
            size_t end = std::min(m_fields->m_decoAnchors.size(), m_fields->m_workIndex + 12);
            m_fields->m_workIndex = end;
            setProgress(0.50f * (m_fields->m_decoAnchors.empty() ? 1.f :
                static_cast<float>(m_fields->m_workIndex) / static_cast<float>(m_fields->m_decoAnchors.size())));
            if (m_fields->m_workIndex >= m_fields->m_decoAnchors.size()) {
                // Three non-gameplay decoration pieces are prepared for each selected layout object.
                for (auto const& p : m_fields->m_decoAnchors) {
                    m_fields->m_decoObjects.push_back({233, {p.x - 15.f, p.y + 15.f}});
                    m_fields->m_decoObjects.push_back({245, {p.x + 15.f, p.y + 15.f}});
                    m_fields->m_decoObjects.push_back({277, {p.x, p.y - 15.f}});
                }
                m_fields->m_workIndex = 0;
                m_fields->m_workMode = WorkMode::GenerateDecoration;
                setProgressText("Generating decoration...");
            }
            return;
        }

        if (m_fields->m_workMode == WorkMode::GenerateDecoration) {
            const size_t batch = 12;
            size_t end = std::min(m_fields->m_decoObjects.size(), m_fields->m_workIndex + batch);
            for (; m_fields->m_workIndex < end; ++m_fields->m_workIndex) {
                auto const& item = m_fields->m_decoObjects[m_fields->m_workIndex];
                if (auto deco = this->createObject(item.first, item.second)) {
                    deco->setScale(0.65f);
                    deco->setOpacity(190);
                    ++m_fields->m_generatedObjects;
                }
            }
            float p = m_fields->m_decoObjects.empty() ? 1.f :
                static_cast<float>(m_fields->m_workIndex) / static_cast<float>(m_fields->m_decoObjects.size());
            setProgress(0.50f + 0.50f * p);
            if (m_fields->m_workIndex >= m_fields->m_decoObjects.size()) {
                finishWork(fmt::format("Decoration generated. {} decoration objects placed.", m_fields->m_generatedObjects));
            }
            return;
        }

        if (m_fields->m_workMode == WorkMode::None && m_fields->m_finishedSeconds > 0.f) {
            m_fields->m_finishedSeconds -= dt;
            if (m_fields->m_finishedSeconds <= 0.f && m_fields->m_progressPanel) {
                m_fields->m_progressPanel->removeFromParent();
                m_fields->m_progressPanel = nullptr;
                m_fields->m_progressFill = nullptr;
                m_fields->m_progressLabel = nullptr;
            }
        }
    }
};
