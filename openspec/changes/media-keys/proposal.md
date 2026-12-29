## Why

The play, pause and stop buttons on a keyboard or headset do nothing in
Practice Takes. Someone practising has their hands on an instrument, often away
from the screen, and those are the buttons in reach. Every other player on the
computer answers to them. The maintainer asked for them (2026-12-28).

## What Changes

- **Media keys drive the practice clock**, whether or not the application is in
  front. Play/pause and stop do exactly what the control strip's buttons do.
  Next and previous move one bar.
- **The desktop shows what is open.** Its media controls (the panel applet and
  lock screen in KDE and GNOME, the Windows overlay, the macOS Now Playing
  panel) show the score's title and composer, and whether it is playing.
- **Only while a score is open.** With none open, the application is not a
  player, and the keys go to whatever else is playing.
- **A setting**, Settings → Practice → **Respond to media keys**, on by default.

Not included: shortcuts typed on the keyboard for play, record, stop and loop
(issue #373), recording from a media key, and volume.

## Capabilities

### New Capabilities
- `media-keys`: which system media buttons the application answers, what each
  does, what it shows the desktop, and when it is a player at all.

### Modified Capabilities
- `settings-transfer`: the new setting travels in a `.ptsettings` bundle.

## Impact

- **New dependency**: the Rust crate `souvlaki` 0.9.3 (MIT), which speaks to
  each platform's media controls. The minimum Rust version goes from 1.86 to
  1.87. See design.md decision 1.
- **New**: `src/platform/mediakeys`, and a Rust crate that builds this and the
  search index into one static library.
- **Changed**: the shell joins the keys to `PracticeClock`; `AppSettings` and
  Settings → Practice gain the switch.
- **Audio thread**: not involved. A key is handled on the message thread, as a
  click on the control strip is.
- **Privacy**: while a score is open its title and composer are readable by
  other programs in the user's session, and may show on the lock screen. That is
  how every media player behaves, and the setting turns it off.
