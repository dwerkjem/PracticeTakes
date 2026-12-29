#pragma once

#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <vector>

#include "../../../../features/score/ScorePreview.h"
#include "PreviewCache.h"
#include "platform/library/BackgroundWork.h"
#include "platform/library/LibraryListing.h"

// The pictures beside the Library's songs: which are drawn, and drawing the
// rest one at a time on the library's worker (openspec/changes/media-library,
// task 5.1).
//
// **Only one is ever queued.** Each posts the next when it comes back, so a
// take the user asks to review waits behind one picture and not behind a
// hundred.
//
// The shell's, not `platform/library`'s, because it puts a feature's renderer
// and the library's listing together, and neither may know the other.
//
// Message thread only.
class SongPreviews
{
  public:
    // The size of each picture, in its own pixels: twice what the list shows
    // it at, so it is sharp on a screen at twice the scale and at a larger
    // text size.
    static constexpr int pictureWidth = 580;
    static constexpr int pictureHeight = 128;

    // `whenChanged` is called each time a picture arrives. `backgroundWork` is
    // borrowed and must outlive this.
    SongPreviews(library::BackgroundWork& backgroundWork, std::function<void()> whenChanged);

    // Keep the pictures in `folder` between sessions, marked as drawn by
    // `drawnBy`, and look there before drawing one. Until this is called they
    // are kept in memory only.
    void keepIn(const juce::File& folder, const juce::String& drawnBy);

    // Draw a picture of each of `songs` that has none, in their order, and let
    // go of any that belong to no song here or to a file since changed.
    void show(const std::vector<library::SongEntry>& songs);

    // Draw no more. What is drawn is kept, for the window opening again.
    void stop();

    // The song's picture, an alpha mask to fill with the text's colour. Null
    // while it is not drawn yet, and for a score with nothing to draw.
    [[nodiscard]] juce::Image of(const juce::File& song) const;

  private:
    // Null when drawing it came to nothing, which is kept too, so that it is
    // not tried again every time the list is shown.
    struct Picture
    {
        library::FileStamp stamp;
        juce::Image image;
    };

    struct Wanted
    {
        juce::File file;
        library::FileStamp stamp;
    };

    void drawNext();

    library::BackgroundWork& work;
    std::function<void()> changed;
    std::shared_ptr<const ScorePreviewRenderer> renderer;
    // Used only by the jobs, which run one at a time.
    std::shared_ptr<PreviewCache> cache;
    juce::File cacheFolder;
    std::map<juce::String, Picture> pictures;
    std::deque<Wanted> queue;
    bool drawing = false;

    JUCE_DECLARE_WEAK_REFERENCEABLE(SongPreviews)
};
