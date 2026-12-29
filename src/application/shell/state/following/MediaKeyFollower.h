#pragma once

#include "../../../../platform/mediakeys/MediaKeys.h"
#include "../../../../platform/score/CurrentScore.h"
#include "../../../../platform/transport/PracticeClock.h"

#include <functional>
#include <memory>
#include <string>

// Joins the system's media buttons to the practice clock
// (openspec/changes/media-keys): a button does what the control strip's does,
// and the desktop is shown the open score and where the clock is. A player only
// while a score is open and the reader's setting is on. The shell declares it
// after the clock and the score, so it leaves the system before either goes.
class MediaKeyFollower final : private transport::ClockListener
{
  public:
    struct Shell
    {
        // What to call a score that names itself nowhere: its file.
        std::function<std::string()> untitledName;
        std::function<void()> raise;
        std::function<void()> quit;
    };

    MediaKeyFollower(
        transport::PracticeClock& practiceClock,
        const score::CurrentScore& scoreHolder,
        Shell shellActions);
    ~MediaKeyFollower() override;

    MediaKeyFollower(const MediaKeyFollower&) = delete;
    MediaKeyFollower& operator=(const MediaKeyFollower&) = delete;
    MediaKeyFollower(MediaKeyFollower&&) = delete;
    MediaKeyFollower& operator=(MediaKeyFollower&&) = delete;

    // Begin, with the main window on screen. Until this is called nothing is
    // registered, whatever the setting says: a capture instance never calls it,
    // so it cannot take the keys from the application someone is using.
    void start(std::unique_ptr<mediakeys::SystemControls> system);

    // Settings -> Practice -> Respond to media keys.
    void setEnabled(bool shouldRespond);
    [[nodiscard]] bool isEnabled() const noexcept
    {
        return enabled;
    }

    // At once, for what the clock does not announce: another score opening.
    void update();

    // Act on the buttons waiting. The message loop does; a test calls it
    // directly.
    void handleWaitingKeys();

  private:
    void clockChanged(const transport::ClockUpdate& update) override;
    void show(const transport::ClockPosition& position, bool jumped);
    void pressed(mediakeys::Press press);
    void readScore(const std::shared_ptr<const score::Score>& score);

    transport::PracticeClock& clock;
    const score::CurrentScore& holder;
    Shell shell;
    std::unique_ptr<mediakeys::MediaKeys> keys;
    bool enabled = true;

    // Read once per score rather than on each of the clock's sixty
    // notifications a second.
    std::shared_ptr<const score::Score> seenScore;
    std::string title;
    std::string composer;
    double lengthSeconds = 0.0;
    bool wasCountingIn = false;
};
