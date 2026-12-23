//! Native menus and messages follow the system language, like the shared UI: Spanish or English.
use std::sync::OnceLock;

pub fn tr(english: &'static str, spanish: &'static str) -> &'static str {
    static SPANISH: OnceLock<bool> = OnceLock::new();
    if *SPANISH.get_or_init(system_is_spanish) {
        spanish
    } else {
        english
    }
}

#[cfg(windows)]
fn system_is_spanish() -> bool {
    const LANG_SPANISH: u16 = 0x0a;
    // SAFETY: takes no arguments and only reads the user's display language.
    let language = unsafe { windows_sys::Win32::Globalization::GetUserDefaultUILanguage() };
    language & 0x3ff == LANG_SPANISH
}

#[cfg(not(windows))]
fn system_is_spanish() -> bool {
    ["LC_ALL", "LC_MESSAGES", "LANG"]
        .iter()
        .find_map(|name| std::env::var(name).ok().filter(|value| !value.is_empty()))
        .is_some_and(|value| value.to_ascii_lowercase().starts_with("es"))
}
