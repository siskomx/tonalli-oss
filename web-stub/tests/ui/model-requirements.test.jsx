import React from 'react';
import { renderToStaticMarkup } from 'react-dom/server';
import { expect, test } from 'vitest';
import ModelRequirements, { soldAs, tooSmall } from '../../src/features/content/ModelRequirements.jsx';
import { createTranslator } from '../../src/locales/index.js';

const GB = 2 ** 30;
const model = { id: 'medgemma-2-e4b-q4-k-m', kind: 'model', terms: 'medgemma', memory: { deviceBytes: 13.84 * GB, freeBytes: 7.92 * GB, thisDeviceBytes: 11.2 * GB } };
const render = (entry, language = 'en') => renderToStaticMarkup(<ModelRequirements entry={entry} accepted={false} onAccept={() => {}}
  t={createTranslator(language)} language={language} />);

test('a health model states its memory needs, its limits and its terms in both languages', () => {
  const html = render(model);
  expect(html).toContain('16 GB of memory or more');
  expect(html).toContain('7.9 GB free');
  expect(html).toContain('it has 11.2 GB');
  expect(html).toContain('not a doctor');
  expect(html).toContain('/assets/medgemma-NOTICE.txt');
  expect(render(model, 'es')).toContain('Esto no es un médico');
});

test('memory is compared with the exact need, not the size on the box', () => {
  expect(soldAs(7.3 * GB)).toBe(8);
  expect(tooSmall(model)).toBe(true);
  expect(tooSmall({ ...model, memory: { ...model.memory, thisDeviceBytes: 15 * GB } })).toBe(false);
  expect(tooSmall({ ...model, memory: { ...model.memory, thisDeviceBytes: null } })).toBe(false);
  expect(tooSmall({ id: 'book', memory: null })).toBe(false);
  expect(render({ id: 'book', memory: null, terms: null })).toBe('');
});

test('the lighter health model names the dangerous answers it gave, in both languages', () => {
  const light = { ...model, id: 'medgemma-1-5-4b-q4-k-m', memory: null };
  const english = render(light), spanish = render(light, 'es');
  for (const text of ['dangerous answers', 'The usual maximum is 1 gram', 'small child', 'rabies', 'I will not use it for medicine doses']) expect(english).toContain(text);
  for (const text of ['respuestas peligrosas', 'El máximo habitual es 1 gramo', 'niño pequeño', 'rabia', 'no lo usaré para dosis de medicinas']) expect(spanish).toContain(text);
  expect(render(model)).not.toContain('dangerous answers');
  expect(render(model)).toContain('did not mention rabies');
});
