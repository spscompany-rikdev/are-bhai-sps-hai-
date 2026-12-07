//! SPS Safety core. All logic is safe Rust; `unsafe` exists only in `ffi.rs` (C string handling).
//! Everything runs locally. The only network traffic is the local VPN gateway (`vpn`), which forwards what the browser sends.
pub mod download;
pub mod fileutil;
pub mod ffi;
pub mod hostcheck;
pub mod json;
pub mod punycode;
pub mod settings;

pub use hostcheck::{analyze_host, is_financial, page_check, registrable, Level, PageCheck, Severity};
pub mod update;
pub mod blocker;
pub mod vault;
pub mod filter;
pub mod lockdown;
pub mod sandbox;
pub mod wireguard;
pub mod support;
pub mod secret;
pub mod vaultlock;
pub mod vaultkey;
pub mod pin;
pub mod safeplayer;
pub mod pwcheck;
pub mod policy;
pub mod scan;
pub mod vaultapi;
pub mod vpn;
