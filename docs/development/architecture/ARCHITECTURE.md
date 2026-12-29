# Practice Takes architecture

## Source organization

The source tree groups code first by architectural role, then by feature:

- `src/bootstrap` starts the JUCE application and owns the top-level window.
- `src/application/configuration` persists settings and defines defaults.
- `src/application/theme` owns shared palettes and look-and-feel behavior, and
  `MiniStaff`, the small five-line staff the Note View, Now & Next and the
  target picker each draw a pitch on, so no tool reaches into another for it.
- `src/application/widgets` holds components that both the shell and a tool
  put on screen, so neither reaches into the other: `InputLevelMeter`, the
  microphone's level against "Ignore sound below", drawn in Settings → Practice
  and by the Input Level tool (#381). Drawing-only helpers stay in `theme`; a
  component that reads a service of its own lives here.
- `src/application/shell` coordinates windows, menus, audio state, appearance,
  and workspace layout. Its `ui` and `state` branches keep immediate folder
  fan-out small. `MainComponent` implementations live beside the shell
  responsibility they implement instead of in one monolithic source file.
- `src/application/tools` defines the contract every analysis tool is declared
  and built through — see [Adding a tool](adding-a-tool.md).
- `src/features` contains user-facing analysis and feedback features.
- `src/platform` contains shared infrastructure such as microphone capture,
  the normalized score model, and the practice clock (`platform/transport`).

Shell UI helpers are nested under `shell/ui/main_window`, `feedback`, `settings`,
and `workspace`; appearance and audio state live under `shell/state`. This
keeps each directory focused and avoids a single broad application folder.

## Application ownership

`PracticeTakesApplication` owns the main `DocumentWindow`. The main window owns
one `MainComponent`, which acts as the application shell and owns shared global
services.

`MainComponent` owns:

- one `AudioDeviceManager`
- the practice clock, and the transport strip that controls it
- the application `LookAndFeel`
- the Settings window
- one live component for each open tool
- a docked panel or floating window that presents each live tool component
- the nonmodal microphone warning card

Keeping one shared `AudioDeviceManager` avoids opening the same microphone
separately for every tool. `AudioInputService` owns the one hardware callback;
the tuner and spectrogram register as consumers of that service while their
tool components are open.

## Main window

The main window intentionally remains small and uncluttered. Its top buttons
provide:

- `File`, currently reserved for future commands
- `Settings`, which opens global appearance and audio-device controls
- `Tools`, which opens, docks, floats, and focuses analysis tools

## Tool workspace

`MainComponent` owns each live tuner or spectrogram component. Presentation
containers never own tool components:

- `DockedToolPanel` embeds a tool in the main workspace.
- `ToolWindow` presents the same tool in an independent resizable window.

Moving between these modes detaches and reparents the existing component, so
its analysis buffers, controls, and shared-audio registration stay intact.
Closing a tool destroys its component deterministically; closing or moving a
presentation container cannot destroy the application-level audio service.
One instance of each current tool is supported. Opening an already-live tool
focuses its existing dock or window.

`MainComponent` is also the cross-window drag container and workspace drop
target. A drag changes no ownership or layout state until a valid target is
dropped, so leaving the workspace or cancelling restores the original
presentation automatically. Edge targets choose horizontal or vertical tiling,
the centre target creates a tab group, and the floating target detaches the
tool. `StretchableLayoutManager` enforces 480-pixel horizontal and 280-pixel
vertical minimum tool sizes around an 8-pixel divider. The Tools menu exposes
the same horizontal, vertical, and tabbed operations without pointer dragging.

## Theme contrast

The shared look-and-feel assigns foreground and background colours for labels,
buttons, tabs, editors, menus, dialogs, tooltips, groups, lists, and sliders.
Light-theme palette contrast is covered by automated WCAG normal-text checks,
preventing controls from inheriting low-contrast dark-theme text defaults.

## Theme propagation

The light/dark choice is stored by `MainComponent`. When it changes,
`MainComponent` updates the shared JUCE look-and-feel and then notifies every
open settings or tool window. Tool components also maintain their own small
palette because their custom graphics are drawn directly rather than entirely
through JUCE controls.

The Harmonic Analyzer shares the same `AudioInputService` as the tuner and
spectrogram. Each 4096-sample frame is pitch-tracked, transformed with a Hann
window, and sampled around the first eight expected harmonics. Amplitudes are
normalized to the strongest partial so weak fundamentals remain readable.
Harmonic energy and peak alignment produce a confidence indicator; unpitched
or noisy frames are shown as uncertain rather than assigned a timbre score.
Spectral centroid is presented only as a descriptive brightness measure.

## Audio-thread boundary

JUCE calls `AudioInputService::audioDeviceIOCallbackWithContext` on the
real-time audio thread. That callback performs only bounded work:

1. clear any requested output buffers
2. run the practice clock's renderer, which advances the clock and adds the
   metronome's click to the output (before the mute check, so muting the
   microphone does not silence it)
