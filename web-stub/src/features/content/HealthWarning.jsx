import React from 'react';
import classNames from '../../ui/classNames.js';

/** MedGemma 1.5 gave dangerous answers when it was tried, so its warning says which ones. */
export const isLightHealthModel = id => typeof id === 'string' && id.startsWith('medgemma-1-5-');

export default function HealthWarning({ id, t }) {
  const light = isLightHealthModel(id);
  return <div role="note" data-testid="health-warning" className={classNames('space-y-2 rounded border p-3',
    light ? 'border-red-400 bg-red-50 text-red-950' : 'border-amber-300 bg-amber-50')}>
    <p><strong>{t('medgemma.heading')}</strong> {t('medgemma.warning')} {t('medgemma.english')}</p>
    {light ? <><p className="font-semibold">{t('medgemma.light.heading')}</p>
      <ul className="list-disc space-y-1 pl-5">{['dose', 'child', 'bite'].map(key => <li key={key}>{t(`medgemma.light.${key}`)}</li>)}</ul>
      <p className="font-semibold">{t('medgemma.light.never')}</p></> : <p>{t('medgemma.tested')}</p>}
  </div>;
}
