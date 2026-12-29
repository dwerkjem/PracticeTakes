#pragma once

#include <juce_graphics/juce_graphics.h>

#include <memory>

#include "../../application/theme/MusicFont.h"
#include "platform/score/Score.h"

// A small picture of how a score begins: its first system, engraved as the
// Score View engraves it, so a piece can be recognised in a list without being
// opened (openspec/changes/media-library, task 5.1).
//
// **The picture is a mask, not a painting.** It is one alpha channel, to be
// filled with whatever ink the list's text is drawn in, so a change of theme or
// a selected row needs no second rendering, and a cached picture suits both
// themes.
//
// **It has no words.** Lyrics, dynamics, tempo and part names would be three
// pixels tall, which reads as dirt on the staff rather than as text. It also
// means `render` never touches a typeface, which is what makes it safe off the
// message thread: it reads outlines `MusicFont` converted when it was made, and
// draws into an image nothing else has seen.
class ScorePreviewRenderer
{
  public:
    // A picture `width` by `height` pixels, with the system against its left
    // edge and centred between its top and bottom. A system too tall to be read
    // at this height is cut off at the foot, and a bar too wide at the right.
    //
    // Null when there is nothing to draw: no score, or none of its parts has a
    // staff that names pitches.
    //
    // Safe to call from any thread, and from several at once.
    [[nodiscard]] juce::Image
    render(const std::shared_ptr<const score::Score>& score, int width, int height) const;

  private:
    MusicFont font;
};
