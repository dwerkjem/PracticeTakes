#include "../../../localisation/Localisation.h"
#include "../../MainComponent.h"

#include "BundledSampleScore.h"
#include "ScoreImportWindow.h"

namespace
{
// The File menu. `design.md` § Open Questions records why it is not filled out
// speculatively: each item should be a command someone needs, not a slot filled
// because a short menu looks empty. The second is the sample score, for the
// person who has just installed the application and has no MusicXML file yet.
constexpr int openScoreMenuItemId = 1;
constexpr int openSampleScoreMenuItemId = 2;
constexpr int libraryMenuItemId = 3;

constexpr int fileMenuWidth = 320;

// Offered together rather than as separate filters. The importer decides what a
// file is by its content, not its extension, so a chooser stricter than the
// importer would hide files the importer would happily read.
constexpr const char* scoreFilePatterns = "*.musicxml;*.xml;*.mxl";
} // namespace

// The shell's half of the Open Score command: the File menu, the chooser,
// starting the import thread, and taking its result into the summary window.
//
// Nothing here parses MusicXML. The importer lives in src/platform/score and
// runs on ScoreImportJob's thread; this file only starts it and files the
// answer.

void MainComponent::showFileMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&appLookAndFeel);
    const auto ink = appLookAndFeel.findColour(juce::PopupMenu::textColourId);
    menu.addItem(appearance::menuItem(
        openScoreMenuItemId, l10n::text("menu.file.open-score"), appearance::Icon::folderOpen,
        ink));
    menu.addItem(appearance::menuItem(
        openSampleScoreMenuItemId, bundled_sample::menuLabel(), appearance::Icon::music, ink));
    menu.addSeparator();
    // Songs and takes (openspec/changes/media-library).
    menu.addItem(appearance::menuItem(
        libraryMenuItemId, l10n::text("menu.file.library"), appearance::Icon::listOrdered, ink));

    const auto safeThis = juce::Component::SafePointer<MainComponent>(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options().withTargetComponent(&fileButton).withMinimumWidth(fileMenuWidth),
        [safeThis](int selectedItemId)
        {
            if (safeThis == nullptr)
            {
                return;
            }

            if (selectedItemId == openScoreMenuItemId)
            {
                safeThis->openScore();
            }
            else if (selectedItemId == openSampleScoreMenuItemId)
            {
                safeThis->openSampleScore();
            }
            else if (selectedItemId == libraryMenuItemId)
            {
                safeThis->showLibrary();
            }
        });
}

void MainComponent::openScore()
{
    scoreChooser = std::make_unique<juce::FileChooser>(
        l10n::text("score.open.title"),
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), scoreFilePatterns,
        true);

    const auto safeThis = juce::Component::SafePointer<MainComponent>(this);
    scoreChooser->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safeThis](const juce::FileChooser& chooser)
        {
            if (safeThis == nullptr)
            {
                return;
            }

            const juce::File chosen = chooser.getResult();
            safeThis->scoreChooser.reset();

            // Dismissed. Not an error, not a message, and emphatically not a
            // reason to disturb whatever score is already open.
            if (chosen == juce::File())
            {
                return;
            }

            safeThis->startScoreImport(chosen);
        });
}

void MainComponent::openSampleScore()
{
    // A few kilobytes, written only when the copy on disk is missing or
    // differs, so doing it here on the message thread costs less than the
    // chooser the other route opens.
    const juce::File sample = bundled_sample::installBundledSampleScore();

    if (sample == juce::File())
    {
        // Said, not swallowed: a button that does nothing when clicked is the
        // failure this command exists to prevent for a new user.
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::WarningIcon, l10n::text("score.sample.unwritable"),
            l10n::format(
                "score.sample.unwritable.message",
                {{"folder", bundled_sample::defaultFolder().getFullPathName()}}));

        return;
    }

    startScoreImport(sample);
}

void MainComponent::startScoreImport(const juce::File& file)
{
    if (scoreImportJob == nullptr)
    {
        // Created on first use: a session that never opens a score never
        // creates an import thread. `*this` is the owner the job holds a
        // SafePointer to, and the job is a member of it, so it cannot outlive
        // the component it calls back into.
        scoreImportJob = std::make_unique<ScoreImportJob>(
            *this, [this](const score::musicxml::MusicXmlImportResult& result)
            { finishScoreImport(result); });
    }

    const bool started = scoreImportJob->start(file);
    if (started)
    {
        importingFile = file;
    }
    if (!started)
    {
        // One import at a time. Naming the file being read is the point --
        // refusing the second command silently would look like the click did
        // nothing. The window is already open showing that file's progress, so
        // bringing it forward is the whole answer.
        showScoreImportWindow();
        scoreImportWindow->showProgress(scoreImportJob->fileBeingRead().getFileName());
        scoreImportWindow->toFront(true);

        return;
    }

#if PRACTICE_TAKES_ENABLE_TEST_CONTROL
    if (testControlHideScoreImportSummary)
    {
        return;
    }
#endif

    // Shown before the import finishes, so a large file does not look like a
    // command that did nothing.
    showScoreImportProgress(file);
}

