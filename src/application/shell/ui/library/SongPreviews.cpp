#include "SongPreviews.h"

#include <utility>

#include "platform/score/musicxml/MusicXmlImporter.h"

SongPreviews::SongPreviews(
    library::BackgroundWork& backgroundWork,
    std::function<void()> whenChanged)
    : work(backgroundWork), changed(std::move(whenChanged))
{
}

void SongPreviews::keepIn(const juce::File& folder, const juce::String& drawnBy)
{
    if (cache == nullptr || folder != cacheFolder)
    {
        cacheFolder = folder;
        cache = std::make_shared<PreviewCache>(folder, drawnBy);
    }
}

void SongPreviews::show(const std::vector<library::SongEntry>& songs)
{
    std::map<juce::String, Picture> kept;
    queue.clear();
    for (const library::SongEntry& song : songs)
    {
        if (!song.readable)
        {
            continue;
        }
        const juce::String path = song.file.getFullPathName();
        if (const auto held = pictures.find(path);
            held != pictures.end() && held->second.stamp == song.stamp)
        {
            kept.insert(*held);
        }
        else
        {
            queue.push_back({song.file, song.stamp});
        }
    }
    pictures = std::move(kept);
    if (!drawing)
    {
        drawNext();
    }
}

void SongPreviews::stop()
{
    queue.clear();
}

juce::Image SongPreviews::of(const juce::File& song) const
{
    const auto held = pictures.find(song.getFullPathName());
    return held != pictures.end() ? held->second.image : juce::Image();
}

void SongPreviews::drawNext()
{
    // One that was being drawn when the list was shown again is queued a
    // second time, and is here by now.
    while (!queue.empty())
    {
        const auto held = pictures.find(queue.front().file.getFullPathName());
        if (held == pictures.end() || held->second.stamp != queue.front().stamp)
        {
            break;
        }
        queue.pop_front();
    }
    if (queue.empty())
    {
        drawing = false;
        return;
    }

    // Made on the first picture, not with the shell: it converts a font, and
    // most launches never open the Library.
    if (renderer == nullptr)
    {
        renderer = std::make_shared<const ScorePreviewRenderer>();
    }
    drawing = true;
    const Wanted next = std::move(queue.front());
    queue.pop_front();
    work.post(
        [next, drawer = renderer, kept = cache,
         weakThis = juce::WeakReference<SongPreviews>(this)]() -> library::BackgroundWork::Finish
        {
            const juce::String name =
                kept != nullptr ? PreviewCache::nameFor(next.file) : juce::String();
            juce::Image image =
                kept != nullptr ? kept->find(name, pictureWidth, pictureHeight) : juce::Image();
            if (image.isNull())
            {
                const auto imported = score::musicxml::importMusicXmlFile(next.file);
                image = drawer->render(imported.score, pictureWidth, pictureHeight);
                if (kept != nullptr && image.isValid())
                {
                    kept->keep(name, image);
                }
            }
            return [next, image, weakThis]
            {
                if (SongPreviews* self = weakThis.get())
                {
                    self->pictures[next.file.getFullPathName()] = {next.stamp, image};
                    if (self->changed)
                    {
                        self->changed();
                    }
                    self->drawNext();
                }
            };
        });
}
