//! Step D's test script: proves a Rust script loads, calls the engine, and hot reloads.

use std::sync::atomic::{AtomicU32, Ordering};

// The engine's functions (ScriptRuntime.cpp registers them under the "hephaestian" import module)
#[link(wasm_import_module = "hephaestian")]
unsafe extern "C" {
    #[link_name = "log"]
    fn host_log(text: *const u8, length_in_bytes: u32);
}

/// Writes a line to the engine's log.
fn log(text: &str) {
    // SAFETY: the pointer and length describe a valid UTF-8 string in our own memory; the engine only reads it.
    unsafe { host_log(text.as_ptr(), text.len() as u32) }
}

/// Lives in the script's own memory: a hot reload starts it over from 0 (state that must survive goes in components).
static TICK_COUNT: AtomicU32 = AtomicU32::new(0);

#[unsafe(export_name = "onStart")]
pub extern "C" fn on_start() {
    log("Hello from Rust!");
}

#[unsafe(export_name = "onTick")]
pub extern "C" fn on_tick() {
    let tick_count = TICK_COUNT.fetch_add(1, Ordering::Relaxed) + 1;
    if tick_count % 120 == 0 {
        log(&format!("{tick_count} ticks so far"));
    }
}