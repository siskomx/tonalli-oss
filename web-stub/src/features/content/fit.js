/** How the app describes what suits this device: { level: 'good' | 'tight' | 'no', reason, neededBytes }. */
const reasons = { good: [null], tight: ['storage', 'search'], no: ['storage', 'memory'] };
export const fitValid = value => value !== null && typeof value === 'object' && Object.keys(value).length === 3
  && Object.hasOwn(reasons, value.level) && reasons[value.level].includes(value.reason)
  && Number.isSafeInteger(value.neededBytes) && value.neededBytes >= 0;
export const fitLabel = fit => fit.level === 'good' ? 'fit.good' : `fit.${fit.level}.${fit.reason}`;
const upToDate = entry => entry.installedVersion !== null && entry.installedVersion === entry.version && entry.installedReadable === true;
/** Null when there is nothing left to download or the app cannot tell. */
export const entryFit = entry => upToDate(entry) ? null : entry.fit;
/** Catalog order is kept inside each group. */
export const groupByFit = entries => ({
  suitable: entries.filter(entry => entryFit(entry)?.level !== 'no'),
  unsuitable: entries.filter(entry => entryFit(entry)?.level === 'no'),
});
