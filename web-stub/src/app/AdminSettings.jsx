import React, { useEffect, useRef, useState } from 'react';
import { useApp } from './context.js';

// The Admin password is optional. Without one, Core gives this device's own app permission directly,
// so pages that only need permission (children) show no password step at all.
export default function AdminSettings({ children }) {
  const { csrf, t, preferences, refreshPreferences } = useApp();
  const [configured, setConfigured] = useState(null), [token, setToken] = useState('');
  const [secret, setSecret] = useState(''), [confirmation, setConfirmation] = useState('');
  const [draft, setDraft] = useState(null), [busy, setBusy] = useState(false), [error, setError] = useState(''), [saved, setSaved] = useState('');
  const active = useRef(false), protectedByPassword = useRef(false);
  async function request(path, method = 'GET', body, admin = '') {
    const response = await fetch(`/api/${path}`, { method, credentials: 'same-origin', cache: 'no-store',
      headers: { 'X-Tonalli-Csrf': csrf, ...(admin ? {'X-Tonalli-Admin': admin} : {}), ...(body ? {'Content-Type':'application/json'} : {}) },
      ...(body ? { body: JSON.stringify(body) } : {}) });
    if (!response.ok) {
      if (response.status === 423) setToken('');
      throw new Error(response.status === 401 ? 'wrong' : response.status === 429 ? 'wait' : response.status === 409 ? 'changed' : response.status === 423 ? 'locked' : 'unavailable');
    }
    return response.json();
  }
  useEffect(() => {
    active.current = true;
    request('admin').then(value => { if (active.current) setConfigured(value.configured); }).catch(() => { if (active.current) setError('unavailable'); });
    return () => {
      active.current = false;
      if (protectedByPassword.current) void fetch('/api/admin/lock', {method:'POST', credentials:'same-origin', keepalive:true, headers:{'X-Tonalli-Csrf':csrf}}).catch(() => {});
    };
  }, [csrf]);
  useEffect(() => {
    if (configured !== null) protectedByPassword.current = configured;
    if (configured !== false || token) return;
    request('admin/open', 'POST').then(value => { if (active.current) setToken(value.token); }).catch(failure => {
      // Another window may have set a password meanwhile.
      if (active.current) { if (failure.message === 'locked') setConfigured(true); else setError('unavailable'); }
    });
  }, [configured, token]);
  useEffect(() => { if (preferences) setDraft(preferences); }, [preferences]);
  async function perform(work) {
    setBusy(true); setError(''); setSaved('');
    try { await work(); } catch (failure) { if (active.current) setError(failure.message); }
    finally { if (active.current) setBusy(false); }
  }
  function submit(action, message = '') {
    return event => {
      event.preventDefault();
      if (action === 'setup' && secret !== confirmation) { setError('mismatch'); return; }
      const passphrase = secret; setSecret(''); setConfirmation('');
      void perform(async () => {
        const value = await request(`admin/${action}`, 'POST', {passphrase});
        if (!active.current) { if (action !== 'remove') await request('admin/lock', 'POST'); return; }
        setToken(value.token); setConfigured(action !== 'remove'); setSaved(message);
        if (action === 'login') await refreshPreferences();
      });
    };
  }
  const password = (label, value, change, autoComplete) => <label className="block">{t(label)}<input className="block border rounded p-2 w-full" type="password" autoComplete={autoComplete}
    minLength={12} maxLength={1024} required value={value} onChange={event => change(event.target.value)} /></label>;
  const locked = configured && !token, quiet = children && !configured;
  return <section className={quiet ? 'space-y-4' : 'app-card space-y-4'} data-testid="admin-settings">
    {!children && <><h2>{t('admin.heading')}</h2><p>{t('admin.help')}</p></>}
    {children && configured && <h2>{t('admin.passwordHeading')}</h2>}
    {error && <p role="alert">{t(`admin.error.${error}`)}</p>}
    {saved && <p role="status">{t(saved)}</p>}
    {!token && !locked && !error && <p role="status">{t('app.loading')}</p>}
    {locked && <form className="space-y-4" onSubmit={submit('login')}>
      <p>{t('admin.loginHelp')}</p>
      {password('admin.password', secret, setSecret, 'current-password')}
      <button className="chat-control" disabled={busy}>{t('admin.unlock')}</button>
    </form>}
    {token && draft && !children && <form className="space-y-4" onSubmit={event => { event.preventDefault(); void perform(async () => {
      await request('preferences', 'PUT', draft, token); await refreshPreferences(); if (active.current) setSaved('admin.saved');
    }); }}>
      <div><label htmlFor="admin-theme" className="block">{t('admin.theme')}</label><select id="admin-theme" className="block border rounded p-2" value={draft.theme} onChange={event => setDraft({...draft,theme:event.target.value})}>
        {['system','light','dark'].map(theme => <option key={theme} value={theme}>{t(`admin.theme.${theme}`)}</option>)}
      </select></div>
      <fieldset className="space-y-3"><legend>{t('admin.menu')}</legend>
        <label className="flex gap-3 items-center"><input type="checkbox" checked={draft.show_maps} onChange={event => setDraft({...draft,show_maps:event.target.checked})} />{t('nav.map')}</label>
        <label className="flex gap-3 items-center"><input type="checkbox" checked={draft.show_notes} onChange={event => setDraft({...draft,show_notes:event.target.checked})} />{t('nav.notes')}</label>
      </fieldset>
      <p>{t('admin.menuHelp')}</p><button className="chat-control" disabled={busy}>{t('admin.save')}</button>
    </form>}
    {token && configured && <div className="space-y-3"><button className="secondary-button" disabled={busy} onClick={() => {setToken(''); void perform(() => request('admin/lock','POST'));}}>{t('admin.lock')}</button>
      <p>{t('admin.session')}</p></div>}
    {token && !children && <details key={String(configured)}><summary>{t(configured ? 'admin.remove' : 'admin.create')}</summary>
      <form className="space-y-4" onSubmit={configured ? submit('remove', 'admin.removed') : submit('setup', 'admin.created')}>
        <p>{t(configured ? 'admin.removeHelp' : 'admin.setupHelp')}</p>
        {password('admin.password', secret, setSecret, configured ? 'current-password' : 'new-password')}
        {!configured && password('admin.confirm', confirmation, setConfirmation, 'new-password')}
        <button className="secondary-button" disabled={busy}>{t(configured ? 'admin.remove' : 'admin.create')}</button>
      </form>
    </details>}
    {children?.({token,onLocked:()=>setToken('')})}
  </section>;
}
