const library = 'kiwix-';
/** Items the project chose are shown as cards; the rest of the Kiwix library is found by searching. */
export const splitLibrary = entries => ({
  chosen: entries.filter(entry => !entry.id.startsWith(library)),
  library: entries.filter(entry => entry.id.startsWith(library)),
});
const plain = value => (value || '').normalize('NFD').replace(/\p{M}/gu, '').toLowerCase();
/** Every word must appear in the title, the description, the author or the ID; accents and capitals are ignored. */
export function searchLibrary(entries, query, language) {
  const words = plain(query).split(/\s+/).filter(Boolean);
  return entries.filter(entry => (language === 'all' || entry.language === language)
    && words.every(word => plain(`${entry.title} ${entry.description || ''} ${entry.author || ''} ${entry.id}`).includes(word)));
}
export const site = source => source.replace(/^https:\/\//, '').replace(/\/$/, '');