3. read the atomic mute and input-gain controls
4. measure the post-gain peak
5. copy microphone samples into one preallocated SPSC FIFO per active tool
6. return without allocation, locks, logging, file access, analysis, or UI code

The renderer's bounds, and how it is published to the callback, are in
[Audio-thread safety](../performance/audio-thread-safety.md#rendering-the-practice-clock).

Each tool drains only its own FIFO from its message-thread timer and performs
analysis there. A slow tool therefore cannot block capture or prevent another
tool from receiving samples.

Each consumer FIFO holds 65,536 mono samples. If a complete device-callback
block does not fit, that newest block is dropped for only that consumer;
already-buffered samples are preserved in order. Dropped blocks and samples
are counted with lock-free atomics and reported in Settings outside the audio
callback.

Device start/stop and sample-rate or active-input-channel changes are stored
atomically by the device callbacks and delivered to consumers on the service
timer. Consumers discard pending samples when the format changes, preventing
frames from different formats from being analyzed together.

The device-running callbacks, rather than the backend's active-channel bitset,
define whether an input is usable. This matters on ALSA, where an open device
can deliver input while reporting an empty or mismatched channel mask. Healthy
devices are rescanned every 15 seconds; disconnected devices are rescanned
every 2 seconds. Recovery never replaces a backend that still reports itself
open, avoiding a race with its capture thread.

The Settings input-volume control applies a shared 0–200% software gain before
fan-out. The live level meter displays the post-gain peak, and the clipping
state is held briefly so it remains visible without requiring UI work in the
callback.

## Tool registry

Analysis tools are declared, not wired in. `src/application/tools` holds the
contract; `MainComponent` names no tool.

The layer splits in two so most of it can be tested without a display:

- `ToolCatalog` is free of JUCE and holds a tool's identity — id, display name,
  historical aliases, instance policy, settings version, preferred size.
  `WorkspaceNormalizer` and `WorkspaceSnapshotApply` depend on it, and so does
  the test control surface, which previously kept a hand-maintained copy of the
  tool names because the old `ToolType` enum lived behind `JuceHeader`.
- `ToolRegistry` adds the JUCE half: the factory that builds each tool's
  component. It reports drift between the two, so a catalog entry with no
  factory fails at startup rather than becoming a menu item that cannot open.

`builtInToolCatalog()` and `builtInToolRegistry()` are the single registration
site. Adding a tool is one entry in each; nothing in the shell changes.

### Tools and instances

A **tool** is a kind of tool. An **instance** is one live copy. The registry is
keyed by tool id; workspace topology, floating bounds, focus, and settings
payloads are keyed by *instance* id.

`ToolInstanceId` is a string. The first instance of a tool is spelled exactly as
the tool id — `"tuner"` — and a later one is `"tuner#2"`. The first instance's
id is byte-identical to what the pre-registry code wrote, so `WorkspaceCatalog`
stays at version 1 and existing saved workspaces load unchanged.

Each `ToolDefinition` declares an instance policy of `single` or `multi`, and
the shell enforces it. "Open or focus" focuses a tool's first live instance;
only "Open another" creates a second, and only for a `multi` tool. The three
microphone tools (tuner, spectrogram, harmonic analyzer) are `multi`; the score
view and target note are `single`. An instance can be renamed, and the label is
stored in the workspace's optional `toolLabels`, written only when non-empty.
There are at most six copies of a tool. A tool that reads samples (the
spectrogram, the harmonic analyzer and the Input Level) takes one of `AudioInputService`'s
sixteen preallocated sample streams, so the shell asks `freeConsumerSlots()`
(message thread only) before creating one, and refuses with an explanation of
who holds them. The tuner reads pitch from `SharedPitchAnalysis` and is a
state-only listener (`addStateListener`), which costs no stream. The audio
callback is unchanged. See `openspec/specs/tool-registry/spec.md`.

### Text size

One text size scales every piece of UI text (openspec/changes/archive/2026-11-09-global-text-size).
- **The rule** is JUCE-free: `appearance::TextScale` (80 to 150 percent in tens,
  half-point rounding) and the role table in `application/theme/TextScale.h`,
  one named role per size the application draws. Code asks for a role, never a
  number, so a new size cannot appear without a name and a row in the
  Settings preview.
- **Widgets** follow through `AppLookAndFeel`, which holds the size and scales
  labels, buttons, menus, tabs and alerts. A `juce::Label` is given its role's
  *base* size and the look-and-feel scales it; text a component paints itself
  asks for the scaled size. One rule each way, so nothing is scaled twice. The
  title strip keeps JUCE's own look through `TitleStripLookAndFeel`.
- **Tools** are told through `ToolComponent::setTextScale`, as they are told
  the theme, and draw with `textFont(role)`; `scaledHeight()` grows a fixed
  height and `compactShape()` makes a pane give up its full form sooner.
- **Shell windows** read the size from the look-and-feel they are drawn with
  (`appearance::scaledFor`, `fontFor`) and lay themselves out again in
  `lookAndFeelChanged()`, which `MainComponent::setTextScale` sends.
- **Exempt:** text that sizes itself to its pane -- the tuner's note name and
  signs, notation and the marks on it, Now & Next's note card -- keeps doing so.

### Services and lifetime

A tool reaches shared state only through `ToolServices`, passed to its factory.
It is a struct rather than a widening parameter list so a new service is one
field instead of a signature change at every factory. The practice clock
arrived that way, as `ToolServices::clock`.

`MainComponent` holds one `LiveTool` per instance: the component, its docked and
floating chrome, its presentation state, its last floating bounds, and its last
settings payload. The entry outlives the component, so a closed tool reopens
where it was with the settings it had.

**Tools are destroyed before the services they borrow, by construction.**
`liveTools` is declared after `audioInputService` and `appLookAndFeel`, so
reverse-order member destruction tears every tool down first. There is no
runtime check; moving that declaration would silently break the guarantee.

The practice clock has an ordering of its own inside that rule.
`practiceClock` is declared after `audioInputService`, whose callback runs its
renderer, and after `scoreImport`, whose score it plays. Its destructor takes
the renderer back from the callback, waiting for any callback still inside it,
so it has to run while the service still exists. `transportStrip` comes after
`practiceClock`, and `liveTools` after both.

## Practice clock

One clock per application, in `src/platform/transport/`, specified by the
`practice-clock` change. Its position is an integer count of frames of the
callback that captures the microphone, so a captured sample and the clock's
position at the same frame are the same instant.

- **`ClockMath.h`** (JUCE-free) holds every timing rule:
  - the segment table flattened from the score's tempo map and meter (at most
    512 segments);
  - frames ↔ ticks at a tempo scale of 5–200%;
  - bar and beat, and the next click;
  - the loop wrap, by an exact frame count;
  - the count-in;
  - re-anchoring the position when the scale changes.
