import React from 'react';
import { useApp } from '../app/context.js';

/** Marks a feature that works but is not yet proven on enough devices. */
export default function Experimental() {
  const { t } = useApp();
  return <p className="experimental"><strong>{t('experimental.label')}</strong> {t('experimental.help')}</p>;
}
