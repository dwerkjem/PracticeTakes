#include <catch2/catch_test_macros.hpp>

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdlib>
#include <memory>
#include <string>
#include <thread>

#include "PracticeTakesSamples.h"
#include "application/shell/ui/score/BundledSampleScore.h"
#include "features/score/ScorePreview.h"
#include "platform/score/musicxml/MusicXmlImporter.h"
#include "support/MusicXmlFixtures.h"

// The picture of how a score begins, as the pixels it drew.
namespace
{
constexpr int width = 580;
constexpr int height = 128;

std::shared_ptr<const score::Score> imported(const std::string& document)
{
    auto result = score::musicxml::importMusicXmlDocument(document);
    REQUIRE(result.score != nullptr);
    return result.score;
}

// `bars` bars of four quarter notes for one flute.
std::string melody(int bars)
{
    using namespace testing::musicxml;
    std::string measures;
    for (int bar = 1; bar <= bars; ++bar)
    {
        measures += "    <measure number=\"" + std::to_string(bar) + "\">\n" +
                    (bar == 1 ? attributes(1, 4, 4) : std::string());
        for (const char* step : {"C", "E", "G", "E"})
        {
            measures += note(step, 5, 1);
        }
        measures += "    </measure>\n";
    }
    return scoreDocument(measures, "Flute");
}

juce::Rectangle<int> inkOf(const juce::Image& image)
{
    juce::Rectangle<int> ink;
    for (int y = 0; y < image.getHeight(); ++y)
    {
        for (int x = 0; x < image.getWidth(); ++x)
        {
            if (image.getPixelAt(x, y).getAlpha() > 0)
            {
                const juce::Rectangle<int> pixel(x, y, 1, 1);
                ink = ink.isEmpty() ? pixel : ink.getUnion(pixel);
            }
        }
    }
    return ink;
}

bool same(const juce::Image& one, const juce::Image& other)
{
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            if (one.getPixelAt(x, y) != other.getPixelAt(x, y))
            {
                return false;
            }
        }
    }
    return true;
}
} // namespace

TEST_CASE("a preview is a mask of the first system, filling its row", "[score][preview]")
{
    const juce::ScopedJuceInitialiser_GUI juceRunning;
    const ScorePreviewRenderer renderer;
    const juce::Image image = renderer.render(imported(melody(40)), width, height);
    REQUIRE(image.isValid());
    CHECK(image.isSingleChannel());
    CHECK(image.getWidth() == width);
    CHECK(image.getHeight() == height);

    const auto ink = inkOf(image);
    CHECK(ink.getX() <= 2);
    // Most of the width, and centred between the top and the bottom.
    CHECK(ink.getRight() > width * 3 / 4);
    CHECK(std::abs(ink.getCentreY() - (height / 2)) <= 2);
    CHECK(ink.getHeight() > height / 3);
}

TEST_CASE("a voice and piano fit the row, top staff to bottom", "[score][preview]")
{
    const juce::ScopedJuceInitialiser_GUI juceRunning;
    const juce::File folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                  .getNonexistentChildFile("practice-takes-preview-test", "");
    const auto sample = score::musicxml::importMusicXmlFile(bundled_sample::install(
        folder, PracticeTakesSamples::mahlerdiezweiblauenaugen_mxl,
        static_cast<std::size_t>(PracticeTakesSamples::mahlerdiezweiblauenaugen_mxlSize)));
    folder.deleteRecursively();
    REQUIRE(sample.score != nullptr);
    const juce::Image image = ScorePreviewRenderer().render(sample.score, width, height);
    REQUIRE(image.isValid());
    const auto ink = inkOf(image);
    CHECK(ink.getHeight() > height * 3 / 4);
    CHECK(ink.getWidth() > width / 2);
}

TEST_CASE("a score with nothing to draw has no preview", "[score][preview]")
{
    const juce::ScopedJuceInitialiser_GUI juceRunning;
    const ScorePreviewRenderer renderer;
    CHECK(renderer.render(nullptr, width, height).isNull());
    CHECK(renderer.render(imported(melody(1)), 0, height).isNull());
    CHECK(renderer.render(std::make_shared<const score::Score>(), width, height).isNull());
}

TEST_CASE("a preview drawn on another thread is the same picture", "[score][preview]")
{
    const juce::ScopedJuceInitialiser_GUI juceRunning;
    const ScorePreviewRenderer renderer;
    const auto song = imported(melody(12));
    const juce::Image here = renderer.render(song, width, height);
    juce::Image there;
    std::thread worker([&] { there = renderer.render(song, width, height); });
    worker.join();
    REQUIRE(there.isValid());
    CHECK(same(here, there));
}
