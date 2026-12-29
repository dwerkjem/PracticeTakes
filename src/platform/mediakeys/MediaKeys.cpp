#include "MediaKeys.h"

#include <utility>

namespace mediakeys
{
MediaKeys::MediaKeys(
    std::unique_ptr<SystemControls> systemControls,
    std::function<void(Press)> onPress,
    std::function<void()> onUnavailable)
    : system(std::move(systemControls)), pressed(std::move(onPress)),
      unavailable(std::move(onUnavailable))
{
}

MediaKeys::~MediaKeys()
{
    withdraw();
}

void MediaKeys::show(const NowPlaying& now, bool jumped)
{
    if (failed)
    {
        return;
    }

    const bool registering = !shown.has_value();
    if (registering && !system->attach([this](Press press) { received(press); }))
    {
        fail();
        return;
    }

    const bool scoreChanged =
        registering || now.title != shown->title || now.composer != shown->composer ||
        now.lengthSeconds != shown->lengthSeconds;
    const bool playbackChanged = scoreChanged || jumped || now.status != shown->status;
    shown = now;
    if ((scoreChanged && !system->setScore(now.title, now.composer, now.lengthSeconds)) ||
        (playbackChanged && !system->setPlayback(now.status, now.positionSeconds)))
    {
        fail();
    }
}

void MediaKeys::withdraw()
{
    failed = false;
    if (std::exchange(shown, std::nullopt).has_value())
    {
        system->detach();
    }
    cancelPendingUpdate();
    const std::lock_guard lock(waitingMutex);
    waiting.clear();
}

void MediaKeys::fail()
{
    withdraw();
    failed = true;
    if (!std::exchange(reported, true) && unavailable)
    {
        unavailable();
    }
}

void MediaKeys::received(Press press)
{
    {
        const std::lock_guard lock(waitingMutex);
        if (waiting.size() >= mostWaiting)
        {
            return;
        }
        waiting.push_back(press);
    }
    triggerAsyncUpdate();
}

void MediaKeys::handleAsyncUpdate()
{
    std::vector<Press> toHandle;
    {
        const std::lock_guard lock(waitingMutex);
        toHandle.swap(waiting);
    }
    for (const Press& press : toHandle)
    {
        pressed(press);
    }
}
} // namespace mediakeys
