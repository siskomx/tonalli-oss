import React from 'react';
import { renderToStaticMarkup } from 'react-dom/server';
import { expect, test } from 'vitest';
import ContentSelector from '../../src/features/content/ContentSelector.jsx';
import Credits from '../../src/features/content/Credits.jsx';
import { searchLibrary } from '../../src/features/content/credits.js';
import { createTranslator } from '../../src/locales/index.js';

const book = (id, language, title, extra) => ({ id, language, title, kind: 'zim', version: '1', bytes: 5, installedVersion: null,
  installedReadable: null, fit: { level: 'good', reason: null, neededBytes: 6 }, author: 'Wikipedia', license: 'CC BY-SA',
  source: 'https://es.wikipedia.org/', description: null, ...extra });
const ids = list => list.map(entry => entry.id);

test('library search ignores accents and capitals, needs every word and respects the language', () => {
  const entries = [book('kiwix-a', 'es', 'Matemáticas básicas'), book('kiwix-b', 'es', 'Historia', { description: 'Matemáticas antiguas' }), book('kiwix-c', 'en', 'Matematicas')];
  expect(ids(searchLibrary(entries, 'MATEMATICAS', 'es'))).toEqual(['kiwix-a', 'kiwix-b']);
  expect(ids(searchLibrary(entries, 'matemáticas historia', 'all'))).toEqual(['kiwix-b']);
  expect(ids(searchLibrary(entries, '', 'en'))).toEqual(['kiwix-c']);
});

test('library books stay apart from the chosen ones and are shown a page at a time', () => {
  const many = Array.from({ length: 60 }, (_, index) => book(`kiwix-${index}`, 'es', `Libro ${index}`));
  const html = renderToStaticMarkup(<ContentSelector entries={[book('chosen', 'es', 'Elegido'), ...many]} selectedId={null} onSelect={() => {}} t={createTranslator('es')} language="es" />);
  const [chosen, library] = html.split('Biblioteca de Kiwix');
  expect(chosen).toContain('Elegido');
  expect(chosen).not.toContain('Libro 0');
  expect(library).toContain('Libros encontrados: 60');
  expect(library.match(/aria-pressed/g)).toHaveLength(24);
  expect(library).toContain('Mostrar más');
});

test('credits name the author, the site and the license, or say that the license must be checked', () => {
  const t = createTranslator('en');
  const html = renderToStaticMarkup(<Credits entry={book('a', 'es', 'A')} t={t} />);
  for (const text of ['By Wikipedia', 'es.wikipedia.org', 'CC BY-SA', 'Kiwix']) expect(html).toContain(text);
  expect(renderToStaticMarkup(<Credits entry={book('a', 'es', 'A', { license: null })} t={t} />)).toContain('check the original site');
  expect(renderToStaticMarkup(<Credits entry={undefined} t={t} />)).toBe('');
});
