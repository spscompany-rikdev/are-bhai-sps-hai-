//! SPS VPN for the browser (parity with the Python browser's `sps_vpn.py`).
//!
//! browser  ->  local SOCKS5 gateway (127.0.0.1)  ->  upstream:  direct | your SOCKS5 / HTTP proxy | WireGuard (wireproxy) | Tor
//!
//! * Only the browser's traffic is tunnelled. Local and private addresses never go through the VPN.
//! * Kill switch: when a tunnel is expected but down, the gateway refuses every connection instead of leaking the real IP.
//! * No server is bundled or promised. The user adds a WireGuard config, a proxy of their own, or uses Tor.
//! * Helper programs (wireproxy, tor) are looked for next to the program, in the profile folder and on PATH, and are downloaded
//!   once from their official release when missing.
//!
//! All of it is safe Rust (std only). The only network traffic of this crate is this gateway on 127.0.0.1 and what it forwards.
pub mod fetch;
pub mod gateway;
pub mod helper;
pub mod manager;
pub mod profile;
pub mod proto;

use std::sync::{Mutex, MutexGuard};

/// Locks a mutex; a thread that panicked while holding it must not take the whole browser down.
pub(crate) fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|poisoned| poisoned.into_inner())
}
