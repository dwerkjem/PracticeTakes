#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "platform/mediakeys/MediaKeyActions.h"

using namespace mediakeys;
using Kind = Action::Kind;

namespace
{
// Sixteen bars of a minute, at the start of the fifth.
ClockView at(PlayState status, std::int64_t bar = 4, int beat = 0)
{
    ClockView view;
    view.hasScore = true;
    view.status = status;
    view.bar = bar;
    view.beat = beat;
    view.barCount = 16;
    view.seconds = 15.0;
    view.lengthSeconds = 60.0;
    return view;
}
} // namespace

TEST_CASE("play, pause and play/pause do what the clock is not already doing", "[mediakeys]")
{
    for (const auto still : {PlayState::stopped, PlayState::paused})
    {
        CHECK(actionFor({Key::play}, at(still)).kind == Kind::play);
        CHECK(actionFor({Key::toggle}, at(still)).kind == Kind::play);
        CHECK(actionFor({Key::pause}, at(still)).kind == Kind::none);
    }
    CHECK(actionFor({Key::play}, at(PlayState::playing)).kind == Kind::none);
    CHECK(actionFor({Key::toggle}, at(PlayState::playing)).kind == Kind::pause);
    CHECK(actionFor({Key::pause}, at(PlayState::playing)).kind == Kind::pause);
    CHECK(actionFor({Key::stop}, at(PlayState::playing)).kind == Kind::stop);
}

TEST_CASE("next goes to the next bar, and nowhere from the last", "[mediakeys]")
{
    const auto next = actionFor({Key::next}, at(PlayState::playing));
    CHECK(next.kind == Kind::goToBar);
    CHECK(next.bar == 5);
    CHECK(actionFor({Key::next}, at(PlayState::playing, 15)).kind == Kind::none);
}

TEST_CASE("previous goes to this bar's start once a beat has gone, else back one", "[mediakeys]")
{
    CHECK(actionFor({Key::previous}, at(PlayState::playing, 4, 0)).bar == 3);
    CHECK(actionFor({Key::previous}, at(PlayState::playing, 4, 1)).bar == 4);
    CHECK(actionFor({Key::previous}, at(PlayState::playing, 0, 0)).bar == 0);
}

TEST_CASE("a count-in has no bar to move from", "[mediakeys]")
{
    auto countingIn = at(PlayState::playing, -1, 2);
    countingIn.countingIn = true;
    CHECK(actionFor({Key::next}, countingIn).kind == Kind::none);
    CHECK(actionFor({Key::previous}, countingIn).kind == Kind::none);
    CHECK(actionFor({Key::toggle}, countingIn).kind == Kind::pause);
}

TEST_CASE("the desktop's slider moves within the piece", "[mediakeys]")
{
    const auto clock = at(PlayState::paused);
    CHECK(actionFor({Key::seekTo, 30.0}, clock).seconds == Catch::Approx(30.0));
    CHECK(actionFor({Key::seekTo, 61.0}, clock).kind == Kind::none);
    CHECK(actionFor({Key::seekTo, -1.0}, clock).kind == Kind::none);
    CHECK(actionFor({Key::seekBy, -5.0}, clock).seconds == Catch::Approx(10.0));
    CHECK(actionFor({Key::seekBy, -50.0}, clock).seconds == Catch::Approx(0.0));
    CHECK(actionFor({Key::seekBy, 500.0}, clock).seconds == Catch::Approx(60.0));
}

TEST_CASE("with no score only the window and quitting answer", "[mediakeys]")
{
    for (const auto key :
         {Key::play, Key::pause, Key::toggle, Key::stop, Key::next, Key::previous, Key::seekTo,
          Key::seekBy})
    {
        CHECK(actionFor({key}, {}).kind == Kind::none);
    }
    CHECK(actionFor({Key::raise}, {}).kind == Kind::raise);
    CHECK(actionFor({Key::quit}, {}).kind == Kind::quit);
}
