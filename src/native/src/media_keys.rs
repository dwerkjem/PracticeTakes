//! The system's media controls behind a C interface
//! (openspec/changes/media-keys): the buttons on a keyboard or headset come in,
//! the open score's title and state go out.
//!
//! The interface is declared for C++ in `src/platform/mediakeys/MediaKeysFfi.h`
//! and names none of `souvlaki`'s types, so replacing that crate changes this
//! file alone. Nothing here may unwind into C++, so every entry point catches a
//! panic and reports failure instead.

use std::ffi::{c_char, c_int, c_void, CStr};
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::sync::{Arc, Mutex, PoisonError};
use std::time::Duration;

use souvlaki::{
    MediaControlEvent, MediaControls, MediaMetadata, MediaPlayback, MediaPosition, PlatformConfig,
    SeekDirection,
};

/// What was pressed. The numbers are the C interface's.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
#[repr(C)]
enum Key {
    Play = 0,
    Pause = 1,
    Toggle = 2,
    Stop = 3,
    Next = 4,
    Previous = 5,
    /// To a number of seconds from the start.
    SeekTo = 6,
    /// By a number of seconds, negative for backwards.
    SeekBy = 7,
    Raise = 8,
    Quit = 9,
}

/// Called with a key and its seconds, on a thread of the system's choosing.
pub type KeyHandler = extern "C" fn(context: *mut c_void, key: c_int, seconds: f64);

struct Receiver {
    handler: KeyHandler,
    context: *mut c_void,
}

// SAFETY: the context is only ever handed back to the handler, which the header
// requires to accept a call from any thread.
unsafe impl Send for Receiver {}

/// The application's registration with the system's media controls.
pub struct MediaKeys {
    controls: MediaControls,
    /// Emptied before the registration goes. A system may still be delivering
    /// a key at that moment, and it must find nobody rather than a C++ object
    /// that has been destroyed.
    receiver: Arc<Mutex<Option<Receiver>>>,
}

/// The key an event stands for, or none for one the application has no use for.
fn key_of(event: MediaControlEvent) -> Option<(Key, f64)> {
    Some(match event {
        MediaControlEvent::Play => (Key::Play, 0.0),
        MediaControlEvent::Pause => (Key::Pause, 0.0),
        MediaControlEvent::Toggle => (Key::Toggle, 0.0),
        MediaControlEvent::Stop => (Key::Stop, 0.0),
        MediaControlEvent::Next => (Key::Next, 0.0),
        MediaControlEvent::Previous => (Key::Previous, 0.0),
        // Fast-forward and rewind, which say no distance: a bar, as next and
        // previous are.
        MediaControlEvent::Seek(SeekDirection::Forward) => (Key::Next, 0.0),
        MediaControlEvent::Seek(SeekDirection::Backward) => (Key::Previous, 0.0),
        MediaControlEvent::SeekBy(SeekDirection::Forward, by) => (Key::SeekBy, by.as_secs_f64()),
        MediaControlEvent::SeekBy(SeekDirection::Backward, by) => (Key::SeekBy, -by.as_secs_f64()),
        MediaControlEvent::SetPosition(MediaPosition(to)) => (Key::SeekTo, to.as_secs_f64()),
        MediaControlEvent::Raise => (Key::Raise, 0.0),
        MediaControlEvent::Quit => (Key::Quit, 0.0),
        _ => return None,
    })
}

/// A duration from C++: none for a negative or meaningless one.
fn duration(seconds: f64) -> Duration {
    Duration::try_from_secs_f64(seconds).unwrap_or_default()
}

fn playback(status: c_int, seconds: f64) -> MediaPlayback {
    let progress = Some(MediaPosition(duration(seconds)));
    match status {
        2 => MediaPlayback::Playing { progress },
        1 => MediaPlayback::Paused { progress },
        _ => MediaPlayback::Stopped,
    }
}

fn text<'a>(pointer: *const c_char) -> &'a str {
    if pointer.is_null() {
        return "";
    }
    // SAFETY: the caller passes a NUL-terminated string that outlives the
    // call, as the header requires.
    unsafe { CStr::from_ptr(pointer) }.to_str().unwrap_or("")
}

fn guarded<T>(fallback: T, body: impl FnOnce() -> T) -> T {
    catch_unwind(AssertUnwindSafe(body)).unwrap_or(fallback)
}

