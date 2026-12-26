use crate::fit::{self, Fit};
use serde::Serialize;

pub(super) const SPARE: u64 = 64 * 1024 * 1024;

/// Sizes measured on 2026-12-26 with the shipped extractor. They grow slowly with OpenStreetMap;
/// "Check download size" gives the exact figure. Detailed maps of the United States (17.2 GB) and
/// Canada (15.6 GB) are left out: preparing them takes about 0.9 and 2.3 GB of memory.
const OPTIONS: [(&str, u8, u64, u64); 7] = [
    ("mx", 8, 4_739_802, 4_916_409),
    ("mx", 12, 141_114_373, 148_066_447),
    ("mx", 15, 1_249_550_944, 1_307_824_884),
    ("us", 8, 52_295_771, 54_788_832),
    ("us", 12, 1_729_292_680, 1_814_079_433),
    ("ca", 8, 96_400_192, 101_133_628),
    ("ca", 12, 2_253_047_720, 2_362_431_385),
];

#[derive(Clone, Copy, Debug, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct MapOption {
    pub id: &'static str,
    pub zoom: u8,
    /// Approximate size of the finished map.
    pub bytes: u64,
    pub fit: Fit,
}

pub(super) fn offered(id: &str, zoom: u8) -> bool {
    OPTIONS
        .iter()
        .any(|option| option.0 == id && option.1 == zoom)
}

pub(super) fn all(available: u64) -> Vec<MapOption> {
    OPTIONS
        .iter()
        .map(|&(id, zoom, bytes, transfer)| MapOption {
            id,
            zoom,
            bytes,
            // Downloaded pieces are kept until the finished map is written.
            fit: fit::storage(bytes + transfer + SPARE, bytes, available),
        })
        .collect()
}
