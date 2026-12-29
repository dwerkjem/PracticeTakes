//! The application's Rust, as one static library (see Cargo.toml).

pub mod media_keys;

// Linked for its C functions, which nothing in Rust calls.
pub use practice_takes_search as search;
