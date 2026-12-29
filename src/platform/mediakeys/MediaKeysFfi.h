#pragma once

// The C interface of the media keys in the Rust crate src/native
// (openspec/changes/media-keys). Declared here, by hand, to match
// src/native/src/media_keys.rs; SystemControls.cpp is the only caller.
//
// Strings are NUL-terminated UTF-8 that need only last the call. Keys and
// statuses are numbered as mediakeys::Key and mediakeys::PlayState are. Nothing
// here throws or unwinds.
extern "C"
{
    struct PtMediaKeys;

    // Called from any thread.
    using PtMediaKeyHandler = void (*)(void* context, int key, double seconds);

    PtMediaKeys* pt_media_keys_attach(
        const char* bus_name,
        const char* display_name,
        void* window,
        PtMediaKeyHandler handler,
        void* context);
    bool pt_media_keys_set_score(
        PtMediaKeys* keys,
        const char* title,
        const char* composer,
        double length_seconds);
    bool pt_media_keys_set_playback(PtMediaKeys* keys, int status, double position_seconds);

    // The handler is not called again once this returns.
    void pt_media_keys_detach(PtMediaKeys* keys);
}
