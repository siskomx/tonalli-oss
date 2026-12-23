import en from './en.json';
import es from './es.json';

// Visitors on another device have no saved preferences here, so their choice stays in their browser.
const storageKey = 'tonalli-language';
export const chosenLanguage = value => value === 'en' || value === 'es' ? value : null;
export function browserLanguage() { try { return chosenLanguage(localStorage.getItem(storageKey)); } catch { return null; } }
export function saveBrowserLanguage(value) {
  try { if (value) localStorage.setItem(storageKey, value); else localStorage.removeItem(storageKey); } catch {}
}

export function resolveLanguage(languages = globalThis.navigator?.languages || []) {
  for (const language of languages) {
    const short = language.toLowerCase().split('-')[0];
    if (short === 'en' || short === 'es') return short;
  }
  return 'en';
}

export function createTranslator(language, catalogs = { en, es }) {
  const selected = catalogs[language] || catalogs.en;
  return (key, values = {}) => (selected[key] ?? catalogs.en[key] ?? key)
    .replace(/\{(\w+)\}/g, (placeholder, name) => String(values[name] ?? placeholder));
}
