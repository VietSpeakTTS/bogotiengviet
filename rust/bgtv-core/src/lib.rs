//! Platform-independent core of the Vietnamese input method: a 1:1 Rust port of `src/core`.
//! No platform, storage, network or COM dependencies. Text is handled as `Vec<char>`
//! (Unicode scalars), matching `std::u32string` in the C++ sources.
#![forbid(unsafe_code)]

pub mod composer;
pub mod converter;
pub mod coordinator;
pub mod engine;
mod json_util;
pub mod lexicon;
pub mod profiles;
pub mod snapshot;
pub mod teacher_style;
pub mod vn_text;

pub use composer::*;
pub use coordinator::*;
pub use engine::*;
pub use profiles::*;
pub use snapshot::*;
pub use teacher_style::*;

/// `U"..."` helper: string literal -> `Vec<char>`.
pub fn u32s(s: &str) -> Vec<char> {
    s.chars().collect()
}
