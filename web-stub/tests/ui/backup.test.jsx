import { expect, it, vi } from 'vitest';
import { createBackupClient, isBackupName, localDate, secretField } from '../../src/features/files/backup.js';

it('recognises backup files by name, including system copies', () => {
  expect(['tonalli-backup-2026-12-23.zip', 'tonalli-backup-2026-12-23 (1).ZIP'].every(isBackupName)).toBe(true);
  expect(isBackupName('photos.zip')).toBe(false);
});
it('uses the local day and tells a recovery key from a passphrase', () => {
  expect(localDate(new Date(2026, 0, 5, 23, 59))).toBe('2026-01-05');
  expect(secretField('')).toEqual({});
  expect(secretField(' my words ')).toEqual({ passphrase: ' my words ' });
  expect(secretField(` ${'aB'.repeat(32)} `)).toEqual({ recovery_key: 'aB'.repeat(32) });
});
it('sends the second passphrase only when given and reports the Core error', async () => {
  const fetcher = vi.fn(async () => new Response('{"error":"current_password"}', { status: 409 }));
  const client = createBackupClient('csrf', 'token', fetcher);
  await expect(client.restore('id', 'one', '')).rejects.toMatchObject({ message: 'current_password', status: 409 });
  expect(JSON.parse(fetcher.mock.calls[0][1].body)).toEqual({ id: 'id', passphrase: 'one' });
});
