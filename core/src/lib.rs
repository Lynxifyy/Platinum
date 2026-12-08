//! Platinum's Rust core.
//!
//! The C++ shim owns everything that touches Android, the game process and the Mod Menu. This
//! crate owns the decisions: what a module is, what its settings are, which profile is active,
//! what period the frame pacer should ask for, when an attack input may pass, and what the frame
//! statistics say. Keeping that logic here means it is tested on a host with `cargo test` instead
//! of only on a phone.
//!
//! The whole surface is re-exported through [`ffi`]; nothing else is part of the ABI.

pub mod catalog;
pub mod cps;
pub mod ffi;
pub mod pacing;
pub mod profiles;
pub mod stats;
pub mod store;
pub mod targets;

pub use catalog::MODULES;
pub use targets::TARGETS;
