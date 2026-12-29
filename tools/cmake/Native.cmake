# The application's Rust, as one static library, `practice_takes_native`, linked
# into both targets: the search index (src/search,
# openspec/changes/archive/2026-11-10-everything-search), which wraps Tantivy,
# and the media keys (openspec/changes/media-keys). One library because each
# Rust static library carries its own copy of Rust's standard library, and two
# in one program can clash.
#
# Corrosion drives Cargo from CMake: it builds the crate for the target CMake
# configured, and names the system libraries Rust's standard library needs on
# each platform, which a hand-written custom command would have to restate.
#
# A Rust toolchain (cargo and rustc, 1.87 or newer) is therefore a build
# requirement on every platform, as a C++ compiler is; GitHub's runners ship
# one. The crates' dependencies are locked by src/native/Cargo.lock and fetched
# from crates.io at build time, as JUCE is fetched from GitHub.
FetchContent_Declare(
    Corrosion
    GIT_REPOSITORY https://github.com/corrosion-rs/corrosion.git
    GIT_TAG 1499b14e4906a2890f5cee1547c8848db261753d # v0.6.1
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(Corrosion)

# Always the release profile: Tantivy unoptimised is many times slower, and the
# library is built once per configuration, not edited alongside the C++. LOCKED,
# so a build never quietly takes newer crates than Cargo.lock names.
corrosion_import_crate(
    MANIFEST_PATH "${CMAKE_CURRENT_SOURCE_DIR}/src/native/Cargo.toml"
    CRATES practice_takes_native
    CRATE_TYPES staticlib
    PROFILE release
    LOCKED
)

# Corrosion names what Rust's standard library links, not what a crate in it
# does: the media keys speak to macOS's Now Playing centre.
if(APPLE)
    target_link_libraries(practice_takes_native
        INTERFACE
            "-framework MediaPlayer"
            "-framework AppKit"
            "-framework CoreGraphics"
            "-framework Foundation"
            objc
    )
endif()
