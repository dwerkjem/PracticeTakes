#pragma once

#include "MediaKeyActions.h"

#include <functional>
#include <memory>
#include <string>

namespace mediakeys
{
// The operating system's media controls: MPRIS on Linux, and Windows' and
// macOS's own. An interface so that a test stands in for the system, and never
// takes the keys of the machine it runs on.
class SystemControls
{
  public:
    using Handler = std::function<void(Press)>;

    virtual ~SystemControls() = default;

    // Register as a player. `handler` is called from any thread, and not again
    // once `detach` returns. False when the system refuses.
    virtual bool attach(Handler handler) = 0;
    virtual void detach() = 0;

    // Both false when the system is no longer there to be told.
    virtual bool
    setScore(const std::string& title, const std::string& composer, double lengthSeconds) = 0;
    virtual bool setPlayback(PlayState status, double positionSeconds) = 0;
};

// The real one. `windowHandle` gives the main window's native handle at the
// moment of registering, which Windows asks for.
[[nodiscard]] std::unique_ptr<SystemControls>
makeSystemControls(std::string displayName, std::function<void*()> windowHandle);
} // namespace mediakeys
