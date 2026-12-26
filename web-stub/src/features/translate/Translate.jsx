import React, { useEffect, useRef, useState } from 'react';
import { Link } from 'react-router-dom';
import Experimental from '../../ui/Experimental.jsx';
import { useApp, useRouteReadiness } from '../../app/context.js';
import { cancelChat, isTranslationModel, loadModel, streamChat } from '../chat/client.js';

/** Only languages whose results we have read; the server refuses any other. */
export const LANGUAGES = ['es', 'en', 'fr', 'pt', 'de', 'it', 'zh'];
export const MAX_CHARACTERS = 1000;

export default function Translate() {
  const { csrf, t, language, canGetContent } = useApp();
  const { markReady } = useRouteReadiness('translate');
  const [model, setModel] = useState(undefined);
  const [text, setText] = useState('');
  const [to, setTo] = useState(language === 'es' ? 'en' : 'es');
  const [result, setResult] = useState(null);
  const [busy, setBusy] = useState(false);
  const [notice, setNotice] = useState(null);
  const [copied, setCopied] = useState(false);
  const active = useRef(null);

  function stop() {
    const current = active.current;
    active.current = null;
    // Closing the reader alone does not stop the model.
    if (current) { void cancelChat(csrf, current.id).catch(() => {}); current.controller.abort(); }
    return Boolean(current);
  }
  useEffect(() => {
    const controller = new AbortController();
    loadModel(csrf, controller.signal).then(value => setModel(value.model), () => { if (!controller.signal.aborted) setModel(null); });
    return () => { controller.abort(); stop(); };
  }, [csrf]);
  const ready = isTranslationModel(model);
  useEffect(() => { void markReady({ available: ready }); }, [markReady, ready]);

  async function translate(event) {
    event.preventDefault();
    if (!ready || active.current || !text.trim()) return;
    const run = { id: crypto.randomUUID(), controller: new AbortController() };
    const current = () => active.current === run;
    active.current = run;
    setBusy(true); setNotice(null); setCopied(false); setResult({ to, text: '' });
    let reason = null;
    try {
      await streamChat({ requestId: run.id, model, question: text.trim(), translateTo: to, csrf, signal: run.controller.signal,
        onChunk: content => { if (current()) setResult(previous => ({ ...previous, text: previous.text + content })); },
        onDoneReason: value => { reason = value; } });
      if (current()) setNotice(reason === 'stop' ? 'translate.done' : 'translate.incomplete');
    } catch (failure) {
      if (current()) {
        setNotice(failure.message === 'chat.session' ? 'chat.session' : 'translate.failed');
        if (failure.message === 'chat.unavailable') setModel(null);
      }
    } finally {
      if (current()) { active.current = null; setBusy(false); }
    }
  }

  return <section className="flex flex-col gap-3" aria-label={t('nav.translate')}>
    <h1 className="text-xl font-semibold">{t('nav.translate')}</h1><Experimental />
    <p role="note" data-testid="translate-warning" className="rounded border border-amber-300 bg-amber-50 p-3">{t('translate.warning')}</p>
    {model === undefined ? <p role="status">{t('app.loading')}</p> : !ready && <div className="app-card space-y-2" role="status">
      <p>{t('translate.needsModel')}</p>
      <p className="flex flex-wrap gap-3">{canGetContent && <Link className="underline" to="/content">{t('nav.content')}</Link>}
        <Link className="underline" to="/settings?tab=updates">{t('models.openSettings')}</Link></p>
    </div>}
    <form className="flex flex-col gap-3" onSubmit={translate}>
      <label className="flex flex-col gap-1">{t('translate.text')}
        <textarea className="p-2" rows={6} maxLength={MAX_CHARACTERS} value={text} disabled={busy} onChange={event => setText(event.target.value)} /></label>
      <p className="text-sm">{t('translate.limit', { count: text.length, max: MAX_CHARACTERS })}</p>
      <label>{t('translate.to')} <select value={to} disabled={busy} onChange={event => setTo(event.target.value)}>
        {LANGUAGES.map(code => <option key={code} value={code}>{t(`translate.language.${code}`)}</option>)}</select></label>
      <div className="flex flex-wrap gap-3">
        <button type="submit" className="chat-control" disabled={!ready || busy || !text.trim()}>{t(busy ? 'translate.working' : 'translate.start')}</button>
        {busy && <button type="button" className="secondary-button" onClick={() => { if (stop()) { setBusy(false); setNotice('translate.incomplete'); } }}>{t('chat.stop')}</button>}
      </div>
    </form>
    {result?.text && <div className="app-card space-y-2">
      <h2>{t(`translate.language.${result.to}`)}</h2>
      <p data-testid="translation" lang={result.to} style={{ whiteSpace: 'pre-wrap', overflowWrap: 'anywhere' }}>{result.text}</p>
      {!busy && <button type="button" className="secondary-button" onClick={async () => {
        try { await navigator.clipboard.writeText(result.text); setCopied(true); } catch { setCopied(false); window.prompt(t('translate.copyHelp'), result.text); }
      }}>{t(copied ? 'sharing.copied' : 'translate.copy')}</button>}
    </div>}
    {notice && <p role={notice === 'translate.done' ? 'status' : 'alert'}>{t(notice)}</p>}
    <p className="text-sm">{t('translate.private')}</p>
  </section>;
}
