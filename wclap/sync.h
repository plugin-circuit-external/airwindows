/*
    What the editor (ui.wasm) and the engine (module.wasm) exchange beside parameters and states. Both hold a complete
    AWConsolidatedAudioProcessor, but the editor's never plays.

        settings    both           the original's settings file, see wclap_juce/file_sync.h. To the module when the user has changed
                                   it, back when a page opens
        favorites   both           the same for the file of the favourites
        ready       module -> UI   empty, when a page opens, after the files
        effect      UI -> module   u32 count, name: the user has chosen an effect. Both sides then set its defaults themselves
        chosen      UI -> module   empty, after the values that belong to the choice
        effectIs    module -> UI   u32 count, name: the answer to that, the effect the module has after choice number `count`
        resync      UI -> module   empty, if that isn't the effect the page shows, or a state came since the choice: a state loaded by
                                   the host crossed it or its values. Only the answer to a choice leads to this, so it can't repeat itself
        state       module -> UI   the state, in answer to resync

    Everything here runs on the main thread.
*/

#pragma once

#include "AWConsolidatedProcessor.h"

#include <wclap_juce/file_sync.h>
#include <wclap_juce/protocol.h>

#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace aw_sync
{
enum Frame : uint8_t
{
    kSettings = juce::webclap::protocol::firstPluginType,
    kFavorites,
    kReady,
    kEffect,
    kEffectIs,
    kResync,
    kState,
    kChosen
};

struct Choice
{
    uint32_t count = 0;
    std::string name;
};

inline std::vector<uint8_t> write (const Choice& choice)
{
    std::vector<uint8_t> frame (sizeof (uint32_t) + choice.name.size());
    std::memcpy (frame.data(), &choice.count, sizeof (uint32_t));
    std::memcpy (frame.data() + sizeof (uint32_t), choice.name.data(), choice.name.size());
    return frame;
}

/** False if the frame is damaged or the effect unknown. */
inline bool read (const void* data, size_t size, Choice& choice)
{
    if (size < sizeof (uint32_t))
        return false;
    std::memcpy (&choice.count, data, sizeof (uint32_t));
    choice.name.assign (static_cast<const char*> (data) + sizeof (uint32_t), size - sizeof (uint32_t));
    return AirwinRegistry::nameToIndex.count (choice.name) > 0;
}

inline const std::string& getEffect (const AWConsolidatedAudioProcessor& p)
{
    return AirwinRegistry::registry[(size_t) p.curentProcessorIndex.load()].name;
}

/** The original's: the constructor of the processor, and getFavoritesFile() of the editor. */
inline juce::File getSettingsFolder()
{
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AirwindowsConsolidated");
}

inline juce::File getFavoritesFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Airwindows");
}
} // namespace aw_sync
