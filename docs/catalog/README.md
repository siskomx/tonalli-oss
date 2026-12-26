# Next catalog

`catalog-next.json` is a proposal, **not used by the app yet**. It keeps the 7 current entries and adds 8 packs:

| Pack | Language | Size |
| --- | --- | --- |
| Wikipedia en español: lo más leído (sin imágenes) | Spanish | 1.2 GB |
| Wikipedia en español completa (sin imágenes) | Spanish | 13 GB |
| Medicina (Wikipedia en español) | Spanish | 470 MB |
| Vikidia: enciclopedia para niños | Spanish | 134 MB |
| Wikilibros: libros y manuales de estudio | Spanish | 93 MB |
| Matemáticas (Wikipedia en español) | Spanish | 105 MB |
| Wikiviajes: guías de viaje | Spanish | 153 MB |
| Wikipedia in Simple English | English | 1.1 GB |

Sizes and checksums match those Kiwix publishes. Vikidia and Wikilibros were downloaded and opened in Tonalli; the
other new packs have not been opened yet. There is no
dedicated first-aid pack: none in Spanish was found in the Kiwix folders checked, and the medical pack is an
encyclopedia, not first-aid advice.

## Backup sources
The app also knows other public copies of these files: four Kiwix addresses for books and ModelScope for AI models.
They are in `crates/core/src/download/sources.rs` and need no new signature, because the size and SHA-256 must
still match the signed catalog. A pack from a different server has no backup until that file knows about it.

## Put it in the app
The app only accepts a catalog signed with the publisher's private key, which is not in this repository.

1. Check the links again: `python3 scripts/check-catalog.py docs/catalog/catalog-next.json`
2. Copy it over `crates/core/assets/catalog/catalog-v1.json` and delete the old `catalog-v1.sig`.
3. Sign it on the computer that has the key:

   ```bash
   cargo run -p spike-cli -- catalog-sign --catalog crates/core/assets/catalog/catalog-v1.json --key PRIVATE_KEY_FILE --out crates/core/assets/catalog/catalog-v1.sig
   ```

4. Run `cargo test -p tonalli-core --test catalog`, then download and open each new pack once.
