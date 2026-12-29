#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "platform/mediakeys/MediaKeys.h"
#include "support/FakeSystemControls.h"

#include <memory>
#include <thread>
#include <vector>

using namespace mediakeys;

namespace
{
struct KeysUnderTest
{
    juce::ScopedJuceInitialiser_GUI juceRuntime;
    std::shared_ptr<FakeDesktop> desktop = std::make_shared<FakeDesktop>();
    std::vector<Key> pressed;
    int unavailable = 0;
    MediaKeys keys{
        std::make_unique<FakeSystemControls>(desktop),
        [this](Press press) { pressed.push_back(press.key); }, [this] { ++unavailable; }};
};

const NowPlaying song{"Die zwei blauen Augen", "Gustav Mahler", 120.0, PlayState::paused, 5.0};
} // namespace

TEST_CASE("the desktop is told what changed, and only that", "[mediakeys]")
{
    KeysUnderTest fixture;
    CHECK(fixture.desktop->attached == 0);

    fixture.keys.show(song, false);
    CHECK(fixture.desktop->attached == 1);
    CHECK(fixture.desktop->title == "Die zwei blauen Augen");
    CHECK(fixture.desktop->composer == "Gustav Mahler");
    REQUIRE(fixture.desktop->playback.size() == 1);

    // Playing on moves the position, which the desktop counts by itself.
    auto now = song;
    now.positionSeconds = 6.0;
    fixture.keys.show(now, false);
    CHECK(fixture.desktop->playback.size() == 1);

    fixture.keys.show(now, true);
    REQUIRE(fixture.desktop->playback.size() == 2);
    CHECK(fixture.desktop->playback.back().seconds == Catch::Approx(6.0));

    now.status = PlayState::playing;
    fixture.keys.show(now, false);
    CHECK(fixture.desktop->playback.back().status == PlayState::playing);
    CHECK(fixture.desktop->scoresSent == 1);
    CHECK(fixture.desktop->attached == 1);
}

TEST_CASE("a button pressed on another thread arrives on the message thread", "[mediakeys]")
{
    KeysUnderTest fixture;
    fixture.keys.show(song, false);

    std::thread system(
        [&fixture]
        {
            fixture.desktop->handler({Key::toggle});
            fixture.desktop->handler({Key::next});
        });
    system.join();
    CHECK(fixture.pressed.empty());

    fixture.keys.handleUpdateNowIfNeeded();
    CHECK(fixture.pressed == std::vector<Key>{Key::toggle, Key::next});
}

TEST_CASE("a button still waiting when the application withdraws is forgotten", "[mediakeys]")
{
    KeysUnderTest fixture;
    fixture.keys.show(song, false);
    fixture.desktop->handler({Key::toggle});
    fixture.keys.withdraw();
    CHECK_FALSE(fixture.desktop->registered());

    fixture.keys.handleUpdateNowIfNeeded();
    CHECK(fixture.pressed.empty());
}

TEST_CASE("a system that cannot be reached is reported once and left alone", "[mediakeys]")
{
    KeysUnderTest fixture;
    SECTION("it refuses")
    {
        fixture.desktop->refuses = true;
    }
    SECTION("it is not there")
    {
        fixture.desktop->absent = true;
    }

    fixture.keys.show(song, false);
    fixture.keys.show(song, true);
    CHECK(fixture.unavailable == 1);
    CHECK_FALSE(fixture.desktop->registered());
    CHECK(fixture.desktop->attached <= 1);

    // Turned off and on again, it is tried again, and says nothing new.
    fixture.keys.withdraw();
    fixture.keys.show(song, false);
    CHECK(fixture.unavailable == 1);
}

TEST_CASE("the application leaves the desktop when it goes", "[mediakeys]")
{
    const auto desktop = std::make_shared<FakeDesktop>();
    {
        const juce::ScopedJuceInitialiser_GUI juceRuntime;
        MediaKeys keys(std::make_unique<FakeSystemControls>(desktop), [](Press) {}, [] {});
        keys.show(song, false);
        CHECK(desktop->registered());
    }
    CHECK_FALSE(desktop->registered());
}
