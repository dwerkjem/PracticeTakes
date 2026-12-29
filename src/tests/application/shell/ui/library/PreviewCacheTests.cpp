#include <catch2/catch_test_macros.hpp>

#include <juce_gui_basics/juce_gui_basics.h>

#include "application/shell/ui/library/PreviewCache.h"

// Pictures kept on disk, in a temporary folder.
namespace
{
constexpr int width = 40;
constexpr int height = 10;

class ScratchFolder
{
  public:
    ScratchFolder()
        : folder(juce::File::getSpecialLocation(juce::File::tempDirectory)
                     .getNonexistentChildFile("practice-takes-preview-cache-test", ""))
    {
        static_cast<void>(folder.createDirectory());
    }

    ~ScratchFolder()
    {
        folder.deleteRecursively();
    }

    ScratchFolder(const ScratchFolder&) = delete;
    ScratchFolder& operator=(const ScratchFolder&) = delete;

    [[nodiscard]] juce::File file(const juce::String& name) const
    {
        return folder.getChildFile(name);
    }

    [[nodiscard]] juce::File written(const juce::String& name, const juce::String& text) const
    {
        REQUIRE(file(name).replaceWithText(text));
        return file(name);
    }

  private:
    juce::File folder;
};

juce::uint8 shadeAt(int x, int y)
{
    return static_cast<juce::uint8>((x * 7) + (y * 31));
}

juce::Image pattern()
{
    juce::Image image(juce::Image::SingleChannel, width, height, true, juce::SoftwareImageType());
    const juce::Image::BitmapData data(image, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            *data.getPixelPointer(x, y) = shadeAt(x, y);
        }
    }
    return image;
}
} // namespace

TEST_CASE("a kept picture comes back exactly as it was", "[library][preview-cache]")
{
    const ScratchFolder scratch;
    PreviewCache(scratch.file("Previews"), "1.0").keep("song", pattern());

    const juce::Image found =
        PreviewCache(scratch.file("Previews"), "1.0").find("song", width, height);
    REQUIRE(found.isValid());
    REQUIRE(found.isSingleChannel());
    bool same = true;
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            same = same && found.getPixelAt(x, y).getAlpha() == shadeAt(x, y);
        }
    }
    CHECK(same);
}

TEST_CASE("a picture that is not this one's is not found", "[library][preview-cache]")
{
    const ScratchFolder scratch;
    const juce::File folder = scratch.file("Previews");
    PreviewCache cache(folder, "1.0");
    CHECK(cache.find("song", width, height).isNull());
    cache.keep("song", pattern());

    CHECK(cache.find("other", width, height).isNull());
    CHECK(cache.find({}, width, height).isNull());
    CHECK(cache.find("song", width * 2, height).isNull());
    // Drawn by another version of the application.
    CHECK(PreviewCache(folder, "1.1").find("song", width, height).isNull());

    // Cut short, and not a picture at all.
    const juce::File file = folder.getChildFile("song.preview");
    juce::MemoryBlock bytes;
    REQUIRE(file.loadFileAsData(bytes));
    REQUIRE(file.replaceWithData(bytes.getData(), bytes.getSize() / 2));
    CHECK(cache.find("song", width, height).isNull());
    REQUIRE(file.replaceWithText("nonsense"));
    CHECK(cache.find("song", width, height).isNull());
}

TEST_CASE("a song is known by its contents, wherever it is", "[library][preview-cache]")
{
    const ScratchFolder scratch;
    const juce::String name = PreviewCache::nameFor(scratch.written("a.musicxml", "one song"));
    CHECK(name.isNotEmpty());
    CHECK(PreviewCache::nameFor(scratch.written("b.musicxml", "one song")) == name);
    CHECK(PreviewCache::nameFor(scratch.written("a.musicxml", "One song")) != name);
    CHECK(PreviewCache::nameFor(scratch.file("missing.musicxml")).isEmpty());
}

TEST_CASE("the pictures longest unused are dropped first", "[library][preview-cache]")
{
    const ScratchFolder scratch;
    const juce::File folder = scratch.file("Previews");
    const juce::Time now = juce::Time::getCurrentTime();
    {
        PreviewCache cache(folder, "1.0");
        for (int song = 0; song < 4; ++song)
        {
            const juce::String name("song" + juce::String(song));
            cache.keep(name, pattern());
            REQUIRE(folder.getChildFile(name + ".preview")
                        .setLastModificationTime(now - juce::RelativeTime::days(10 - song)));
        }
        // Looked at, so no longer the oldest.
        REQUIRE(cache.find("song0", width, height).isValid());
    }
    PreviewCache small(folder, "1.0", 3);
    small.keep("new", pattern());
    CHECK(small.find("new", width, height).isValid());
    CHECK(small.find("song0", width, height).isValid());
    CHECK(small.find("song1", width, height).isNull());
    CHECK(small.find("song2", width, height).isNull());
    CHECK(small.find("song3", width, height).isValid());
}