- **`ClockRenderer`** is the audio-thread half, hosted by the callback. It
  keeps the position, counts in, loops and clicks. It reads only the table and
  commands the message thread publishes to it, never the score.
- **`PracticeClock`** is the message-thread half, owned by `MainComponent` and
  passed to tools as `ToolServices::clock`. It:
  - rebuilds and republishes the table when the score, the scale, the loop or
    the sample rate changes;
  - notifies `ClockListener`s at 60 Hz with a `ClockPosition`, with seeks,
    wraps and the end of the piece delivered once each;
  - publishes the (frame, high-resolution time) pair, so an event from another
    thread, such as a MIDI note, can be placed on the timeline.
- **`TransportStrip`** puts the controls in the window's control strip once a
  score is open.
- **The score plays through it** (`score-playback` change):
  - `playbackEventsOf` (JUCE-free) turns the score into note events at clock
    frames, one track per staff of each part. They travel in the table's slot,
    so notes and table always agree.
  - `PlaybackMix` folds Play the score, Mute and Solo into a 64-bit mask the
    renderer reads atomically.
  - `ScoreSynth` wraps TinySoundFont. Everything it allocates is allocated
    while loading, on a worker thread. The SoundFont, GeneralUser GS, is
    downloaded at configure time by `tools/cmake/ScorePlayback.cmake` and
    installed beside the application. See `tools/packaging/sounds/README.md`.
  - The renderer dispatches the notes in each played span (never the
    count-in), at most 512 a block, and releases them all at every seek, wrap,
    stop and new table.
