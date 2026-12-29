#include "ScorePreview.h"

#include "ScoreGlyphPainter.h"
#include "engraving/ScoreLayoutEngine.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace
{
// How large a staff space may be, in the picture's pixels. Below the least, a
// staff's five lines run together, so a taller system is cut instead of shrunk
// further. Above the most, a solo line would fill the row with two notes.
constexpr double leastPixelsPerSpace = 3.0;
constexpr double mostPixelsPerSpace = 9.0;

// The width the system is first laid out to, in staff spaces, to find out how
// tall it is.
constexpr double trialWidth = 100.0;

// The scale and the room around the system at which its extent is measured.
constexpr double measuringPixelsPerSpace = 2.0;
constexpr double measuringMargin = 12.0;

// Where a system's ink is, in staff spaces from its left edge and top line.
using Extent = juce::Rectangle<double>;

ScoreGlyphPainter::Palette maskPalette()
{
    // The staff lighter than the music on it, as in the Score View, but less
    // so: at this size a line is under a pixel thick and already faint.
    const juce::Colour ink = juce::Colours::black;
    return {ink.withAlpha(0.6f), ink, ink.withAlpha(0.8f), ink};
}

juce::Image blankMask(int width, int height)
{
    // Software, whatever the platform's own kind is: that is the one JUCE can
    // draw into away from the message thread everywhere.
    return {juce::Image::SingleChannel, width, height, true, juce::SoftwareImageType()};
}

// The first system `score` lays out to at `width`, without its words.
std::optional<engraving::System>
firstSystem(const std::shared_ptr<const score::Score>& score, double width)
{
    engraving::LayoutOptions options;
    options.availableWidth = width;
    options.firstSystemIndent = 0.0;
    options.maximumPartNameWidth = 0.0;
    engraving::ScoreLayout layout = engraving::layOutScore(score, options);
    if (layout.outcome != engraving::LayoutOutcome::laidOut || layout.systems.empty())
    {
        return std::nullopt;
    }

    engraving::System system = std::move(layout.systems.front());
    system.lyrics.clear();
    system.texts.clear();
    system.partNames.clear();
    std::erase_if(
        system.jumps,
        [](const engraving::JumpGlyph& jump) { return jump.sign == engraving::JumpSign::none; });
    for (engraving::VoltaGlyph& volta : system.voltas)
    {
        volta.label.clear();
    }
    return system;
}

// Found by drawing it small and looking, rather than from the glyphs'
// positions: a clef's tail, a tie's bow and a flag's hook each reach past
// where the layout puts them, and only the font knows how far.
Extent inkOf(const engraving::System& system, const MusicFont& font)
{
    const double staves = system.staffOffsets.empty() ? 0.0 : system.staffOffsets.back();
    const auto pixels = [](double spaces)
    { return static_cast<int>(std::ceil(spaces * measuringPixelsPerSpace)); };
    const int width = pixels(system.width + (2.0 * measuringMargin));
    const int height = pixels(staves + 4.0 + (2.0 * measuringMargin));
    juce::Image image = blankMask(width, height);
    {
        juce::Graphics graphics(image);
        const double origin = measuringMargin * measuringPixelsPerSpace;
        ScoreGlyphPainter(graphics, font, measuringPixelsPerSpace, maskPalette())
            .drawSystem(system, origin, origin);
    }

    const juce::Image::BitmapData data(image, juce::Image::BitmapData::readOnly);
    juce::Rectangle<int> ink;
    for (int y = 0; y < height; ++y)
    {
        const juce::uint8* line = data.getLinePointer(y);
        const juce::uint8* end = line + width;
        const auto drawn = [](juce::uint8 alpha) { return alpha != 0; };
        const juce::uint8* first = std::find_if(line, end, drawn);
        if (first == end)
        {
            continue;
        }
        int last = width - 1;
        while (line[last] == 0)
        {
            --last;
        }
        const int left = static_cast<int>(first - line);
        const juce::Rectangle<int> row(left, y, last - left + 1, 1);
        ink = ink.isEmpty() ? row : ink.getUnion(row);
    }
    return ink.toDouble() / measuringPixelsPerSpace -
           juce::Point<double>(measuringMargin, measuringMargin);
}

double scaleToFit(double pixels, double spaces)
{
    return std::clamp(pixels / std::max(1.0, spaces), leastPixelsPerSpace, mostPixelsPerSpace);
}
} // namespace

juce::Image ScorePreviewRenderer::render(
    const std::shared_ptr<const score::Score>& score,
    int width,
    int height) const
{
    if (width <= 0 || height <= 0)
    {
        return {};
    }

    // Twice: once to see how tall the system is, and so at what scale it fills
    // the height, then again at the width that scale leaves it, so a solo line
    // is not a thin strip and a full score is not two bars and a gap.
    std::optional<engraving::System> system = firstSystem(score, trialWidth);
    if (!system.has_value())
    {
        return {};
    }
    const double wide = static_cast<double>(width);
    const double tall = static_cast<double>(height);
    const double trialScale = scaleToFit(tall, inkOf(*system, font).getHeight());
    system = firstSystem(score, wide / trialScale);
    if (!system.has_value())
    {
        return {};
    }

    const Extent ink = inkOf(*system, font);
    const double scale =
        std::min(scaleToFit(tall, ink.getHeight()), scaleToFit(wide, ink.getWidth()));
    const double slack = std::max(0.0, tall - (ink.getHeight() * scale));

    juce::Image image = blankMask(width, height);
    juce::Graphics graphics(image);
    ScoreGlyphPainter(graphics, font, scale, maskPalette())
        .drawSystem(*system, -ink.getX() * scale, (slack / 2.0) - (ink.getY() * scale));
    return image;
}
