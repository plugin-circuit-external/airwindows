/*
    Airwindows Consolidated's editor as ui.wasm.

    The original editor runs on the original's processor, which never processes audio here: its effects have names, texts and
    defaults, but no sound (CMakeLists.txt). The kit's bridge carries the parameters and states. The rest is the glue in this
    file, see sync.h: which effect is chosen, the settings and the favourites.

    The original reads both files when its editor is constructed. So it is created once the module has sent them.

    The exports at the end are called from webclap-ui.js.
*/

#include <emscripten.h>

#include <wclap_juce/editor.h>
#include <wclap_juce/editor_bridge.h>

#include "sync.h"

#include <cmrc/cmrc.hpp>

CMRC_DECLARE (awconsolidated_resources);

EM_JS (void, wclap_js_send, (const void* data, int size), {
    const host = Module["webclapHost"];
    if (host && host.send) host.send (HEAPU8.slice (data, data + size));
});

namespace
{
using namespace aw_sync;

struct App
{
    std::unique_ptr<juce::ScopedJuceInitialiser_GUI> juce;
    std::unique_ptr<AWConsolidatedAudioProcessor> processor;
    std::unique_ptr<juce::webclap::ProcessorBridge> bridge;
    std::unique_ptr<juce::AudioProcessorEditor> editor;

    wclap_juce::FileSync settings { getSettingsFolder() }, favorites { getFavoritesFolder() };
    bool filesReceived = false, userChangedFiles = false;

    uint32_t numResetsSeen = 0; // the processor's numResetsFromUI that the module knows, or that a state made obsolete
    uint32_t numChoices = 0;
    bool stateCrossed = false;  // a state came after the last choice was sent

    int lastWidth = 0, lastHeight = 0;
    double pixelRatio = 1.0, startTime = -1.0;
};

App* app = nullptr;

void sendToHost (const void* data, size_t size) { wclap_js_send (data, (int) size); }

void createEditor()
{
    app->editor.reset (app->processor->createEditorIfNeeded()); // reads the files
    app->editor->setTopLeftPosition (0, 0);
    app->lastWidth = app->editor->getWidth();
    app->lastHeight = app->editor->getHeight();
    juce::webclap::setDesktop (app->lastWidth, app->lastHeight, app->pixelRatio);

    app->editor->addToDesktop (0);
    app->editor->setVisible (true);
    app->bridge->sendResize (app->lastWidth, app->lastHeight);
}

/** Without the documentation the editor is narrower. */
void followSize()
{
    const auto width = app->editor->getWidth(), height = app->editor->getHeight();

    if (width != app->lastWidth || height != app->lastHeight)
    {
        app->lastWidth = width;
        app->lastHeight = height;
        app->bridge->sendResize (width, height);
    }
}

void sendFiles()
{
    app->processor->properties->saveIfNeeded(); // the original waits for three seconds
    const auto sender = [] (uint8_t type)
    {
        return [type] (const std::vector<uint8_t>& frame)
        {
            app->userChangedFiles = true;
            app->bridge->sendPluginFrame (type, frame.data(), frame.size());
        };
    };
    app->settings.sendChanges (sender (kSettings), 1 << 20);
    app->favorites.sendChanges (sender (kFavorites), 1 << 20);
}

/** Before the bridge sends the new effect's values, kChosen follows them. True if the user has chosen an effect, also if it is
    the same again: that clears its memory. */
bool sendEffect()
{
    if (const auto now = app->processor->numResetsFromUI; std::exchange (app->numResetsSeen, now) != now)
    {
        app->stateCrossed = false;
        const auto frame = write ({ ++app->numChoices, getEffect (*app->processor) });
        app->bridge->sendPluginFrame (kEffect, frame.data(), frame.size());
        return true;
    }

    return false;
}

void receiveFrame (juce::uint8 type, const juce::uint8* payload, size_t size)
{
    if (type == kSettings || type == kFavorites)
    {
        if (app->userChangedFiles)
            return;
        (type == kSettings ? app->settings : app->favorites).receive (payload, size);
        if (type == kSettings)
            app->processor->properties->reload();
    }
    else if (type == kReady)
    {
        // It may come late, when the host starts the module
        if (! std::exchange (app->filesReceived, true) && app->editor != nullptr && ! app->userChangedFiles)
        {
            app->processor->editorBeingDeleted (app->editor.get()); // as a plugin wrapper does
            app->editor.reset();
            createEditor();
        }
    }
    else if (type == kState)
    {
        juce::webclap::protocol::Writer state (juce::webclap::protocol::state);
        state.put (payload, size);
        app->bridge->receive (state.bytes.data(), state.bytes.size());
    }
    else if (Choice choice; type == kEffectIs && read (payload, size, choice))
    {
        if (choice.count == app->numChoices && (app->stateCrossed || choice.name != getEffect (*app->processor)))
            app->bridge->sendPluginFrame (kResync, nullptr, 0);
    }
}
} // namespace

