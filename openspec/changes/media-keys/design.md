## Context

The control strip (`TransportStrip`) drives `transport::PracticeClock` through
`togglePlay` and `stop`. Nothing else starts or stops it, and the application
handles no media key.

A key press does not simply reach the focused window. On Linux the desktop takes
the media keys and calls the current player over D-Bus (MPRIS); on Windows and
macOS an application has to register its media controls with the system. JUCE
does none of this: on desktop platforms it names `playKey` and `stopKey` but
does not register for them.

## Decisions

### 1. `souvlaki`, through the Rust build the search index already has

One crate covers MPRIS, the Windows media controls and the macOS Now Playing
centre. The build already compiles a Rust crate behind a small C interface.

- **Its `zbus` backend on Linux**, which is written in Rust. The default backend
  needs the D-Bus library's headers at build time and adds a package dependency.
  Its README calls the default more stable, so task 1.1 tried `zbus` on the KDE
  desktop first (2026-12-28): every button arrived, the title, composer and
  length showed, and the name was gone once it left. `zbus` it is.
- **Pinned exactly**, as Tantivy is. An incompatible 1.0 is being written, so
  only our own C interface may name the crate's types.

*Rejected:* writing it ourselves. That is three native implementations, one in
Objective-C++, for behaviour the crate already has. *Rejected:* JUCE key
presses, which would work only in the focused window, if the desktop passed the
key on at all.

### 2. One Rust static library, not two

Each Rust static library carries its own copy of Rust's standard library, and
linking two into one program can clash. So `src/search` becomes an ordinary
crate, and a new crate that depends on it and on the media keys is the only one
built as a static library. `SearchIndex` and its C interface do not change. That
crate is `src/native`, and is also the workspace: one lock file and one release
profile for both.

### 3. The rules are JUCE-free; the shell joins them to the clock

`src/platform/mediakeys` holds:

- `MediaKeyActions.h`, JUCE-free: a key and the clock's state in, an action out,
  or nothing. Every rule in the spec is asserted here.
- `MediaKeys`, which owns the system registration and hands each key to the
  message thread. The crate reports keys on a thread of its own on Linux, so
  they go through a small queue and an `AsyncUpdater`.

The shell owns one `MediaKeys`, declared after `practiceClock` so that it goes
first. `transport` does not learn that keys exist.

### 4. A key does what the button on screen does

There is no second meaning to learn, and no separate rule for a take being
recorded or played back: the clock already decides both. While a take is
recorded, next and previous do nothing, because the clock ignores seeking then.
No media key starts a recording, so a knocked headset cannot.

### 5. Next and previous move one bar

A score has no next track, and those buttons would otherwise be dead. A bar is
the unit a player steps by. Previous goes to the start of the current bar when
it is more than a beat in, and to the bar before otherwise, as music players do
with tracks. Two edges, settled while building: next does nothing in the last
bar, rather than going back to its start, and neither does anything during a
count-in, which is not in a bar yet.

### 6. A player only while a score is open

Registering takes the keys from another player, so the application registers
when a score opens and withdraws when none is open or the setting is off. The
control strip is shown by the same rule.

### 7. State is sent when it changes, not as it moves

Title, composer, length and playing/paused/stopped go out when one changes, and
the position with them and after a seek. The desktop counts on from there.
Nothing is sent sixty times a second. Times are as heard: at half tempo the
score is twice as long.

The crate tells the desktop that the application can be sought in, raised and
quit, and offers no way to say otherwise. So those work rather than being dead
controls: the desktop's position slider seeks the clock, "raise" brings the
window forward, and "quit" does what the window's close button does. The volume
is ignored.

The crate sends no position with "stopped", so after next or previous while
stopped the desktop still shows the start until Play. The score itself has
moved.

### 8. Failing quietly

No session bus or a refused registration leaves the application working without
media keys, with one line in the log. It is not tried again until the setting is
turned off and on, or the application restarts.

On Linux the crate connects on its own thread and does not say when that fails.
The next thing the application tells it fails instead, and that is when the line
is logged.

The bus name ends in the process's number, as MPRIS asks, so a second instance
is a second player rather than one refused the name.

### 9. Captures and tests register nothing

A `--test-control` instance never registers, so a capture run cannot take the
maintainer's media keys. Tests cover the rules and the queue. The registration
itself is checked by hand on each platform.

## Risks / Trade-offs

- **A young version of the crate**: 0.9.3 is from October 2026. The exact pin
  and the narrow C interface keep a replacement cheap.
- **More to compile**: `zbus` brings an async stack. On its own the
  crate and what it needs, 71 crates, took 57 seconds with two jobs on the
  maintainer's machine, once per clean build.
- **A thread that wakes a hundred times a second** while a score is open on
  Linux: the crate polls its queue rather than waiting on it. It does almost
  nothing each time, and is gone when no score is open.
- **Windows needs the window's handle**, so registration waits until the main
  window exists.

## Settled by the maintainer (2026-12-28)

- The new dependency is accepted (decision 1).
- Next and previous move one bar (decision 5).
