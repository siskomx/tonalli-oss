/* Adapted from Project NOMAD StyledSidebar.tsx, AppLayout.tsx and SettingsLayout.tsx.
 * Copyright 2024-2026 Crosstalk Solutions LLC. Apache-2.0.
 * Modified for React Router, local sessions, EN/ES and native pickers; no server services or branding. */
import React, { useEffect, useRef, useState } from 'react';
import { Link, useLocation } from 'react-router-dom';
import { IconBooks, IconDownload, IconMap, IconNotebook, IconSettings, IconMenu2, IconX, IconSun, IconFiles, IconMusic, IconMovie,IconPhoto,IconFolderShare,IconBook,IconChefHat,IconCube,IconMessages,IconRobot,IconLanguage } from '@tabler/icons-react';
import { useQuery } from '@tanstack/react-query';
import { useApp } from './context.js';
import { isTranslationModel, loadModels } from '../features/chat/client.js';
import AppName from './AppName.jsx';

export const nativeShell = () => /TonalliNative\//.test(navigator.userAgent);

export default function AppLayout({ children, privateNotes, privateAi, libraryHref }) {
  const { csrf, t, canGetContent, canBrowseShared, canUseRoom,canManageAi,beginNavigation, lastArticle, preferences,remoteLibrary } = useApp();
  const { pathname } = useLocation();
  const drawer = useRef(null);
  const [mobile, setMobile] = useState(() => matchMedia('(max-width: 900px)').matches);
  useEffect(() => {
    const media = matchMedia('(max-width: 900px)');
    const update = () => setMobile(media.matches);
    media.addEventListener('change', update);
    return () => media.removeEventListener('change', update);
  }, []);
  // Listed only once this app's catalog has a translation model to offer.
  const models = useQuery({ queryKey: ['ai-models', csrf], queryFn: ({ signal }) => loadModels(csrf, signal), enabled: canManageAi === true, retry: false });
  const canTranslate = models.data?.models.some(model => isTranslationModel(model.id)) === true;
  const show = (visible, ...item) => visible ? [item] : [];
  const groups = [
    ['read', [['library', libraryHref, IconBooks], ...show(privateNotes, 'reader', '/reader', IconBook),
      ...show(preferences?.show_maps !== false, 'map', '/map', IconMap), ...show(canGetContent, 'content', '/content', IconDownload)]],
    ['media', [...show(privateNotes, 'music', '/music', IconMusic), ...show(privateNotes, 'videos', '/videos', IconMovie),
      ...show(privateNotes, 'gallery', '/gallery', IconPhoto)]],
    ['tools', [...show(privateNotes, 'files', '/files', IconFiles), ...show(privateNotes && preferences?.show_notes !== false, 'notes', '/notes', IconNotebook),
      ...show(privateNotes, 'cookbook', '/cookbook', IconChefHat), ...show(privateNotes, 'workshop', '/workshop', IconCube),
      ...show(privateAi || canManageAi, 'chat', '/chat', IconRobot), ...show(canTranslate, 'translate', '/translate', IconLanguage)]],
    ['connect', [...show(canUseRoom, 'room', '/room', IconMessages), ...show(canBrowseShared, 'shared', '/shared', IconFolderShare)]],
    ['', [['settings', '/settings', IconSettings]]],
  ].filter(([, items]) => items.length);
  // A visitor's short menu needs no headings.
  const grouped = groups.reduce((total, [, items]) => total + items.length, 0) > 7;
  const sidebar = () => <div className="sidebar-content">
    <Link to={libraryHref} className="app-brand" onClick={event => { beginNavigation(libraryHref, event); drawer.current?.close(); }}>
      <IconSun size={32} aria-hidden="true" /><span><AppName /></span>
    </Link>
    <nav aria-label={t('app.navigation')}>{groups.map(([group, items]) => <div key={group} className="sidebar-group">
      {grouped && group && <p className="sidebar-heading" id={`nav-group-${group}`}>{t(`nav.group.${group}`)}</p>}
      <ul aria-labelledby={grouped && group ? `nav-group-${group}` : undefined}>{items.map(([name, href, Icon]) => {
        const current = pathname === href.split('?')[0] || (name === 'library' && pathname === '/article');
        return <li key={name}><Link data-testid={`nav-${name}`} to={href} aria-current={current ? 'page' : undefined}
          className={`sidebar-item ${current ? 'sidebar-current' : ''}`}
          onClick={event => { beginNavigation(href, event); drawer.current?.close(); }}>
          <Icon size={22} aria-hidden="true" />{t(`nav.${name}`)}</Link></li>;
      })}</ul></div>)}</nav>
    <p className="sidebar-caption">{t('app.offline')}</p>
  </div>;
  return <div className="app-layout">
    <a className="skip-link" href="#main-content" onClick={event => { event.preventDefault(); document.getElementById('main-content').focus(); }}>{t('app.skip')}</a>
    {!mobile && <aside className="desktop-sidebar">{sidebar()}</aside>}
    <header className="mobile-header"><button className="icon-button" onClick={() => drawer.current.showModal()} aria-label={t('app.menu')}><IconMenu2 /></button><AppName /></header>
    {mobile && <dialog ref={drawer} className="mobile-drawer" onClick={event => { if (event.target === drawer.current) drawer.current.close(); }}>
      <button className="icon-button drawer-close" onClick={() => drawer.current.close()} aria-label={t('app.closeMenu')}><IconX /></button>{sidebar()}
    </dialog>}
    <main id="main-content" tabIndex={-1} className="app-main">
      {remoteLibrary && <p className="app-card my-3">{t('remote.connected')} <Link className="underline" to="/settings?tab=sharing">{t('remote.connectionSettings')}</Link></p>}
      {pathname === '/article' && <Link className="reading-return" to={libraryHref} onClick={event => beginNavigation(libraryHref, event)}>← {t('library.heading')}</Link>}
      {pathname === '/library' && lastArticle && <Link className="reading-return" to={`/article?${new URLSearchParams(lastArticle)}`} onClick={event => beginNavigation(`/article?${new URLSearchParams(lastArticle)}`, event)}>{t('library.continue')} →</Link>}
      {children}
    </main>
  </div>;
}
