#include <catch2/catch_test_macros.hpp>

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <string>
#include <vector>

#include "application/shell/ui/library/SongPreviews.h"
#include "support/MusicXmlFixtures.h"

// Which songs are drawn, and that each is drawn once.
namespace
{
class ScratchFolder
{
  public:
    ScratchFolder()
        : folder(juce::File::getSpecialLocation(juce::File::tempDirectory)
                     .getNonexistentChildFile("practice-takes-previews-test", ""))
    {
        static_cast<void>(folder.createDirectory());
    }

    ~ScratchFolder()
    {
        folder.deleteRecursively();
    }

    ScratchFolder(const ScratchFolder&) = delete;
    ScratchFolder& operator=(const ScratchFolder&) = delete;

    // A one-bar score, listed as the library would list it.
    [[nodiscard]] library::SongEntry song(const juce::String& name) const
    {
        using namespace testing::musicxml;
        library::SongEntry entry;
        entry.file = folder.getChildFile(name);
        REQUIRE(entry.file.replaceWithText(juce::String(scoreDocument(
            "    <measure number=\"1\">\n" + attributes(1, 4, 4) + note("C", 5, 4) +
                "    </measure>\n",
            "Flute"))));
        entry.stamp = {entry.file.getSize(), entry.file.getLastModificationTime().toMilliseconds()};
        return entry;
    }

    [[nodiscard]] juce::File previews() const
    {
        return folder.getChildFile("Previews");
    }

  private:
    juce::File folder;
};
} // namespace

TEST_CASE("every readable song gets a picture, drawn once", "[library][previews]")
{
    const juce::ScopedJuceInitialiser_GUI juceRunning;
    const ScratchFolder scratch;
    library::BackgroundWork work;
    int arrived = 0;
    SongPreviews previews(work, [&arrived] { ++arrived; });

    std::vector<library::SongEntry> songs{scratch.song("a.musicxml"), scratch.song("b.musicxml")};
    library::SongEntry broken = scratch.song("broken.musicxml");
    broken.readable = false;
    songs.push_back(broken);

    previews.show(songs);
    CHECK(previews.of(songs[0].file).isNull());
    work.finishAll();
    CHECK(arrived == 2);
    CHECK(previews.of(songs[0].file).isValid());
    CHECK(previews.of(songs[1].file).isValid());
    CHECK(previews.of(broken.file).isNull());

    // Listed again, as after every take: nothing to draw.
    previews.show(songs);
    work.finishAll();
    CHECK(arrived == 2);

    // A changed file is drawn again, and only that one.
    songs[0].stamp.modifiedMs += 1000;
    previews.show(songs);
    CHECK(previews.of(songs[0].file).isNull());
    work.finishAll();
    CHECK(arrived == 3);
    CHECK(previews.of(songs[0].file).isValid());

    // One that has left the library is let go.
    previews.show({songs[0]});
    CHECK(previews.of(songs[1].file).isNull());
}

TEST_CASE("a list shown again mid-draw draws nothing twice", "[library][previews]")
{
    const juce::ScopedJuceInitialiser_GUI juceRunning;
    const ScratchFolder scratch;
    library::BackgroundWork work;
    int arrived = 0;
    SongPreviews previews(work, [&arrived] { ++arrived; });
    const std::vector<library::SongEntry> songs{
        scratch.song("a.musicxml"), scratch.song("b.musicxml")};
    previews.show(songs);
    previews.show(songs);
    work.finishAll();
    CHECK(arrived == 2);
}

TEST_CASE("stopping leaves the rest undrawn, and going away is safe", "[library][previews]")
{
    const juce::ScopedJuceInitialiser_GUI juceRunning;
    const ScratchFolder scratch;
    library::BackgroundWork work;
    int arrived = 0;
    auto previews = std::make_unique<SongPreviews>(work, [&arrived] { ++arrived; });
    const std::vector<library::SongEntry> songs{
        scratch.song("a.musicxml"), scratch.song("b.musicxml")};
    previews->show(songs);
    previews->stop();
    work.finishAll();
    CHECK(arrived == 1);

    previews->show(songs);
    previews.reset();
    work.finishAll();
    CHECK(arrived == 1);
}

TEST_CASE("a picture kept on disk is used by the next session", "[library][previews]")
{
    const juce::ScopedJuceInitialiser_GUI juceRunning;
    const ScratchFolder scratch;
    library::BackgroundWork work;
    const std::vector<library::SongEntry> songs{scratch.song("a.musicxml")};
    {
        SongPreviews first(work, nullptr);
        first.keepIn(scratch.previews(), "1.0");
        first.show(songs);
        work.finishAll();
        REQUIRE(first.of(songs[0].file).isValid());
    }

    // Put another picture where this song's is kept: the next session shows
    // that one, so it did not draw its own.
    juce::Image marked(
        juce::Image::SingleChannel, SongPreviews::pictureWidth, SongPreviews::pictureHeight, true,
        juce::SoftwareImageType());
    marked.setPixelAt(3, 5, juce::Colours::black);
    PreviewCache(scratch.previews(), "1.0").keep(PreviewCache::nameFor(songs[0].file), marked);

    SongPreviews second(work, nullptr);
    second.keepIn(scratch.previews(), "1.0");
    second.show(songs);
    work.finishAll();
    const juce::Image shown = second.of(songs[0].file);
    REQUIRE(shown.isValid());
    CHECK(shown.getPixelAt(3, 5).getAlpha() == 255);
    CHECK(shown.getPixelAt(4, 5).getAlpha() == 0);
}
