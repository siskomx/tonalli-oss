//! Other public hosts of the same files. A copy is only ever accepted with the catalog's exact size
//! and SHA-256, so a host can fail or be out of date but cannot change what is installed.

const KIWIX: &str = "https://ftp.nluug.nl/pub/kiwix/zim/";
const KIWIX_COPIES: [&str; 6] = [
    // The project's own address: it redirects to a mirror near the reader.
    "https://download.kiwix.org/zim/",
    "https://mirror.accum.se/mirror/kiwix.org/zim/",
    "https://ftp.fau.de/kiwix/zim/",
    "https://mirrors.dotsrc.org/kiwix/zim/",
    "https://dumps.wikimedia.org/kiwix/zim/",
    "https://ftpmirror.your.org/pub/kiwix/zim/",
];

/// Same paths as Hugging Face. They often forward to its servers, so they mainly help where the
/// main address is blocked or down; the hosts that keep their own copies are tried before them.
const HUGGING_FACE_MIRRORS: [&str; 2] = ["https://hf.huggingbay.xyz/", "https://hf-mirror.com/"];

/// The catalog address first, then its known copies.
pub fn sources(url: &str) -> Vec<String> {
    let mut all = vec![url.to_owned()];
    if let Some(path) = url.strip_prefix(KIWIX) {
        all.extend(KIWIX_COPIES.iter().map(|base| format!("{base}{path}")));
    } else if let Some(path) = url.strip_prefix("https://huggingface.co/") {
        // owner/repository/resolve/revision/file. ModelScope names its branch "master".
        let parts: Vec<_> = path.split('/').collect();
        if let [owner, repository, "resolve", _, file] = parts[..] {
            all.push(format!(
                "https://modelscope.cn/models/{owner}/{repository}/resolve/master/{file}"
            ));
            // Both keep their own copies, but only of some models.
            all.push(format!(
                "https://modelers.cn/coderepo/web/v1/file/{owner}/{repository}/main/media/{file}"
            ));
            all.push(format!(
                "https://hub.opencsg.com/hf/{owner}/{repository}/resolve/main/{file}"
            ));
            all.extend(
                HUGGING_FACE_MIRRORS
                    .iter()
                    .map(|base| format!("{base}{path}")),
            );
        }
    }
    all
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn catalog_addresses_have_copies_and_other_addresses_do_not() {
        for entry in crate::catalog::Catalog::bundled().unwrap().entries() {
            let all = sources(&entry.url);
            assert_eq!(all[0], entry.url);
            assert!(all.len() > 1, "{}", entry.id);
            let file = entry.url.rsplit('/').next();
            assert!(all.iter().all(|url| url.starts_with("https://")
                && url.rsplit('/').next() == file
                && reqwest::Url::parse(url).is_ok()));
        }
        assert_eq!(sources("https://example.org/a.zim").len(), 1);
    }
}
