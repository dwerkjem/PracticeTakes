#pragma once

#include "SystemControls.h"

#include <juce_events/juce_events.h>

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace mediakeys
{
// What the desktop shows.
struct NowPlaying
{
    std::string title;
    std::string composer;
    double lengthSeconds = 0.0;
    PlayState status = PlayState::stopped;
    double positionSeconds = 0.0;
};

// The application as a media player: registered with the system from the first
// `show` until `withdraw`, passing on what changed and nothing else, and handing
// each button to the message thread (openspec/changes/media-keys).
class MediaKeys final : private juce::AsyncUpdater
{
  public:
    // `onPress` is called on the message thread. `onUnavailable` is called at
    // most once in this object's life, when the system cannot be reached.
    MediaKeys(
        std::unique_ptr<SystemControls> systemControls,
        std::function<void(Press)> onPress,
        std::function<void()> onUnavailable);
    ~MediaKeys() override;

    MediaKeys(const MediaKeys&) = delete;
    MediaKeys& operator=(const MediaKeys&) = delete;
    MediaKeys(MediaKeys&&) = delete;
    MediaKeys& operator=(MediaKeys&&) = delete;

    // Show this. The position is passed on when the status changes, or when
    // `jumped` says it moved other than by playing: the desktop counts on by
    // itself. After a failure nothing is tried again until a `withdraw`.
    void show(const NowPlaying& now, bool jumped);

    // Stop being a player. A button not yet handed over is forgotten.
    void withdraw();

    // Hand over the buttons waiting. The message loop does; a test calls it
    // directly.
    using juce::AsyncUpdater::handleUpdateNowIfNeeded;

  private:
    void handleAsyncUpdate() override;
    void received(Press press);
    void fail();

    // More buttons than anyone presses between two passes of the message loop:
    // a program flooding the session bus loses the rest.
    static constexpr std::size_t mostWaiting = 32;

    std::unique_ptr<SystemControls> system;
    std::function<void(Press)> pressed;
    std::function<void()> unavailable;

    // What the system was last told. Nothing while not registered.
    std::optional<NowPlaying> shown;
    bool failed = false;
    bool reported = false;

    std::mutex waitingMutex;
    std::vector<Press> waiting;
};
} // namespace mediakeys
