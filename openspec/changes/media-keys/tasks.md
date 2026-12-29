## 1. The system's media controls

- [ ] 1.1 Try `souvlaki` with `zbus` on the KDE desktop: play/pause, stop, next
      and previous arrive, and the title shows. Record the added build time and
      the backend chosen in design.md.
- [ ] 1.2 One Rust static library holding the search index and the media keys,
      with the C interface. Rust 1.87 in the build documents and CI.

## 2. The rules

- [ ] 2.1 `MediaKeyActions.h`, JUCE-free: each key against the clock's state,
      bars included. Tests.
- [ ] 2.2 `MediaKeys`: register, withdraw, state out, keys in through the queue
      to the message thread, failure logged once. Tests with a stand-in for the
      system.

## 3. The shell

- [ ] 3.1 Join `MediaKeys` to `PracticeClock` and the open score; never under
      `--test-control`.
- [ ] 3.2 Settings → Practice → Respond to media keys: `AppSettings`, the
      `.ptsettings` codec, strings by key, settings search. Tests.

## 4. Docs and checks

- [ ] 4.1 The wiki (Getting Started and Features), ARCHITECTURE.md.
- [ ] 4.2 A `status:ready-for-human` issue: media keys on a real keyboard and
      headset, on Windows and macOS.