/// Register as a media player. `window` is the main window's native handle,
/// which Windows needs and the others ignore. Null if the system refuses; on
/// Linux the session bus is reached on another thread, so a refusal there shows
/// as the next `pt_media_keys_set_*` failing.
#[no_mangle]
pub extern "C" fn pt_media_keys_attach(
    bus_name: *const c_char,
    display_name: *const c_char,
    window: *mut c_void,
    handler: KeyHandler,
    context: *mut c_void,
) -> *mut MediaKeys {
    guarded(std::ptr::null_mut(), || {
        let config = PlatformConfig {
            dbus_name: text(bus_name),
            display_name: text(display_name),
            hwnd: (!window.is_null()).then_some(window),
        };
        let Ok(mut controls) = MediaControls::new(config) else {
            return std::ptr::null_mut();
        };
        let receiver = Arc::new(Mutex::new(Some(Receiver { handler, context })));
        let shared = Arc::clone(&receiver);
        let attached = controls.attach(move |event| {
            let receiver = shared.lock().unwrap_or_else(PoisonError::into_inner);
            if let (Some(receiver), Some((key, seconds))) = (receiver.as_ref(), key_of(event)) {
                (receiver.handler)(receiver.context, key as c_int, seconds);
            }
        });
        match attached {
            Ok(()) => Box::into_raw(Box::new(MediaKeys { controls, receiver })),
            Err(_) => std::ptr::null_mut(),
        }
    })
}

/// What is open. An empty composer is left out. False if the system is not
/// there to be told.
///
/// # Safety
/// `keys` is null or came from `pt_media_keys_attach` and is not yet detached.
#[no_mangle]
pub unsafe extern "C" fn pt_media_keys_set_score(
    keys: *mut MediaKeys,
    title: *const c_char,
    composer: *const c_char,
    length_seconds: f64,
) -> bool {
    // SAFETY: as above.
    let Some(keys) = (unsafe { keys.as_mut() }) else {
        return false;
    };
    guarded(false, || {
        let composer = text(composer);
        keys.controls
            .set_metadata(MediaMetadata {
                title: Some(text(title)),
                artist: (!composer.is_empty()).then_some(composer),
                duration: Some(duration(length_seconds)),
                ..Default::default()
            })
            .is_ok()
    })
}

/// Stopped (0), paused (1) or playing (2), and where. False if the system is
/// not there to be told.
///
/// # Safety
/// `keys` is null or came from `pt_media_keys_attach` and is not yet detached.
#[no_mangle]
pub unsafe extern "C" fn pt_media_keys_set_playback(
    keys: *mut MediaKeys,
    status: c_int,
    position_seconds: f64,
) -> bool {
    // SAFETY: as above.
    let Some(keys) = (unsafe { keys.as_mut() }) else {
        return false;
    };
    guarded(false, || {
        keys.controls
            .set_playback(playback(status, position_seconds))
            .is_ok()
    })
}

/// Leave the system's media controls. The handler is not called again once this
/// returns.
///
/// # Safety
/// `keys` is null or came from `pt_media_keys_attach` and is not yet detached.
#[no_mangle]
pub unsafe extern "C" fn pt_media_keys_detach(keys: *mut MediaKeys) {
    if keys.is_null() {
        return;
    }
    // SAFETY: as above.
    let mut keys = unsafe { Box::from_raw(keys) };
    keys.receiver
        .lock()
        .unwrap_or_else(PoisonError::into_inner)
        .take();
    guarded((), || {
        keys.controls.detach().ok();
        drop(keys);
    });
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn every_button_has_its_key() {
        for (event, key) in [
            (MediaControlEvent::Play, Key::Play),
            (MediaControlEvent::Pause, Key::Pause),
            (MediaControlEvent::Toggle, Key::Toggle),
            (MediaControlEvent::Stop, Key::Stop),
            (MediaControlEvent::Next, Key::Next),
            (MediaControlEvent::Previous, Key::Previous),
            (MediaControlEvent::Raise, Key::Raise),
            (MediaControlEvent::Quit, Key::Quit),
        ] {
            assert_eq!(key_of(event), Some((key, 0.0)));
        }
    }

    #[test]
    fn a_seek_carries_its_seconds_and_direction() {
        let by = Duration::from_millis(2500);
        assert_eq!(
            key_of(MediaControlEvent::SeekBy(SeekDirection::Backward, by)),
            Some((Key::SeekBy, -2.5))
        );
        assert_eq!(
            key_of(MediaControlEvent::SetPosition(MediaPosition(by))),
            Some((Key::SeekTo, 2.5))
        );
    }

    #[test]
    fn the_volume_and_files_are_not_ours() {
        assert_eq!(key_of(MediaControlEvent::SetVolume(0.5)), None);
        assert_eq!(key_of(MediaControlEvent::OpenUri("file:///x".into())), None);
    }

    #[test]
    fn a_position_that_means_nothing_is_the_start() {
        for seconds in [-1.0, f64::NAN, f64::INFINITY] {
            assert_eq!(duration(seconds), Duration::ZERO);
        }
        assert_eq!(playback(0, 3.0), MediaPlayback::Stopped);
    }

    #[test]
    fn a_missing_registration_is_reported_not_followed() {
        let none = std::ptr::null_mut();
        // SAFETY: null is allowed.
        unsafe {
            assert!(!pt_media_keys_set_score(
                none,
                c"A".as_ptr(),
                c"B".as_ptr(),
                1.0
            ));
            assert!(!pt_media_keys_set_playback(none, 2, 0.0));
            pt_media_keys_detach(none);
        }
    }
}
