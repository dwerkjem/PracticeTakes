#pragma once

#include "platform/mediakeys/SystemControls.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

// The desktop's media controls, as a test sees them: what they were told, and a
// way to press their buttons. Shared, because the code under test owns the
// controls themselves.
struct FakeDesktop
{
    bool refuses = false;
    // Attaching succeeds and everything after it fails, as when Linux has no
    // session bus.
    bool absent = false;

    int attached = 0;
    int detached = 0;
    std::string title;
    std::string composer;
    double lengthSeconds = 0.0;
    int scoresSent = 0;

    struct Playback
    {
        mediakeys::PlayState status;
        double seconds;
    };
    std::vector<Playback> playback;

    mediakeys::SystemControls::Handler handler;

    [[nodiscard]] bool registered() const
    {
        return attached > detached;
    }
};

class FakeSystemControls final : public mediakeys::SystemControls
{
  public:
    explicit FakeSystemControls(std::shared_ptr<FakeDesktop> shared) : desktop(std::move(shared)) {}

    bool attach(Handler handler) override
    {
        if (desktop->refuses)
        {
            return false;
        }
        ++desktop->attached;
        desktop->handler = std::move(handler);
        return true;
    }

    void detach() override
    {
        ++desktop->detached;
        desktop->handler = nullptr;
    }

    bool
    setScore(const std::string& title, const std::string& composer, double lengthSeconds) override
    {
        desktop->title = title;
        desktop->composer = composer;
        desktop->lengthSeconds = lengthSeconds;
        ++desktop->scoresSent;
        return !desktop->absent;
    }

    bool setPlayback(mediakeys::PlayState status, double positionSeconds) override
    {
        desktop->playback.push_back({status, positionSeconds});
        return !desktop->absent;
    }

  private:
    std::shared_ptr<FakeDesktop> desktop;
};
