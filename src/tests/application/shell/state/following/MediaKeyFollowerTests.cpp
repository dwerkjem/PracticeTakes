#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "application/shell/state/following/MediaKeyFollower.h"
#include "support/FakeSystemControls.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

using Catch::Approx;
using mediakeys::Key;
using mediakeys::PlayState;
using transport::ClockState;
using transport::Tick;

namespace
{
// Sixteen bars of four at 120: two seconds a bar.
std::shared_ptr<score::Score> scoreCalled(const std::string& title, const std::string& composer)
{
    auto result = std::make_shared<score::Score>();
    result->metadata.workTitle = title;
    result->metadata.composer = composer;
    result->tempoMap = score::TempoMap::build({{0, 120.0}});
    const score::TimeSignature time{4, 4};
    score::Part part;
    Tick start = 0;
    for (int index = 0; index < 16; ++index)
    {
        score::Measure measure;
        measure.index = static_cast<std::size_t>(index);
        measure.start = start;
        if (index == 0)
        {
            measure.attributes.time = time;
        }
        measure.nominalDuration = score::nominalTicks(time);
        start += measure.nominalDuration;
        part.measures.push_back(std::move(measure));
    }
    result->parts.push_back(std::move(part));
    return result;
}

struct FollowerUnderTest
{
    juce::ScopedJuceInitialiser_GUI juceRuntime;
    score::CurrentScore currentScore;
    transport::PracticeClock clock{[](RealtimeRenderer*) {}, currentScore};
    std::shared_ptr<FakeDesktop> desktop = std::make_shared<FakeDesktop>();
    int raised = 0;
    int quits = 0;
    MediaKeyFollower follower{
        clock,
        currentScore,
        {[] { return std::string("untitled-file"); }, [this] { ++raised; }, [this] { ++quits; }}};

    FollowerUnderTest()
    {
        clock.setCountInBars(0);
    }

    void open(std::shared_ptr<score::Score> score)
    {
        currentScore.publish(std::move(score));
        settle();
        follower.update();
    }

    // The clock's commands reach it in a block, and its listeners in a poll.
    void settle(int blocks = 2)
    {
        for (int index = 0; index < blocks; ++index)
        {
            clock.poll();
            std::vector<float> samples(512, 0.0f);
            std::array<float*, 1> channels{samples.data()};
            RenderBlock render;
            render.outputs = channels.data();
            render.outputChannels = 1;
            render.frames = 512;
            render.sampleRate = 44100.0;
            clock.renderer().render(render);
        }
        clock.poll();
    }

    void press(Key key, double seconds = 0.0)
    {
        REQUIRE(desktop->handler);
        desktop->handler({key, seconds});
        follower.handleWaitingKeys();
        settle();
    }

    void start()
    {
        follower.start(std::make_unique<FakeSystemControls>(desktop));
    }
};
} // namespace

TEST_CASE("the application is a player only with a score open and the setting on", "[mediakeys]")
{
    FollowerUnderTest fixture;
    fixture.start();
    CHECK_FALSE(fixture.desktop->registered());

    fixture.open(scoreCalled("Lied", "Mahler"));
    CHECK(fixture.desktop->registered());

    fixture.follower.setEnabled(false);
    CHECK_FALSE(fixture.desktop->registered());
    fixture.follower.setEnabled(true);
    CHECK(fixture.desktop->registered());
}

TEST_CASE("an instance that never starts it registers nothing", "[mediakeys]")
{
    FollowerUnderTest fixture;
    fixture.open(scoreCalled("Lied", "Mahler"));
    fixture.follower.setEnabled(true);
    CHECK(fixture.desktop->attached == 0);
}

TEST_CASE("the desktop shows the open score, and the next one", "[mediakeys]")
{
    FollowerUnderTest fixture;
    fixture.start();
    fixture.open(scoreCalled("Lied", "Mahler"));
    CHECK(fixture.desktop->title == "Lied");
    CHECK(fixture.desktop->composer == "Mahler");
    CHECK(fixture.desktop->lengthSeconds == Approx(32.0));

    fixture.open(scoreCalled("", ""));
    CHECK(fixture.desktop->title == "untitled-file");
    CHECK(fixture.desktop->composer.empty());
}

TEST_CASE("the buttons play, pause and stop the clock", "[mediakeys]")
{
    FollowerUnderTest fixture;
    fixture.start();
    fixture.open(scoreCalled("Lied", "Mahler"));

    fixture.press(Key::toggle);
    CHECK(fixture.clock.position().state == ClockState::playing);
    CHECK(fixture.desktop->playback.back().status == PlayState::playing);
    fixture.press(Key::toggle);
    CHECK(fixture.clock.position().state == ClockState::paused);
    CHECK(fixture.desktop->playback.back().status == PlayState::paused);
    fixture.press(Key::stop);
    CHECK(fixture.clock.position().state == ClockState::stopped);
    CHECK(fixture.desktop->playback.back().status == PlayState::stopped);
}

TEST_CASE("next and previous move the clock a bar, except during a take", "[mediakeys]")
{
    FollowerUnderTest fixture;
    fixture.start();
    fixture.open(scoreCalled("Lied", "Mahler"));

    fixture.press(Key::next);
    fixture.press(Key::next);
    CHECK(fixture.clock.position().bar == 2);
    CHECK(fixture.desktop->playback.back().seconds == Approx(4.0));
    fixture.press(Key::previous);
    CHECK(fixture.clock.position().bar == 1);

    fixture.clock.lock();
    fixture.press(Key::next);
    CHECK(fixture.clock.position().bar == 1);
}

TEST_CASE("at half tempo the desktop is told twice the time", "[mediakeys]")
{
    FollowerUnderTest fixture;
    fixture.start();
    fixture.open(scoreCalled("Lied", "Mahler"));
    fixture.clock.setScalePercent(50);
    fixture.settle();
    CHECK(fixture.desktop->lengthSeconds == Approx(64.0));

    // Sixteen of its seconds are eight of the score's: the fifth bar.
    fixture.press(Key::seekTo, 16.0);
    CHECK(fixture.clock.position().bar == 4);
}

TEST_CASE("the desktop can ask for the window and for the application to quit", "[mediakeys]")
{
    FollowerUnderTest fixture;
    fixture.start();
    fixture.open(scoreCalled("Lied", "Mahler"));
    fixture.press(Key::raise);
    fixture.press(Key::quit);
    CHECK(fixture.raised == 1);
    CHECK(fixture.quits == 1);
}