- **The Score View follows it.** It draws a cursor at the clock's place and
  marks the sounding and upcoming notes. Each laid-out system records its time
  anchors (tick → x) and the score part of each staff, and the JUCE-free
  `engraving/ScoreCursor.h` holds every rule the cursor follows. See the
  archived `score-cursor` change.

The device is opened with two outputs beside its inputs. If that fails, it is
opened input-only and Settings says why the metronome is silent. The clock
keeps time either way. With no device at all, the synthetic-input generator
hands it blocks.

## The target note and the reference pitch

Two pieces of application state, held like `CurrentScore`: owned by
`MainComponent`, read by tools through `ToolServices`, on the message thread
only. Both come from the `system-wide-target-note` change.

- **`pitch::ReferencePitch`** is A4 in hertz (415–466, 440 by default). It is
  set in Settings → Practice and saved locally. `frequencyToMidi` and
  `midiToFrequency` take it as a parameter, so nothing converts without it,
  and the tuner's `PitchTracker` reads it per frame.
- **`pitch::CurrentTarget`** is the note being aimed at, or the reason there is
  none. The shell sets it from each score it opens, by `selectTargetNote` in
  `src/platform/score/`: the first note of the first part that plays one note
  at a time. Grace and cue notes are not counted, a unison is one note, and one
  note in twenty may sound against another. The tuner shows it through
  `pitch::readAgainstTarget`.
- **The player chooses it too** (the `target-note-picker` change):
  - The tuner's picker writes the same holder. Its JUCE-free rules are in
    `pitch/TargetChoice.h`: names, staff positions, steps by semitone or by
    key.
  - "Use the note I'm on" takes a note only once it is steady
    (`pitch/SteadyReading.h`).
  - The Score View offers *Aim at* on a right-click, finding the note with
    `engraving/NoteHit.h`.
  - A target records whether it was chosen or came from a score, and a
    setting decides whether opening a score replaces a chosen one.
- **`PitchTracker`** lives in `src/platform/pitch/`, shared by the tuner and
  the Note View (`src/features/notes`, the `note-view` change). Both smooth
  `SharedPitchAnalysis`'s readings the same way, so they agree to the cent.
  The Note View's JUCE-free model (`NoteViewModel.h`) places keys and pitches
  across the keyboard, keeps the trail, and shades a lit key. It reads held
  keys through `ToolServices::midi`, a consumer of its own on
  `MidiInputService`.
