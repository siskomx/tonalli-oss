import React, { useState } from 'react';
import { useApp } from './context.js';
import AdminSettings from './AdminSettings.jsx';

/** Wi-Fi or a cable is enough for most people; the other choice can cost money, so it says so. */
export default function DownloadNetwork() {
  const { t, csrf, preferences, refreshPreferences } = useApp();
  const [busy, setBusy] = useState(false), [failed, setFailed] = useState(false);
  async function choose(token, any) {
    setBusy(true); setFailed(false);
    try {
      const response = await fetch('/api/preferences/network', { method: 'PUT', credentials: 'same-origin', cache: 'no-store',
        headers: { 'X-Tonalli-Csrf': csrf, 'X-Tonalli-Admin': token, 'Content-Type': 'application/json' }, body: JSON.stringify({ any_network: any }) });
      if (!response.ok) throw new Error('preferences_unavailable');
      await refreshPreferences();
    } catch { setFailed(true); } finally { setBusy(false); }
  }
  return <div className="app-card space-y-3" data-testid="download-network"><h2>{t('network.heading')}</h2>
    <p>{t('network.help')}</p>
    <AdminSettings>{({ token }) => <>
      <label className="flex items-center gap-2"><input type="checkbox" disabled={busy || !token || !preferences} checked={preferences?.any_network === true}
        onChange={event => choose(token, event.target.checked)} />{t('network.any')}</label>
      <p className="text-sm">{t('network.cost')}</p></>}</AdminSettings>
    {failed && <p role="alert">{t('network.failed')}</p>}
  </div>;
}
