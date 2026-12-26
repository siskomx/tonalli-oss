//! Runtime policy for AI, cache sizes and indexing concurrency; never app access.

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum RamTier {
    Lite,
    Standard,
    Reference,
}

/// Below this, AI is refused where the platform policy says so.
pub const LITE_BELOW: u64 = 13 * (1 << 30) / 2;

/// Classifies RAM reported in bytes; this never decides whether the app may launch.
pub fn tier_for(total_ram_bytes: u64) -> RamTier {
    const GIB: u64 = 1 << 30;
    match total_ram_bytes {
        bytes if bytes < LITE_BELOW => RamTier::Lite,
        bytes if bytes < 13 * GIB => RamTier::Standard,
        _ => RamTier::Reference,
    }
}
