import React, { useEffect, useMemo, useRef, useState } from 'react';
import { useApp } from '../../app/context.js';
import { nativeShell } from '../../app/AppLayout.jsx';
import { createBackupClient } from './backup.js';

const known = new Set(['not_backup', 'backup_damaged', 'backup_newer', 'backup_password', 'current_password', 'recovery_required', 'notes_unavailable', 'notes_locked', 'storage_full']);

/** `restoring` is the backup file chosen in the list below, or null. */
export default function Backup({ token, busy, setBusy, restoring, onClose, onChanged, onLocked }) {
  const { csrf, t } = useApp();
  const client = useMemo(() => createBackupClient(csrf, token), [csrf, token]);
  const [created, setCreated] = useState(null), [result, setResult] = useState(null), [error, setError] = useState('');
  const [secret, setSecret] = useState(''), [current, setCurrent] = useState(''), [askCurrent, setAskCurrent] = useState(false);
  const active = useRef(false), form = useRef(null);
  useEffect(() => { active.current = true; return () => { active.current = false; }; }, []);
  useEffect(() => {
    setSecret(''); setCurrent(''); setAskCurrent(false);
    if (restoring) { setError(''); setResult(null); setCreated(null); form.current?.focus(); }
  }, [restoring]);
  async function perform(operation) {
    setBusy(true); setError(''); setCreated(null); setResult(null);
    try { await operation(); }
    catch (failure) {
      if (!active.current) return;
      if (failure.status === 423 && failure.message === 'admin_locked') onLocked();
      if (failure.message === 'current_password') setAskCurrent(true);
      setError(failure.message);
    } finally { if (active.current) setBusy(false); }
  }
  const problem = known.has(error) ? t(`backup.error.${error}`) : t(`files.error.${error}`) === `files.error.${error}` ? t('files.error.files_unavailable') : t(`files.error.${error}`);
  // The first request for this device's own password is a question, not a mistake.
  const asking = error === 'current_password' && !current;
  return <section className="app-card space-y-4" data-testid="backup">
    <h2>{t('backup.heading')}</h2>
    <p>{t('backup.help')}</p>
    {error && <p role="alert">{asking ? t('backup.askCurrent') : problem}</p>}
    {busy && <p role="status">{t('backup.working')}</p>}
    {created && <div className="space-y-3" role="status">
      <p>{t(created.notes ? 'backup.created' : 'backup.createdFiles', { count: created.files })}</p>
      <p>{t('backup.moveIt')}</p>
      {nativeShell() && <a className="chat-control inline-flex" href={`/native/export-media/${created.file.id}`}>{t('backup.save')}</a>}
    </div>}
    {result && <p role="status">{t('backup.restoredFiles', result.files)} {t(`backup.notes.${result.notes.status}`, { added: result.notes.added ?? 0 })}</p>}
    {restoring ? <form ref={form} tabIndex={-1} className="space-y-4" onSubmit={event => {
      event.preventDefault();
      void perform(async () => {
        const value = await client.restore(restoring.id, secret, current);
        if (!active.current) return;
        onClose(); setResult(value); await onChanged();
      });
    }}>
      <h3>{t('backup.restoreHeading')}</h3>
      <p className="break-words">{restoring.name}</p>
      <p>{t('backup.restoreHelp')}</p>
      <label className="block">{t('backup.secret')}<input className="block border rounded p-2 w-full" type="password" autoComplete="off" maxLength={1024} value={secret} onChange={event => setSecret(event.target.value)} /></label>
      {askCurrent && <label className="block">{t('backup.current')}<input className="block border rounded p-2 w-full" type="password" autoComplete="off" maxLength={1024} required value={current} onChange={event => setCurrent(event.target.value)} /></label>}
      <div className="flex flex-wrap gap-3"><button className="chat-control" disabled={busy}>{t('backup.restoreNow')}</button>
        <button type="button" className="secondary-button" disabled={busy} onClick={onClose}>{t('files.cancel')}</button></div>
    </form> : <>
      <button type="button" className="secondary-button" disabled={busy} onClick={() => void perform(async () => {
        const value = await client.create();
        if (active.current) setCreated(value);
        await onChanged();
      })}>{t('backup.create')}</button>
      <p>{t('backup.restoreWhere')}</p>
    </>}
  </section>;
}