void MainComponent::showScoreImportProgress(const juce::File& file)
{
    showScoreImportWindow();
    scoreImportWindow->showProgress(file.getFileName());
}

void MainComponent::finishScoreImport(const score::musicxml::MusicXmlImportResult& result)
{
    // A successful import becomes the current score; a failed one leaves the
    // score already open exactly as it was. ScoreImportState owns that rule and
    // is tested on it.
    //
    // A score that opens goes into the library, and the copy is what is open
    // (openspec/changes/media-library, decision 2): copied only once it has
    // imported, so a malformed file does not clutter the library.
    const juce::File opened = result.score != nullptr ? intoLibrary(importingFile) : importingFile;
    importingFile = juce::File();
    const ScoreImportSummary& summary =
        scoreImport.apply(result, opened.getFullPathName().toStdString());
    followNewScore(result);
    mediaKeyFollower.update();

#if PRACTICE_TAKES_ENABLE_TEST_CONTROL
    // An approved state that opens a score into a tool wants the tool in the
    // picture, not a report over it. The score has already been published into
    // the holder above, so the tool will pick it up on its own timer.
    if (testControlPlayClock || testControlClockBar >= 0 || testControlRecordTake ||
        testControlReviewTake || testControlOpenMix)
    {
        startClockForTestControl(100);
    }

    if (!testControlSearchQuery.empty())
    {
        openSearchForTestControl();
    }

    if (testControlHideScoreImportSummary)
    {
        juce::ignoreUnused(summary);

        return;
    }
#endif

    // Show the music. Opening a score used to publish it into the holder and
    // stop there, so unless the Score View happened to be open already, the
    // only visible result of opening a file was a report about it -- and
    // closing the report changed nothing on screen. The tool is single
    // instance, so this opens it once and only brings it forward after that.
    //
    // After the test-control return above, not before: an approved state that
    // places a score into a particular tool has already arranged the
    // workspace it wants photographed. And only on success: a failed import
    // leaves the previous score in place, and a view opened onto that would
    // look like the file that failed had loaded.
    if (summary.succeeded)
    {
        openToolById("score-view");
    }

    // The window may have been closed while the import ran -- the result is
    // still worth showing, and reopening it is what the user asked for by
    // opening the file. Shown after the view opens, so it lands in front of it.
    showScoreImportWindow();
    scoreImportWindow->showSummary(summary);
}

void MainComponent::showScoreImportWindow()
{
    if (scoreImportWindow != nullptr)
    {
        scoreImportWindow->setVisible(true);

        return;
    }

    const auto safeThis = juce::Component::SafePointer<MainComponent>(this);
    scoreImportWindow = std::make_unique<ScoreImportWindow>(
        [safeThis]
        {
            if (safeThis != nullptr)
            {
                safeThis->closeScoreImportWindow();
            }
        });

    // Both themes come from the one LookAndFeel the application owns, so the
    // window follows a theme change without knowing a theme exists --
    // applyAppearanceToOpenWindows is what tells it one happened, and this is
    // the same call for the palette in force when it opens.
    scoreImportWindow->applyAppearance(&appLookAndFeel, appPaletteFor(currentTheme).background);
    scoreImportWindow->toFront(true);
}

void MainComponent::showCurrentScoreImportSummary()
{
    if (!scoreImport.hasScore())
    {
        return;
    }
    showScoreImportWindow();
    scoreImportWindow->showSummary(scoreImport.currentScoreSummary());
    scoreImportWindow->toFront(true);
}

void MainComponent::closeScoreImportWindow()
{
    scoreImportWindow.reset();
}

void MainComponent::clearTarget()
{
    currentTarget.clear();
    // The chosen target is saved, so a cleared one is too: it does not come
    // back at the next launch.
    saveSettings(false);
}

void MainComponent::followNewScore(const score::musicxml::MusicXmlImportResult& result)
{
    // The target follows the open score (system-wide-target-note decision 2),
    // and the key every tool spells in follows the measure it is in.
    if (result.score != nullptr && currentTarget.scoreReplacesTarget())
    {
        auto [target, reason] = pitch::targetFromScore(scoreImport.score());
        currentTarget.publish(std::move(target), std::move(reason));
    }
    applySpellingKey();
}
