import React from 'react';
import { MemoryRouter, Link } from 'react-router-dom';
import { renderToStaticMarkup } from 'react-dom/server';
import { expect, test } from 'vitest';
import ActiveDownloads from '../../src/features/content/ActiveDownloads.jsx';
import { createTranslator } from '../../src/locales/index.js';

const job = { id: 'j1', entryId: 'medicine', state: 'paused', downloadedBytes: 1, totalBytes: 100, verifiedBytes: 0, errorCode: null };
const render = (change, language = 'en') => renderToStaticMarkup(<MemoryRouter><ActiveDownloads jobs={[{ ...job, ...change }]} titles={{}}
  onAction={() => {}} networkLink={<Link to="/settings?tab=updates">link</Link>} t={createTranslator(language)} language={language} /></MemoryRouter>);

test('a download without a permitted connection says why and links to the choice', () => {
  expect(render({ errorCode: 'waiting_wifi' })).toContain('no Wi-Fi or network cable');
  expect(render({ errorCode: 'waiting_wifi' }, 'es')).toContain('no hay Wi-Fi ni cable de red');
  expect(render({ state: 'queued' })).toContain('/settings?tab=updates');
  expect(render({})).not.toContain('/settings?tab=updates');
});
