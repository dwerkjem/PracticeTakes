#include "PreviewCache.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace
{
constexpr const char* extension = ".preview";

// Raised when the layout of the file below changes.
constexpr int formatVersion = 1;

// Larger than any score the importer is likely to be given; a file past it is
// drawn each session rather than read twice.
constexpr juce::int64 mostSongBytes = 32 * 1024 * 1024;

// How many pictures are kept between looks at whether there are too many.
constexpr int keptBetweenClearing = 64;
} // namespace

PreviewCache::PreviewCache(juce::File keptIn, juce::String drawer, int mostKept)
    : folder(std::move(keptIn)), drawnBy(std::move(drawer)), most(mostKept)
{
}

juce::String PreviewCache::nameFor(const juce::File& song)
{
    juce::MemoryBlock bytes;
    if (song.getSize() > mostSongBytes || !song.loadFileAsData(bytes) || bytes.isEmpty())
    {
        return {};
    }
    // FNV-1a, with the length beside it. Nothing is trusted on the strength of
    // it: the worst a collision does is show the wrong picture.
    std::uint64_t hash = 14695981039346656037ULL;
    for (const char byte : bytes)
    {
        hash ^= static_cast<std::uint8_t>(byte);
        hash *= 1099511628211ULL;
    }
    return juce::String::toHexString(static_cast<juce::int64>(hash)).paddedLeft('0', 16) + "-" +
           juce::String(static_cast<juce::int64>(bytes.getSize()));
}

juce::File PreviewCache::fileFor(const juce::String& name) const
{
    return folder.getChildFile(name + extension);
}

juce::Image PreviewCache::find(const juce::String& name, int width, int height) const
{
    if (name.isEmpty())
    {
        return {};
    }
    const juce::File file = fileFor(name);
    juce::FileInputStream stored(file);
    if (!stored.openedOk())
    {
        return {};
    }
    juce::GZIPDecompressorInputStream stream(stored);
    if (stream.readInt() != formatVersion || stream.readString() != drawnBy ||
        stream.readInt() != width || stream.readInt() != height)
    {
        return {};
    }

    juce::Image picture(juce::Image::SingleChannel, width, height, true, juce::SoftwareImageType());
    {
        const juce::Image::BitmapData data(picture, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < height; ++y)
        {
            if (stream.read(data.getLinePointer(y), width) != width)
            {
                return {};
            }
        }
    }
    // Used now, so not among the first to go.
    static_cast<void>(file.setLastModificationTime(juce::Time::getCurrentTime()));
    return picture;
}

void PreviewCache::keep(const juce::String& name, const juce::Image& picture)
{
    if (name.isEmpty() || !picture.isSingleChannel() || !folder.createDirectory())
    {
        return;
    }
    juce::MemoryOutputStream packed;
    {
        juce::GZIPCompressorOutputStream stream(packed);
        stream.writeInt(formatVersion);
        stream.writeString(drawnBy);
        stream.writeInt(picture.getWidth());
        stream.writeInt(picture.getHeight());
        const juce::Image::BitmapData data(picture, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < picture.getHeight(); ++y)
        {
            stream.write(data.getLinePointer(y), static_cast<std::size_t>(picture.getWidth()));
        }
    }
    // Written beside and moved into place, so a picture is there whole or not
    // at all.
    static_cast<void>(fileFor(name).replaceWithData(packed.getData(), packed.getDataSize()));
    if (keptSoFar++ % keptBetweenClearing == 0)
    {
        dropOldest();
    }
}

void PreviewCache::dropOldest() const
{
    std::vector<std::pair<juce::int64, juce::File>> pictures;
    for (const auto& item : juce::RangedDirectoryIterator(
             folder, false, juce::String("*") + extension, juce::File::findFiles))
    {
        pictures.emplace_back(item.getModificationTime().toMilliseconds(), item.getFile());
    }
    const auto extra = static_cast<std::ptrdiff_t>(pictures.size()) - most;
    if (extra <= 0)
    {
        return;
    }
    std::sort(
        pictures.begin(), pictures.end(),
        [](const auto& one, const auto& other) { return one.first < other.first; });
    std::for_each(
        pictures.begin(), pictures.begin() + extra,
        [](const auto& picture) { static_cast<void>(picture.second.deleteFile()); });
}
