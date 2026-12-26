import React from 'react';

/** Phones are sold as 8, 12 or 16 GB but report a little less, so name the size to look for. */
export const soldAs = bytes => [4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128].find(size => size * 2 ** 30 >= bytes) ?? Math.ceil(bytes / 2 ** 30);
const gigabytes = (bytes, language) => new Intl.NumberFormat(language, { maximumFractionDigits: 1 }).format(bytes / 2 ** 30);
export const tooSmall = entry => Boolean(entry?.memory?.thisDeviceBytes) && entry.memory.thisDeviceBytes < entry.memory.deviceBytes;

/** What a model needs, shown before a download of several GB. */
export default function ModelRequirements({ entry, accepted, onAccept, t, language }) {
  return <>
    {entry.memory && <div className="space-y-1">
      <h3 className="font-semibold">{t('content.memory.heading')}</h3>
      <p>{t('content.memory.needs', { device: soldAs(entry.memory.deviceBytes), free: gigabytes(entry.memory.freeBytes, language) })}</p>
      {tooSmall(entry) && <p role="status" className="rounded border border-amber-300 bg-amber-50 p-3">
        {t('content.memory.tooSmall', { memory: gigabytes(entry.memory.thisDeviceBytes, language) })}</p>}
    </div>}
    {entry.terms === 'medgemma' && <div className="space-y-2 rounded border border-amber-300 bg-amber-50 p-3" data-testid="model-terms">
      <h3 className="font-semibold">{t('medgemma.heading')}</h3>
      <p>{t('medgemma.warning')}</p><p>{t('medgemma.english')}</p><p>{t('medgemma.rules')}</p>
      <a className="underline" href="/assets/medgemma-NOTICE.txt">{t('medgemma.terms')}</a>
      <label className="flex items-start gap-2"><input type="checkbox" className="mt-1" checked={accepted} onChange={event => onAccept(event.target.checked)} />{t('medgemma.accept')}</label>
    </div>}
  </>;
}
