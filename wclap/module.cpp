/*
    Airwindows Consolidated as module.wasm: the original's processor, wrapped by the kit's plugin.cpp. AWCONSOLIDATED_HEADLESS
    leaves out the editor, which is ui.wasm (editor.cpp). sync.h lists what the two exchange beside parameters and states.
*/

#include "sync.h"

#include <wclap_juce/plugin.h>

#include <utility>

namespace
{
using namespace aw_sync;

/** Runs on the main thread, while the audio thread may be processing. */
struct Page final : wclap_juce::PageExtension
{
    void receive (juce::AudioProcessor& p, std::uint8_t type, const void* payload, std::size_t size) override
    {
        if (type == kSettings)
        {
            settings.receive (payload, size);
        }
        else if (type == kFavorites)
        {
            favorites.receive (payload, size);
        }
        else if (type == kResync)
        {
            stateWanted = true;
        }
        else if (Choice choice; type == kEffect && read (payload, size, choice))
        {
            auto& processor = static_cast<AWConsolidatedAudioProcessor&> (p);
            processor.pushResetTypeFromUI (AirwinRegistry::nameToIndex.at (choice.name));
            lastChoice = choice.count;
            pageEditedState = true;
        }
        else if (type == kChosen)
        {
            answerWanted = true;
        }
    }

    void opened() override
    {
        settings.forget();
        favorites.forget();
        justOpened = true;
        answerWanted = stateWanted = false;
    }

    void update (juce::AudioProcessor& p, const Sender& send) override
    {
        if (justOpened)
        {
            if (! settings.sendChanges ([&] (const auto& frame) { send (kSettings, frame.data(), frame.size()); }, 1 << 20)
                || ! favorites.sendChanges ([&] (const auto& frame) { send (kFavorites, frame.data(), frame.size()); }, 1 << 20))
                return;
            send (kReady, nullptr, 0);
            justOpened = false;
        }

        if (std::exchange (answerWanted, false))
        {
            const auto frame = write ({ lastChoice, getEffect (static_cast<AWConsolidatedAudioProcessor&> (p)) });
            send (kEffectIs, frame.data(), frame.size());
        }

        if (std::exchange (stateWanted, false))
        {
            juce::MemoryBlock state;
            p.getStateInformation (state);
            send (kState, state.getData(), state.getSize());
        }
    }

private:
    wclap_juce::FileSync settings { getSettingsFolder() }, favorites { getFavoritesFolder() };
    std::uint32_t lastChoice = 0;
    bool justOpened = false, answerWanted = false, stateWanted = false;
};
} // namespace

std::unique_ptr<wclap_juce::PageExtension> wclap_juce::createPageExtension() { return std::make_unique<Page>(); }

const wclap_juce::PluginInfo& wclap_juce::getPluginInfo()
{
    static const char* const features[] = { "audio-effect", "filter", "phaser", "rotary speaker", "equalizer", "granular",
        "frequency-shifter", "distortion", "flanger", "chorus", "delay", "reverb", "multi-effects", "stereo",
        "free and open source", nullptr };

    static const PluginInfo info {
        "com.airwindows.consolidated",
        JucePlugin_Name,
        JucePlugin_Manufacturer,
        "https://airwindows.com/",
        JucePlugin_VersionString,
        "All the Airwindows effects in one plugin",
        features,
        "/ui/index.html",
        600,
        600
    };

    return info;
}
