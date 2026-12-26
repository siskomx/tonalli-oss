import React from 'react';
import { renderToStaticMarkup } from 'react-dom/server';
import { MemoryRouter } from 'react-router-dom';
import { expect, test } from 'vitest';
import { AppContext } from '../../src/app/context.js';
import Translate, { LANGUAGES } from '../../src/features/translate/Translate.jsx';
import { createTranslator } from '../../src/locales/index.js';

const render = language => renderToStaticMarkup(<MemoryRouter><AppContext.Provider value={{ csrf: 'csrf', language, canGetContent: true,
  t: createTranslator(language), bindRoute: () => ({ markReady() {} }) }}><Translate /></AppContext.Provider></MemoryRouter>);

test('the screen warns about mistakes, names every language and starts from the reader\'s language', () => {
  const english = render('en'), spanish = render('es');
  expect(english).toContain('Translations can be wrong');
  expect(spanish).toContain('Las traducciones pueden tener errores');
  expect(english).toMatch(/<option value="es" selected="">Spanish/);
  expect(spanish).toMatch(/<option value="en" selected="">Inglés/);
  expect(english.match(/<option/g)).toHaveLength(LANGUAGES.length);
  for (const html of [english, spanish]) {
    expect(html).not.toContain('translate.');
    expect(html).toMatch(/<button type="submit"[^>]*disabled=""/);
  }
});
