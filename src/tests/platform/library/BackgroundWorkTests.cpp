#include <catch2/catch_test_macros.hpp>

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

#include "platform/library/BackgroundWork.h"

TEST_CASE("each job runs off the message thread and finishes on it", "[library][background-work]")
{
    const juce::ScopedJuceInitialiser_GUI juceRunning;
    library::BackgroundWork work;
    const auto here = juce::Thread::getCurrentThreadId();
    std::vector<int> order;
    for (int job = 0; job < 3; ++job)
    {
        work.post(
            [&order, here, job]() -> library::BackgroundWork::Finish
            {
                const bool elsewhere = juce::Thread::getCurrentThreadId() != here;
                return [&order, here, job, elsewhere]
                {
                    CHECK(elsewhere);
                    CHECK(juce::Thread::getCurrentThreadId() == here);
                    order.push_back(job);
                };
            });
    }
    work.finishAll();
    CHECK(order == std::vector<int>{0, 1, 2});
}

TEST_CASE("finishing waits for a job that a finished one posted", "[library][background-work]")
{
    const juce::ScopedJuceInitialiser_GUI juceRunning;
    library::BackgroundWork work;
    bool second = false;
    work.post(
        [&]() -> library::BackgroundWork::Finish
        {
            return [&]
            {
                work.post(
                    [&second]() -> library::BackgroundWork::Finish
                    { return [&second] { second = true; }; });
            };
        });
    work.finishAll();
    CHECK(second);
}