extern "C"
{
EMSCRIPTEN_KEEPALIVE void wclap_ui_set_screen (int width, int height)
{
    juce::webclap::setScreenSize (width, height);
}

EMSCRIPTEN_KEEPALIVE int wclap_ui_init (double pixelRatio)
{
    if (app != nullptr)
        return 1;

    app = new App();
    app->pixelRatio = pixelRatio;

    // For what the original draws in the system's font
    const auto font = cmrc::awconsolidated_resources::get_filesystem().open ("res/PlusJakartaSans-Medium.ttf");
    juce::webclap::registerFont (font.begin(), font.size(), true);
    juce::webclap::setDesktop (16, 16, pixelRatio);

    app->juce = std::make_unique<juce::ScopedJuceInitialiser_GUI>();
    app->processor = std::make_unique<AWConsolidatedAudioProcessor>();
    app->bridge = std::make_unique<juce::webclap::ProcessorBridge> (*app->processor, sendToHost);
    app->bridge->onPluginFrame = receiveFrame;
    app->bridge->onRemoteState = []
    {
        app->numResetsSeen = app->processor->numResetsFromUI;
        app->stateCrossed = true;
    };
    app->bridge->sendHello();
    return 1;
}

/** Returns the number of dirty rectangles to copy to the canvas. */
EMSCRIPTEN_KEEPALIVE int wclap_ui_frame (double timeMs)
{
    if (app == nullptr)
        return 0;

    if (app->startTime < 0)
        app->startTime = timeMs;

    // Without an answer from the module after a second, it shows the defaults
    if (app->editor == nullptr
        && ((app->filesReceived && app->bridge->getSnapshotsReceived() > 0) || timeMs - app->startTime > 1000.0))
        createEditor();

    const auto changed = juce::webclap::tick (timeMs);

    auto chosen = false;

    if (app->editor != nullptr)
    {
        followSize();
        sendFiles();
        chosen = sendEffect();
    }

    app->bridge->flush();

    if (chosen)
        app->bridge->sendPluginFrame (kChosen, nullptr, 0);

    return changed ? (int) juce::webclap::getDirtyRects().size() : 0;
}

EMSCRIPTEN_KEEPALIVE void wclap_ui_set_desktop (int width, int height, double pixelRatio)
{
    if (app != nullptr)
        app->pixelRatio = pixelRatio;

    juce::webclap::setDesktop (width, height, pixelRatio);
}

EMSCRIPTEN_KEEPALIVE const uint8_t* wclap_ui_framebuffer() { return juce::webclap::getFramebuffer(); }
EMSCRIPTEN_KEEPALIVE int wclap_ui_framebuffer_width()      { return juce::webclap::getFramebufferWidth(); }
EMSCRIPTEN_KEEPALIVE int wclap_ui_framebuffer_height()     { return juce::webclap::getFramebufferHeight(); }

/** x, y, width, height per rectangle, physical pixels. */
EMSCRIPTEN_KEEPALIVE const int* wclap_ui_dirty_rects()
{
    return reinterpret_cast<const int*> (juce::webclap::getDirtyRects().data());
}

EMSCRIPTEN_KEEPALIVE void wclap_ui_mouse (int type, float x, float y, int buttons, int modifiers)
{
    juce::webclap::mouse ((juce::webclap::MouseEventType) type, x, y, buttons, modifiers);
}

EMSCRIPTEN_KEEPALIVE int wclap_ui_wheel (float x, float y, float deltaX, float deltaY, int isSmooth, int modifiers)
{
    return juce::webclap::wheel (x, y, deltaX, deltaY, isSmooth != 0, modifiers) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE int wclap_ui_key (int isDown, int keyCode, int textCharacter, int modifiers)
{
    return juce::webclap::key (isDown != 0, keyCode, (juce::juce_wchar) textCharacter, modifiers) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void wclap_ui_focus (int hasFocus) { juce::webclap::focus (hasFocus != 0); }

EMSCRIPTEN_KEEPALIVE void wclap_ui_clipboard (const char* utf8)
{
    juce::webclap::setClipboardText (juce::String::fromUTF8 (utf8));
}

/** A protocol frame from the DSP side (relayed by the host). */
EMSCRIPTEN_KEEPALIVE void wclap_ui_receive (const uint8_t* data, int size)
{
    if (app != nullptr)
        app->bridge->receive (data, (size_t) size);
}

/** Parameter list as JSON, for test hosts that have no DSP module to ask. Not part of the protocol. */
EMSCRIPTEN_KEEPALIVE const char* wclap_ui_describe()
{
    static std::string json;

    if (app == nullptr)
        return "[]";

    juce::Array<juce::var> list;

    for (auto* parameter : app->processor->getParameters())
    {
        auto* object = new juce::DynamicObject();
        object->setProperty ("id", (juce::int64) juce::webclap::ProcessorBridge::clapIdFor (*parameter));
        object->setProperty ("name", parameter->getName (64));
        object->setProperty ("value", parameter->getValue());
        object->setProperty ("text", parameter->getCurrentValueAsText());
        list.add (juce::var (object));
    }

    json = juce::JSON::toString (juce::var (list), true).toStdString();
    return json.c_str();
}

/** Display text for a normalised value, for the same test hosts. */
EMSCRIPTEN_KEEPALIVE const char* wclap_ui_value_text (uint32_t clapId, double value)
{
    static std::string text;

    if (app == nullptr)
        return "";

    if (auto* parameter = app->bridge->findParameter (clapId))
        text = parameter->getText ((float) value, 32).toStdString();
    else
        text.clear();

    return text.c_str();
}
}
