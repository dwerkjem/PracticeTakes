#include "SystemControls.h"

#include "MediaKeysFfi.h"

#include <juce_core/juce_core.h>

#include <utility>

#if JUCE_LINUX || JUCE_BSD
#include <unistd.h>
#endif

namespace mediakeys
{
namespace
{
// Ends in the process's number, as MPRIS asks of a player that can run twice:
// a second instance is a second player rather than one refused its name.
std::string busName()
{
#if JUCE_LINUX || JUCE_BSD
    return "practicetakes.instance" + std::to_string(::getpid());
#else
    return "practicetakes";
#endif
}

class RustControls final : public SystemControls
{
  public:
    RustControls(std::string name, std::function<void*()> window)
        : displayName(std::move(name)), windowHandle(std::move(window))
    {
    }

    ~RustControls() override
    {
        RustControls::detach();
    }

    RustControls(const RustControls&) = delete;
    RustControls& operator=(const RustControls&) = delete;
    RustControls(RustControls&&) = delete;
    RustControls& operator=(RustControls&&) = delete;

    bool attach(Handler newHandler) override
    {
        detach();
        void* window = windowHandle ? windowHandle() : nullptr;
#if JUCE_WINDOWS
        if (window == nullptr)
        {
            return false;
        }
#endif
        handler = std::move(newHandler);
        keys = pt_media_keys_attach(
            busName().c_str(), displayName.c_str(), window, &RustControls::pressed, this);
        return keys != nullptr;
    }

    void detach() override
    {
        pt_media_keys_detach(std::exchange(keys, nullptr));
        handler = nullptr;
    }

    bool
    setScore(const std::string& title, const std::string& composer, double lengthSeconds) override
    {
        return pt_media_keys_set_score(keys, title.c_str(), composer.c_str(), lengthSeconds);
    }

    bool setPlayback(PlayState status, double positionSeconds) override
    {
        return pt_media_keys_set_playback(keys, static_cast<int>(status), positionSeconds);
    }

  private:
    static void pressed(void* context, int key, double seconds)
    {
        if (key >= 0 && key <= static_cast<int>(Key::quit))
        {
            static_cast<RustControls*>(context)->handler({static_cast<Key>(key), seconds});
        }
    }

    std::string displayName;
    std::function<void*()> windowHandle;
    Handler handler;
    PtMediaKeys* keys = nullptr;
};
} // namespace

std::unique_ptr<SystemControls>
makeSystemControls(std::string displayName, std::function<void*()> windowHandle)
{
    return std::make_unique<RustControls>(std::move(displayName), std::move(windowHandle));
}
} // namespace mediakeys
