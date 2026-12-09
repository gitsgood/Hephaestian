//! A test script: says hello for each entity it starts on, and counts the ticks it runs.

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

/// One copy of the script runs every entity using it, so this counts the ticks of all of them together. It lives in
/// the script's own memory: a hot reload starts it over from 0 (state that must survive goes in components).
static ON_TICK_CALL_COUNT: AtomicU32 = AtomicU32::new(0);

/// Called once per entity, on the first tick it has this script.
#[unsafe(export_name = "onStart")]
pub extern "C" fn on_start(entity: u64) {
    log(&format!("Hello from Rust, entity {entity:016x}!"));
}

/// Called every simulation tick, for each entity using this script.
#[unsafe(export_name = "onTick")]
pub extern "C" fn on_tick(_entity: u64) {
    let call_count = ON_TICK_CALL_COUNT.fetch_add(1, Ordering::Relaxed) + 1;
    if call_count % 240 == 0 {
        log(&format!("{call_count} onTick calls so far (every entity using this script)"));
    }
}