#pragma once

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>

// Song previews kept on disk between sessions, so the Library need not import
// and engrave every song each time it opens (openspec/changes/media-library,
// task 5.2, design.md decision 13).
//
// **A picture is named by its song's contents**, not by its path: a song that
// is renamed, moved or copied keeps its picture, and an edited one has none
// until it is drawn again.
//
// **It is disposable.** Every failure -- a missing folder, a file cut short, a
// full disk -- only means drawing the picture again. Each file says which
// version of the application drew it and is ignored by any other, so a release
// that engraves differently never shows an old picture.
//
// Reads and writes the disk, so it belongs on the library's worker; one thread
// at a time.
class PreviewCache
{
  public:
    // The most pictures kept. At some ten kilobytes each this is about 20 MB,
    // and more songs than a library is likely to hold.
    static constexpr int mostPictures = 2000;

    // `folder` is made when the first picture is kept. `drawnBy` names whatever
    // drew the pictures; those of another are ignored.
    PreviewCache(juce::File folder, juce::String drawnBy, int most = mostPictures);

    // The name `song`'s picture is kept under, from its contents. Empty when
    // the file cannot be read or is too large to be a score.
    [[nodiscard]] static juce::String nameFor(const juce::File& song);

    // The picture kept under `name`, if it is whole, `width` by `height`, and
    // this application's. Null otherwise.
    [[nodiscard]] juce::Image find(const juce::String& name, int width, int height) const;

    // Keep `picture`, a single-channel image, under `name`. From time to time
    // this also drops the pictures longest unused, down to the most kept.
    void keep(const juce::String& name, const juce::Image& picture);

  private:
    [[nodiscard]] juce::File fileFor(const juce::String& name) const;
    void dropOldest() const;

    juce::File folder;
    juce::String drawnBy;
    int most;
    int keptSoFar = 0;
};
