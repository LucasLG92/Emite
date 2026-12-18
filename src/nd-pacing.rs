#![no_std]

// Apply an energy override only to the teaching preset, once per session.
#[no_mangle]
pub extern "C" fn nd_power_profile(selected: u32, battery: u32, enabled: u32) -> u32 {
    if selected == 2 && battery != 0 && enabled != 0 { 1 } else { selected }
}

#[no_mangle]
pub extern "C" fn nd_pacing_interval(profile: u32, repeated: u32) -> u64 {
    // Nanoseconds, with tolerance for 29.97 fps timestamps. Never renumber PTS.
    match (profile, repeated != 0) {
        (1, _) => 65_000_000,
        (2, true) => 66_000_000,
        (5, true) => 32_000_000,
        _ => 0,
    }
}

// Keep network feedback independent: a still slide limits the applied rate,
// but never raises the negotiated rate or overrides congestion control.
#[no_mangle]
pub extern "C" fn nd_content_rate(network_kbps: u32, still: u32) -> u32 {
    if still != 0 { network_kbps.min(2500) } else { network_kbps }
}
