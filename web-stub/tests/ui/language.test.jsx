import { it, expect } from 'vitest';
import { chosenLanguage, createTranslator, resolveLanguage } from '../../src/locales/index.js';
import en from '../../src/locales/en.json';
import es from '../../src/locales/es.json';

it('accepts only the two offered languages and otherwise follows the device', () => {
  expect(chosenLanguage('es')).toBe('es');
  for (const value of [undefined, null, '', 'fr', 'ES']) expect(chosenLanguage(value)).toBe(null);
  expect(chosenLanguage(undefined) || resolveLanguage(['es-MX', 'en-US'])).toBe('es');
});

it('has every label in both languages', () => {
  expect(Object.keys(es).sort()).toEqual(Object.keys(en).sort());
  expect(createTranslator('es')('nav.group.read')).toBe('Leer y explorar');
});
