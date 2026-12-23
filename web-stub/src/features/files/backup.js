const recoveryKey = /^[0-9a-f]{64}$/i;
// Matches "tonalli-backup-2026-12-23.zip" and the "(1)" copies systems make. Core checks the content.
export const isBackupName = name => /^tonalli-backup-.*\.zip$/i.test(name);
export function localDate(now = new Date()) {
  return [now.getFullYear(), now.getMonth() + 1, now.getDate()].map(part => String(part).padStart(2, '0')).join('-');
}
/** People may type either secret in the same box. */
export function secretField(secret) {
  if (!secret) return {};
  return recoveryKey.test(secret.trim()) ? { recovery_key: secret.trim() } : { passphrase: secret };
}
export function createBackupClient(csrf, token, fetcher = globalThis.fetch) {
  async function post(path, body) {
    const response = await fetcher(`/api/backup${path}`, { method: 'POST', credentials: 'same-origin', cache: 'no-store',
      headers: { 'Content-Type': 'application/json', 'X-Tonalli-Csrf': csrf, 'X-Tonalli-Admin': token }, body: JSON.stringify(body) });
    const value = await response.json().catch(() => ({}));
    if (!response.ok) throw Object.assign(new Error(value.error || 'files_unavailable'), { status: response.status });
    return value;
  }
  return {
    create: () => post('', { date: localDate() }),
    restore: (id, secret, current) => post('/restore', { id, ...secretField(secret), ...(current ? { current_passphrase: current } : {}) }),
  };
}
