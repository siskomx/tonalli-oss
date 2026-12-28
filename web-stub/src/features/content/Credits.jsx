import React from 'react';
import { site } from './credits.js';

/** Who made the content, where it comes from and how it may be used. The address is text: nothing is opened from here. */
export default function Credits({ entry, t }) {
  if (!entry?.source) return null;
  return <div className="text-sm text-text-secondary">
    {entry.description && <p className="mb-2">{entry.description}</p>}
    <p>{entry.author && `${t('content.credit.author', { author: entry.author })} · `}{site(entry.source)}</p>
    <p>{entry.license ? t('content.credit.license', { license: entry.license }) : t('content.credit.unknown')}</p>
    {entry.kind === 'zim' && <p>{t('content.credit.kiwix')}</p>}
  </div>;
}
