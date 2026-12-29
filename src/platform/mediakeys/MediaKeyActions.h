#pragma once

#include <cstdint>

// What each system media button does, given where the clock is
// (openspec/changes/media-keys, design.md decisions 4 and 5). JUCE-free, and
// every rule about the buttons is here: the shell only carries out the answer.
namespace mediakeys
{
enum class Key : std::uint8_t
{
    play,
    pause,
    toggle,
    stop,
    next,
    previous,
    // The desktop's position slider: to a time, or by one.
    seekTo,
    seekBy,
    // The desktop asking for the window, or for the application to quit.
    raise,
    quit
};

struct Press
{
    Key key = Key::toggle;

    // For the two seeks, in the seconds the desktop was told: as heard, at the
    // clock's tempo scale.
    double seconds = 0.0;
};

// Not called Status, which X11's headers define as a macro.
enum class PlayState : std::uint8_t
{
    stopped,
    paused,
    playing
};

// The clock as the rules need it.
struct ClockView
{
    bool hasScore = false;
    PlayState status = PlayState::stopped;
    bool countingIn = false;

    // Zero-based, as the clock counts them.
    std::int64_t bar = 0;
    int beat = 0;
    std::int64_t barCount = 0;

    // As the desktop is told them.
    double seconds = 0.0;
    double lengthSeconds = 0.0;
};

struct Action
{
    enum class Kind : std::uint8_t
    {
        none,
        play,
        pause,
        stop,
        goToBar,
        goToSeconds,
        raise,
        quit
    };

    Kind kind = Kind::none;
    std::int64_t bar = 0;
    double seconds = 0.0;
};

[[nodiscard]] constexpr Action actionFor(const Press& press, const ClockView& clock) noexcept
{
    using Kind = Action::Kind;

    if (press.key == Key::raise)
    {
        return {Kind::raise};
    }
    if (press.key == Key::quit)
    {
        return {Kind::quit};
    }
    if (!clock.hasScore)
    {
        return {};
    }

    const bool playing = clock.status == PlayState::playing;
    switch (press.key)
    {
    // Play while playing is not a second start, which would count in again.
    case Key::play:
        return playing ? Action{} : Action{Kind::play};
    case Key::pause:
        return playing ? Action{Kind::pause} : Action{};
    case Key::toggle:
        return {playing ? Kind::pause : Kind::play};
    case Key::stop:
        return {Kind::stop};
    // A count-in is not in any bar yet, so there is none to move from. Nor is
    // there one after the last: next does not go back to its start.
    case Key::next:
        return clock.countingIn || clock.bar + 1 >= clock.barCount
                   ? Action{}
                   : Action{Kind::goToBar, clock.bar + 1};
    // Once a beat has gone by, the start of this bar; before that, the bar
    // before, so pressing twice steps back twice.
    case Key::previous:
        if (clock.countingIn)
        {
            return {};
        }
        return {Kind::goToBar, clock.beat > 0 || clock.bar <= 0 ? clock.bar : clock.bar - 1};
    // MPRIS: a position outside the piece is ignored.
    case Key::seekTo:
        return press.seconds >= 0.0 && press.seconds <= clock.lengthSeconds
                   ? Action{Kind::goToSeconds, 0, press.seconds}
                   : Action{};
    case Key::seekBy:
    {
        const double wanted = clock.seconds + press.seconds;
        const double from = wanted > 0.0 ? wanted : 0.0;
        return {Kind::goToSeconds, 0, from < clock.lengthSeconds ? from : clock.lengthSeconds};
    }
    case Key::raise:
    case Key::quit:
        break;
    }
    return {};
}
} // namespace mediakeys
