#include "MediaKeyFollower.h"

#include <algorithm>
#include <utility>

namespace
{
mediakeys::PlayState statusOf(transport::ClockState state)
{
    switch (state)
    {
    case transport::ClockState::playing:
        return mediakeys::PlayState::playing;
    case transport::ClockState::paused:
        return mediakeys::PlayState::paused;
    case transport::ClockState::stopped:
        break;
    }
    return mediakeys::PlayState::stopped;
}

// The desktop counts in seconds of the listener's day, so at half tempo a
// score is twice as long.
double asHeard(double scoreSeconds, int scalePercent)
{
    return std::max(0.0, scoreSeconds) * 100.0 / scalePercent;
}
} // namespace

MediaKeyFollower::MediaKeyFollower(
    transport::PracticeClock& practiceClock,
    const score::CurrentScore& scoreHolder,
    Shell shellActions)
    : clock(practiceClock), holder(scoreHolder), shell(std::move(shellActions))
{
    clock.addListener(this);
}

MediaKeyFollower::~MediaKeyFollower()
{
    clock.removeListener(this);
}

void MediaKeyFollower::start(std::unique_ptr<mediakeys::SystemControls> system)
{
    keys = std::make_unique<mediakeys::MediaKeys>(
        std::move(system), [this](mediakeys::Press press) { pressed(press); },
        [] {
            juce::Logger::writeToLog(
                "Media keys: the system's media controls could not be reached");
        });
    update();
}

void MediaKeyFollower::setEnabled(bool shouldRespond)
{
    enabled = shouldRespond;
    update();
}

void MediaKeyFollower::update()
{
    show(clock.position(), false);
}

void MediaKeyFollower::handleWaitingKeys()
{
    if (keys != nullptr)
    {
        keys->handleUpdateNowIfNeeded();
    }
}

void MediaKeyFollower::clockChanged(const transport::ClockUpdate& update)
{
    // The position stands still through a count-in, so the end of one is a jump
    // to the desktop, which has been counting on.
    const bool countInChanged =
        std::exchange(wasCountingIn, update.position.countingIn) != update.position.countingIn;
    show(
        update.position,
        update.seeks > 0 || update.wraps > 0 || update.reachedEnd || countInChanged);
}

void MediaKeyFollower::show(const transport::ClockPosition& position, bool jumped)
{
    if (keys == nullptr)
    {
        return;
    }

    const auto score = holder.score();
    if (!enabled || score == nullptr)
    {
        keys->withdraw();
        return;
    }
    if (score != seenScore)
    {
        readScore(score);
    }

    keys->show(
        {title, composer, asHeard(lengthSeconds, position.scalePercent), statusOf(position.state),
         position.countingIn ? 0.0 : asHeard(position.seconds, position.scalePercent)},
        jumped);
}

void MediaKeyFollower::readScore(const std::shared_ptr<const score::Score>& score)
{
    seenScore = score;
    const auto& metadata = score->metadata;
    title = !metadata.workTitle.empty() ? metadata.workTitle : metadata.movementTitle;
    if (title.empty() && shell.untitledName)
    {
        title = shell.untitledName();
    }
    composer = metadata.composer;
    lengthSeconds = score->tempoMap.tickToSeconds(score::totalLength(*score));
}

void MediaKeyFollower::pressed(mediakeys::Press press)
{
    const auto score = holder.score();
    const auto position = clock.position();
    mediakeys::ClockView view;
    if (score != nullptr)
    {
        view.hasScore = true;
        view.status = statusOf(position.state);
        view.countingIn = position.countingIn;
        view.bar = position.bar;
        view.beat = position.beat;
        view.barCount = static_cast<std::int64_t>(score::measureCount(*score));
        view.seconds = asHeard(position.seconds, position.scalePercent);
        view.lengthSeconds = asHeard(lengthSeconds, position.scalePercent);
    }

    const auto action = mediakeys::actionFor(press, view);
    using Kind = mediakeys::Action::Kind;
    switch (action.kind)
    {
    case Kind::none:
        break;
    case Kind::play:
        clock.play();
        break;
    case Kind::pause:
        clock.pause();
        break;
    case Kind::stop:
        clock.stop();
        break;
    case Kind::goToBar:
        clock.seekToBar(action.bar);
        break;
    case Kind::goToSeconds:
        clock.seek(score->tempoMap.secondsToTick(action.seconds * position.scalePercent / 100.0));
        break;
    case Kind::raise:
        if (shell.raise)
        {
            shell.raise();
        }
        break;
    case Kind::quit:
        if (shell.quit)
        {
            shell.quit();
        }
        break;
    }
}
