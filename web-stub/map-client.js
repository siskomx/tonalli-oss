/** Name shown for an installed map. The detail level tells two maps of the same country apart. */
export function mapTitle(pack, t, imported) {
  const country = /^(?:country-)?(mx|us|ca)(?:-|$)/.exec(pack.id)?.[1];
  if (!country) return imported || t('map.mapFile');
  const name = t(`map.country.${country}`);
  return [8, 12, 15].includes(pack.max_zoom) ? `${name} (${t(`map.level.${pack.max_zoom}`)})` : name;
}

export async function loadInstalledMaps(csrf, fetcher = globalThis.fetch) {
  const response = await fetcher('/api/maps', {
    credentials: 'same-origin', cache: 'no-store',
    headers: { Accept: 'application/json', 'X-Tonalli-Csrf': csrf },
  });
  if (!response.ok) throw new Error(`Installed map request failed (${response.status})`);
  const result = await response.json();
  if (!Array.isArray(result.packs)) throw new Error('Invalid installed map inventory');
  return result.packs;
}
