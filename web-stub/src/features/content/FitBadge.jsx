import React from 'react';
import classNames from '../../ui/classNames.js';
import { fitLabel } from './fit.js';

const colors = { good: 'bg-green-100 text-green-950', tight: 'bg-amber-100 text-amber-950', no: 'bg-red-100 text-red-950' };
export default function FitBadge({ fit, t }) {
  return fit && <span className={classNames('rounded-full px-2 py-1 text-xs', colors[fit.level])}>{t(fitLabel(fit))}</span>;
}
