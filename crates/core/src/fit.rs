//! Whether a book, model or map suits this device. Advice shown before a download: the storage and
//! memory checks made when it is stored or started stay authoritative.

use serde::Serialize;

/// Devices slow down or warn when almost full, so less than this left over is called tight.
const COMFORTABLE_FREE: u64 = 2 << 30;
const MARGIN: u64 = 1 << 20;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum Level {
    Good,
    Tight,
    No,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct Fit {
    pub level: Level,
    /// What limits it: `memory`, `storage`, or `search` when only the search index lacks room.
    pub reason: Option<&'static str>,
    /// Storage to have free, including the search index of a book.
    pub needed_bytes: u64,
}

fn fit(level: Level, reason: Option<&'static str>, needed_bytes: u64) -> Fit {
    Fit {
        level,
        reason,
        needed_bytes,
    }
}

/// `needed` is the most storage used at any moment, `kept` what stays used afterwards.
pub fn storage(needed: u64, kept: u64, available: u64) -> Fit {
    if available < needed {
        fit(Level::No, Some("storage"), needed)
    } else if available - kept.min(available) < COMFORTABLE_FREE {
        fit(Level::Tight, Some("storage"), needed)
    } else {
        fit(Level::Good, None, needed)
    }
}

/// Indexes of our catalog's books measured 7 to 27% of the book, so allow 30%.
pub fn book(bytes: u64, available: u64) -> Fit {
    let file = bytes.saturating_add(MARGIN);
    let needed = file.saturating_add(bytes / 10 * 3);
    match storage(needed, needed, available) {
        short if short.level == Level::No && available >= file => {
            fit(Level::Tight, Some("search"), needed)
        }
        other => other,
    }
}

/// `memory` is this device's total and what the model needs a device to have, when both are known.
pub fn model(bytes: u64, available: u64, memory: Option<(u64, u64)>) -> Fit {
    let needed = bytes.saturating_add(MARGIN);
    match memory {
        Some((device, wanted)) if device < wanted => fit(Level::No, Some("memory"), needed),
        _ => storage(needed, bytes, available),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    const GB: u64 = 1 << 30;

    #[test]
    fn a_book_that_fits_without_its_index_is_tight_not_refused() {
        assert_eq!(book(10 * GB, 40 * GB).level, Level::Good);
        assert_eq!(book(10 * GB, 14 * GB).reason, Some("storage"));
        let short = book(10 * GB, 11 * GB);
        assert_eq!((short.level, short.reason), (Level::Tight, Some("search")));
        let full = book(10 * GB, 9 * GB);
        assert_eq!((full.level, full.reason), (Level::No, Some("storage")));
    }

    #[test]
    fn memory_is_reported_before_storage_because_space_can_be_freed() {
        let small = model(5 * GB, GB, Some((12 * GB, 14 * GB)));
        assert_eq!((small.level, small.reason), (Level::No, Some("memory")));
        assert_eq!(
            model(5 * GB, 50 * GB, Some((16 * GB, 14 * GB))).level,
            Level::Good
        );
        assert_eq!(model(5 * GB, 50 * GB, None).level, Level::Good);
    }
}
