import { iosShell } from '../../app/platform.js';

// The iPhone app is a Bluetooth-only radio client: iOS gives apps no USB serial host.
export const transportsFor = (userAgent = navigator.userAgent) =>
  iosShell(userAgent) ? ['ble'] : ['ble', 'serial'];

/** Looks on every kind of connection, one at a time because the radio owner allows a single search. */
export async function findRadios(request, transports = transportsFor()) {
  const found = [];
  let failure = null;
  for (const transport of transports) {
    try {
      const { devices } = await request('/devices', { transport });
      found.push(...devices.map(device => ({ ...device, transport })));
    } catch (error) {
      if (error.name === 'AbortError' || error.status === 403) throw error;
      failure ??= error;
    }
  }
  if (!found.length && failure) throw failure;
  return found;
}

// CYD boards accept one client and hold no other radio's settings, so they skip the hand-over questions.
export const isBoard = device => device?.transport === 'ble' && /^CYD_[0-9a-f]{4}$/.test(device.name);
// A CYD board shows distance and direction for this text; the phone supplies it because the board has no GPS.
export const placeText = ({ latitude, longitude }) => `geo:${latitude.toFixed(5)},${longitude.toFixed(5)}`;
export function messageText(text, es) {
  const place = /^geo:(-?\d+(?:\.\d+)?),(-?\d+(?:\.\d+)?)$/.exec(text);
  return place ? `${es ? 'Ubicación' : 'Location'}: ${place[1]}, ${place[2]}` : text;
}
// A CYD board confirms each message; other radios only accept it for sending.
export function deliveryText(message, board, es, now = Date.now()) {
  const { status, boards = 0 } = message;
  if (status === 'received') return es ? 'Recibido de la radio' : 'Received from radio';
  if (status === 'delivered') {
    if (!boards) return es ? '✓ Recibido por la CYD' : '✓ Received by the CYD';
    return es ? `✓ Recibido por la CYD y ${boards} más` : `✓ Received by the CYD and ${boards} more`;
  }
  if (status !== 'radio_submitted') return es ? 'Entrega desconocida' : 'Delivery unknown';
  if (!board) return es ? 'Enviado a la radio · entrega remota desconocida' : 'Submitted to radio · remote delivery unknown';
  if (now - message.time < 10000) return es ? 'Enviando…' : 'Sending…';
  return es ? '⚠ La CYD no confirmó este mensaje' : '⚠ The CYD did not confirm this message';
}
export const isBoardFirmware = firmware => /-cyd$/.test(firmware || '');
