import React from 'react';
import { renderToStaticMarkup } from 'react-dom/server';
import { expect, test } from 'vitest';
import ContentSelector from '../../src/features/content/ContentSelector.jsx';
import { fitLabel, fitValid } from '../../src/features/content/fit.js';
import { createTranslator } from '../../src/locales/index.js';

const item = (id, level, reason, extra) => ({ id, title: id, kind: 'zim', language: 'es', version: '1', bytes: 5, installedVersion: null,
  installedReadable: null, fit: { level, reason, neededBytes: 6 }, ...extra });

test('what the device cannot use is listed apart, with the reason, in both languages', () => {
  const entries = [item('huge', 'no', 'storage'), item('small', 'good', null), item('brain', 'no', 'memory'), item('close', 'tight', 'search'),
    item('have', 'no', 'storage', { installedVersion: '1', installedReadable: true })];
  const render = language => renderToStaticMarkup(<ContentSelector entries={entries} selectedId={null} onSelect={() => {}} t={createTranslator(language)} language={language} />);
  const [suitable, unsuitable] = render('en').split('Not suitable for this device right now');
  for (const text of ['small', 'close', 'have', 'Fits this device', 'no room for search']) expect(suitable).toContain(text);
  expect(suitable).not.toContain('Not enough');
  for (const text of ['huge', 'brain', 'Not enough space', 'Not enough memory']) expect(unsuitable).toContain(text);
  expect(render('es')).toContain('No apto para este dispositivo por ahora');
});

test('every accepted classification has a label', () => {
  for (const [level, reason] of [['good', null], ['tight', 'storage'], ['tight', 'search'], ['no', 'storage'], ['no', 'memory']]) {
    const fit = { level, reason, neededBytes: 1 };
    expect(fitValid(fit)).toBe(true);
    for (const language of ['en', 'es']) expect(createTranslator(language)(fitLabel(fit))).not.toBe(fitLabel(fit));
  }
  expect(fitValid({ level: 'no', reason: null, neededBytes: 1 })).toBe(false);
});