- **Input Level** (`src/features/level`, #381) shows the microphone's level
  against the take's threshold, `OnsetSettings::minimumLevelDb`.
  - `LevelMeter` (`src/platform/audio`, JUCE-free) measures the RMS of the
    onset detector's own 1024-sample window, so a sound over the line is one a
    take would hear. A sample peak would read several dB louder for the same
    voice, and the line would lie. It rises at once, falls at 30 dB a second,
    and holds its peak for a second and a half.
  - `InputLevelMeter` (`src/application/widgets`) is the bar, reading its own
    sample stream. The tool holds one for as long as it is open and declares
    `readsAudioSamples`; Settings holds one only while the meter is showing,
    and says so when none is free rather than taking one.
- **Now & Next** (`src/features/nownext`, the `now-and-next` change) shows the
  note being sung now and the ones coming.
  - `score::PartTimeline` (JUCE-free) turns a part's first voice into notes,
    with ties folded in, and rests, marked with lyrics, repeats and phrase
    starts.
  - `transport::audibleTick` extrapolates the clock's frame to now, less the
    output latency, so the display changes note when the note is heard.
  - The same audible tick drives `pitch::TargetFollower`. Through the shell's
    `TargetClockFollower`, a target that came from the score follows the note
    being sung while the clock plays. A chosen target is never replaced, and
    `CurrentTarget::followScoreWhilePlaying` (Settings → Practice) turns it
    off.

## Takes

A take is recorded against the practice clock (`src/platform/take/`, the
archived `takes` change):

- **The microphone is recorded by the clock's renderer**, inside the audio
  callback, with a stamp of the clock frame of every span. Its audio and the
  clock share one timeline exactly.
- **Keyboard events are placed on that timeline** through the clock's
  (frame, time) pair.
- **`TakeLifecycle`, `Take` and the assembler are JUCE-free.**
- **`TakeRecorder`** is the message-thread service. `MainComponent` owns it,
  after `practiceClock` and `midiInputService` and before `transportStrip` and
  `liveTools`, and passes it to tools as `ToolServices::takes`. While a take
  runs it locks the clock, so nothing it is measured against can change.
- **Takes are kept in memory for the session**, at most 50, and every kept
  take is also saved to the media library (§ Media library), so a later
  session can review it.
- **A take plays back through the clock** (the `take-playback` change), never
  through a second renderer:
  - `take::takePlaybackOf` turns it into keyboard notes, with the pedal as
    `NoteSoundingTracker` says it sounded, and its microphone at the device's
    rate (resampled once, on the message thread, when the rates differ);
  - `PracticeClock::playRecording` publishes a table at the take's scale,
    ending where the take ended, with those notes on one track and the
    samples beside it (`TakeSound`), and plays from the take's start without
    a count-in;
  - the metronome and the score's own notes are silent meanwhile. The next
    stop puts the clock's scale, loop, metronome and mix back.
  - `transport` knows recordings, not takes: the shell turns one into the
    other (`MainComponentTakePlayback.cpp`).
- **Export Audio…** renders a take on the library's worker
  (`library::renderTake`), its keyboard through a `ScoreSynth` of its own, and
  writes a 24-bit stereo WAV.

## Media library

One folder where songs and takes go (`src/platform/library/`, the
`media-library` change): `Practice Takes` under the user's Music folder by
default, with `Songs/` and `Takes/`.

- **`LibraryLayout`** names the folders and holds the copy-on-open rule:
  opening a score from outside the library copies it into `Songs/` once it
  has imported, reuses a file with the same bytes, and numbers a clash. It
  also moves things to the bin (a freedesktop trash on Linux, with the
  `.trashinfo` that `juce::File::moveToTrash` does not write).
- **A saved take is a folder** of `take.json` (`TakeManifest`, versioned), the
  microphone as 24-bit FLAC, and a copy of the score file it was played
  against. The clock table is not stored: `transport::buildTable` rebuilds it
  from the score, scale, rate and loop. See
  `docs/development/formats/take-folder.md`.
- **`TakeSaver`** writes each newly kept take on a thread of its own. A kept
  take is an immutable `shared_ptr<const Take>`, so nothing is locked but the
  queue. A take loaded from the library carries its `libraryFolder`, and is
  never saved again.
- **`BackgroundWork`** runs the library's other disk work, one job at a time:
  listing (`LibraryListing`, with a disposable song index cache), loading a
  take, and Add Songs. Each job hands a function back to the message thread.
- **The shell** owns one of each, after `takeRecorder`, and the
  `LibraryWindow` (`shell/ui/library/`), which shows what it is given and asks
  the shell for everything else. Reviewing a saved take publishes its own score
  through `ScoreImportState::apply` and gives the take to
  `TakeRecorder::keep`. No tool reaches the library.
- **`--test-control` uses a scratch library** in the temporary folder, emptied
  at every state and removed at exit, so a capture never touches the user's.
- **The library folder is a local setting** (`library.folder`), which no
  `.ptsettings` bundle carries.

## Search

One search over the application (the `everything-search` change), opened from
the magnifying glass in the title strip or Ctrl+K.

- **The index is Tantivy**, in the Rust crate `src/search`, behind a C
  interface of a dozen functions (`src/platform/search/SearchIndexFfi.h`).
  CMake builds it through Corrosion (`tools/cmake/Native.cmake`), as part of
  the one Rust static library, `src/native`.
  `search::SearchIndex` is the only caller: a JUCE-free RAII wrapper that
  replaces a kind's documents and returns hits as plain structs.
- **It lives in memory** and is rebuilt from the application's state when the
  search opens. There is no file on disk to version or to go stale.
- **Documents have a kind**: setting, tool, command, workspace, song, take,
  lyric or bar. `src/application/search/SearchCatalogue` makes each kind's
  documents in the interface language:
  - Settings' controls come from the catalogue's keys
    (`settings.<panel>.<name>`), not from the window;
  - the score's lyric phrases and bars come from the JUCE-free
    `platform/search/ScoreSearch.h`.
- **The shell** (`shell/ui/search/`) owns the index, the `SearchPopup`
  overlay and the Ctrl+K listener on the window, and acts on a chosen hit by
  its kind. A setting goes through `SettingsWindow::reveal`, which finds the
  control by its words and rings it.
- **Threads:** the index is built and queried on the message thread
  (milliseconds for a few thousand documents). The library's songs and takes
  are listed on `libraryWork` and replaced when they arrive. No tool reaches
  the index.

## Media keys

The play, pause and stop buttons of a keyboard, a headset or the desktop's own
media controls (the `media-keys` change).

- **Rust speaks to the system** (`src/native`, through `souvlaki`): MPRIS on
  Linux, the media transport controls on Windows, the Now Playing centre on
  macOS. `platform/mediakeys/SystemControls` is the only caller, and an
  interface, so tests never take the keys of the machine they run on.
- **`MediaKeyActions.h`** (JUCE-free) holds every rule: a button and the clock's
  state in, an action out.
- **`MediaKeys`** registers and withdraws, tells the system only what changed,
  and queues each button to the message thread. The system may call from any
  thread, never the audio thread.
- **`MediaKeyFollower`** (`shell/state/following/`) joins it to `PracticeClock`.
  It is registered only while a score is open and Settings → Practice →
  Respond to media keys is on. The shell declares it after the clock and the
  score.
- **An instance driven by a harness never registers**: `startMediaKeys` is not
  called under `--test-control` or a UI validation scenario.
- **Failure is quiet.** With no session bus the application logs one line and
  runs without media keys.

## Evaluation

What a take is judged by lives in `src/platform/evaluation/`. It is JUCE-free
and runs after a take, never during one: on a worker thread that
`take::TakeRecorder` starts when a take is kept. The worker reads only the kept
take, which is immutable. Only what the take covered is judged, from its start
tick to the frame it stopped at (`attacksInTake`).

- **Onset timing** (the archived `onset-timing` change):
  - the score's expected attacks for one part;
  - onsets from the keyboard's note-ons, or from the microphone by spectral
    flux;
  - a dynamic-programming alignment of the two, in order;
  - a verdict for each attack: early, on time, late or absent, in
    milliseconds and beats, with a tempo-scaled tolerance.

  `judgeTake(take, part)` is the entry point.
- **Note matching** (the archived `note-matching` change) compares pitches
  within the moments onset timing matched. Each written note is correct,
  wrong (keeping what was played), missed, or not judged for pitch when the
  evidence has none: a chord from the microphone. Every played note left over
  is extra, and a pairing with an equally good alternative is marked ambiguous.
  `judgeNotes(take, part)` runs all three passes.
- **Sung pitch** (the archived `sung-pitch-judging` change):
  - `PitchContour` runs YIN over a microphone take's audio, once per take, and
    gives each frame a frequency and a confidence.
  - `Intonation` judges each single sung note that timing matched. The note's
    frames are split into attack, sustain and release. The sure sustain frames
    are folded by octaves, and their median in cents against the written pitch,
    at the take's own `referenceHz`, decides the verdict: in tune, sharp or flat
    by the tolerance, wrong when it is nearer another note, or uncertain with
    too few sure frames.
  - `TakeEvidence` carries the onsets and the contour, found once, to every
    part `bestPartFor` tries.
  - The tolerance is `practice.inTuneCents`, held by the recorder
    (`setIntonation`), which judges the review again when it changes.
- **Take review** (the archived `take-review` change):
  - `bestPartFor` judges a take against every part of its score, finding its
    onsets once, and picks the part with the most correct notes and on-time
    moments.
  - `reviewRows` turns a report into the Take Review tool's list.
  - The recorder holds the review: the take, its part and its report.
  - The Score View marks it through `engraving/ReviewMarks` (JUCE-free, placed
    by part and `NoteRef`, as the cursor finds its notes).
  - The Take Review tool (`src/features/review`) lists it. Both listen for
    `takesChanged`, so they cannot disagree.

Presentation is not ownership. `DockedToolPanel` and `ToolWindow` hold a tool's
chrome, never the tool, which is what lets a tool move between docked and
floating without its analysis restarting or its audio registration dropping.

### Settings

A tool serialises its own settings through `ToolComponent::captureSettings` and
`applySettings`, exchanging an opaque `ToolSettingsPayload` the shell never
interprets. The catalog declares the version; a stored payload at any other
version is discarded and the tool starts at its defaults, so a tool may change
its format freely at the cost of one restore falling back.

Two exceptions remain where the shell still names a tool, both deliberate:
presets are a tuner concept with no general form in the contract, and the stored
`.ptsettings` schema predates the registry and names three tools in fixed
fields. `applyLegacyToolState`/`captureLegacyToolState` in
`MainComponentSettings.cpp` are the single adapter between that schema and the
id-keyed runtime.

## Score model

`src/platform/score` holds the normalized, engraving-independent representation
of a score: parts, measures, voices, notes, chords, rests, pitches with their
notated spelling *and* their sounding MIDI number, clef/key/time changes, tempo
and dynamic directions, and lyric syllables. `src/platform/score/musicxml`
imports MusicXML into it. Nothing here draws anything.

It sits in `platform` rather than `features` because four consumers read it —
the engraved renderer, the score tool, playback, and the session file — across
at least two feature directories, and a `src/features/*` tool may not reach into
another's internals.

Three of those consumers now exist: the shell's Open Score command, which
imports a file and publishes the result; the Target Note tool, which reads one
note out of it as text; and the Score View tool, which draws it. Drawing lives
in `src/features/score/engraving` — a JUCE-free layout pass producing a
`ScoreLayout` of glyphs with positions in staff spaces — and is documented in
[`notation-engraving.md`](notation-engraving.md). No coordinate reaches the
model: invariant 10 is why the layout exists at all.

### Ownership and immutability

A score is a tree of value types assembled by `ScoreBuilder` and then **frozen**.
`build()` applies every model invariant, repairing violations and recording a
diagnostic for each, and hands back `std::shared_ptr<const Score>`.

`const` is the enforcement mechanism, not a convention. A score is fully built
before it is first shared and is never mutated afterwards, so any number of
readers on any number of threads need no lock and no consumer can mutate a score
another consumer is mid-way through reading. A single owner holds the current
score — the application shell today, the session when #39 lands — and everything
else holds a `shared_ptr<const Score>` copy, so a score stays alive as long as
any reader is using it even if the owner swaps in a different one.

### Who owns the current score, and how it is loaded

`MainComponent` owns one `ScoreImportState`
(`src/application/shell/ui/score/ScoreImportState.h`), which holds the current
`std::shared_ptr<const Score>` and hands it out **by value**. It is declared
before `liveTools`, alongside `audioInputService` and `appLookAndFeel`, so that
a tool reading the current score cannot outlive it — the same reverse-order
destruction argument that governs the audio services.

`ScoreImportState` is JUCE-free and carries one rule worth stating here: a
**failed** import leaves the current score exactly as it was. Closing the score
a user already has open because a second file turned out to be malformed would
be worse than the malformed file.

The load path is the File menu's Open Score command →
`juce::FileChooser` → `ScoreImportJob` (a `juce::Thread`) →
`importMusicXmlFile` → `juce::MessageManager::callAsync` back to
`MainComponent::finishScoreImport`. One import runs at a time; a second request
brings the import window forward rather than starting or cancelling anything.
The window shows the summary `ScoreImportSummary` produces, for a success and a
failure alike, and draws no notation.

Violations are always **a repair plus a diagnostic, never a throw**. A score
arrives from a stranger's file, so "this file is wrong" has to produce something
a musician can still practise with. The trade is explicit: the resulting score is
complete and self-consistent, but no longer a faithful transcription, and the
diagnostic is what says so.

### Import runs on a background thread

Reading, decompressing, and parsing a score is unbounded work with file I/O. It
cannot run on the message thread without freezing the UI. `importMusicXmlFile`
and `importMusicXmlDocument` are plain functions on the caller's thread: they
start no threads, hold no global state, and touch nothing outside their
arguments, so they are testable synchronously and safe to call from a background
thread without further coordination.

### The audio thread never touches a score

Not even to read it. This is a hard rule, stated before any code exists that
could violate it.

A `shared_ptr` copy is a lock-free but *contended* atomic refcount write, and the
score is pointer-chasing over heap nodes with unpredictable cache behaviour.
Neither belongs in a callback that must be bounded, and both would violate the
[audio-thread boundary](#audio-thread-boundary) above.

When playback arrives (#35–#38), the message thread must flatten the score into
a preallocated, POD, contiguous event array and publish that to the audio thread
— the same shape `AudioSampleFifo` already uses to get data across the boundary
in the other direction. The model is designed so that nobody is ever tempted to
read it from a callback because it looked convenient.

### Time

Every duration and position is in **integer ticks at 3840 per quarter note**,
fixed score-wide. 3840 is `2^8 x 15`, so it divides exactly by 2, 3, and 5 —
every power of two up to a 256th note, plus triplets and quintuplets, land on an
integer tick. Source units (`<divisions>`) are rescaled on import, and a
conversion that is not exact emits a diagnostic rather than drifting silently.

`TempoMap` converts between ticks and seconds. It is deliberately standalone —
it knows nothing of `Score`, `Part`, or `Measure` — because #34's MIDI timeline
is a separate model that shares this one time base rather than reinventing it.

See [the supported MusicXML subset](../formats/musicxml-subset.md) for what the
importer reads and what it drops.

## Tuner pipeline

The tuner:

1. copies recent microphone samples into a fixed analysis window
2. calculates RMS input level
3. estimates pitch using zero-padded FFT normalized autocorrelation
4. converts frequency to a fractional MIDI-note value
5. averages and eases the result to reduce visual jitter
6. applies note-switch hysteresis, so the displayed note does not chatter
7. stores recent values for the history graph

The FFT reduces each analysis frame from quadratic to `O(N log N)` work while
preserving the tuner's original peak selection and normalization. Its scratch
buffers are preallocated, and the timer skips analysis when no new microphone
samples have arrived.

The user can display the result as a history graph, horizontal bar, or meter.

## Spectrogram pipeline

The spectrogram:

1. reads one FFT-sized block from its FIFO
2. applies a Hann window
3. performs a frequency-only FFT
4. maps magnitudes to decibels
5. draws a new logarithmically spaced frequency column
6. shifts the existing image left to create a scrolling display

The rendered color mapping differs between light and dark themes, so the graph
remains legible in either appearance.
