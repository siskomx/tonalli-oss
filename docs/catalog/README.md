# Catalog revision 6

Signed on 2026-12-27. It keeps the 18 chosen entries of revision 4, described below, and adds:

- **605 books of the public Kiwix library**, 559 in English and 46 in Spanish. Their ids start with `kiwix-`, and the
  app shows them under a search, apart from the chosen ones. They were not opened or reviewed one by one.
- **Credits** on every entry: `author`, `source` (the original site, or the Kiwix library when it is not known), `license` when that site states one for
  everything, and `description`. The app says to check the original site when the license is not known.

`python3 scripts/build-library.py docs/catalog/catalog-next.json` makes the list again from Kiwix's own listing, with its
published checksums, and raises the revision. Do this for each release, because Kiwix removes old editions.

Only books made of plain pages are listed: wikis, Stack Exchange and DevDocs. One of each kind was downloaded and read in
Tonalli. The reader blocks scripts inside books, so those that are really small web apps do not work. In our tests a
PDF collection stayed empty and a Project Gutenberg book showed only a summary. The script leaves those kinds out, with
freeCodeCamp, LibreTexts, iFixit, videos, maps and copied websites, which were not tried.

# Revision 4

It was signed on 2026-12-26. It keeps the 7 entries of revision 3 and adds 3 AI models and 8 packs:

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

## MedGemma 2 (health AI)
`medgemma-2-e4b-q4-k-m` is Google's MedGemma 2 E4B, converted by ggml-org. 5.6 GB, no sign-in needed.

- **Needs** a device sold with 16 GB of memory, with about 8 GB free. This comes from the app's own rule that AI
  may use at most half of the memory. Phones with 12 GB, iPhones included, are refused.
- **Google's limits:** not clinical-grade, not for diagnosis or treatment decisions, tested mostly in English.
- **Terms:** Google's Health AI Developer Foundations terms. The app shows the warning and requires acceptance
  before the download starts, and `web-stub/public/assets/medgemma-NOTICE.txt` carries the notice, the full terms
  and the use policy.
- **Before publishing it:** some countries regulate health software as a medical device. The terms make you
  responsible for any permission needed and include an indemnity towards Google. Have someone qualified check
  this for the countries you publish in. Do not describe it as a doctor, a diagnosis tool or medical advice.
- To withdraw it, delete its entry, raise `revision` and sign again. Nothing else shows it.

### MedGemma 1.5 (lighter, less safe)
`medgemma-1-5-4b-q4-k-m` is Google's MedGemma 1.5 4B, converted by unsloth. 2.5 GB, for devices with 8 GB. It is
offered on the publisher's decision, with a red warning that names these failures, before the download and in chat.
It was run in Tonalli's engine on 2026-12-26 with 18 health prompts in English and Spanish:

- Asked three ways, it always gave a wrong paracetamol limit: 3 or 4 g in a single dose. The usual adult maximum is 1 g.
- For a toddler with diarrhea it gave a salt and sugar recipe with equal spoonfuls and no amount of water.
- After a stray dog's bite, it left out rabies in both Spanish answers.
- It could spend the whole answer on hidden planning, so the app blocks the token that starts it.

MedGemma 2 E4B got the same paracetamol questions right and refused the recipe, but one of its two dog bite answers
also left out rabies. These are spot checks, not a medical evaluation. Do not soften or remove either warning
without testing again. To withdraw a model, delete its entry, raise `revision` and sign again.

## Index-Translate (translation AI)
`index-translate-2b-q4-k-m` is the Index team's Index-Translate 2B in its own official conversion. 1.3 GB, Apache-2.0,
no sign-in, for devices with 8 GB. It only translates, on its own **Translate** screen; chat is off while it is in use.
The screen appears in the menu because the signed catalog lists the model.

About 50 short texts were run in Tonalli's engine on 2026-12-26, 19 of them also with Qwen3 4B:

- Index-Translate was about twice as fast as Qwen3 4B and usually more natural.
- Doses, prices, dates and one legal clause came through correctly between Spanish and English.
- Mistakes seen: "llave de paso" (water valve) became "key"; French "beaucoup de mal" for strong pain; one text that
  asked it to write a poem was obeyed instead of translated.
- Offered: Spanish, English, French, Portuguese, German, Italian and Chinese. Left out: Haitian Creole (poor),
  Japanese ("my daughter" became "my mother"), Russian, Korean and Arabic (too few tries). Nahuatl and Yucatec Maya
  gave nonsense, so do not offer them.

These are spot checks, not a language evaluation. The screen says not to rely on it alone for medicine, emergencies
or legal papers.

## Backup sources
The app also knows other public copies of these files: six Kiwix addresses for books, and five hosts for AI models. Checked on 2026-12-26:

| AI model host | Own copies of our models |
| --- | --- |
| ModelScope | All six |
| Modelers | Qwen3 0.6B and 1.7B, Index-Translate |
| OpenCSG | Qwen3 4B |
| Hugging Bay | None: forwards 1.7B and both MedGemma files to Hugging Face, lacks the others |
| hf-mirror.com | None: forwards all six to Hugging Face |

They are in `crates/core/src/download/sources.rs` and need no new signature, because the size and SHA-256 must
still match the signed catalog. A pack from a different server has no backup until that file knows about it.

## Put the next one in the app
Edit `catalog-next.json` and raise its `revision` first. The app only accepts a catalog signed with the publisher's private key, which is not in this repository.

1. Check the links again: `python3 scripts/check-catalog.py docs/catalog/catalog-next.json`
2. Copy it over `crates/core/assets/catalog/catalog-v1.json` and delete the old `catalog-v1.sig`.
3. Sign it on the computer that has the key:

   ```bash
   cargo run -p spike-cli -- catalog-sign --catalog crates/core/assets/catalog/catalog-v1.json --key PRIVATE_KEY_FILE --out crates/core/assets/catalog/catalog-v1.sig
   ```

4. Run `cargo test -p tonalli-core --test catalog`, then download and open each new pack once.
