import { it, expect } from 'vitest';
import { deliveryText, findRadios, isBoard, messageText, placeText, transportsFor } from '../../src/features/room/transport.js';

it('offers only Bluetooth on the iPhone app, which has no USB host', () => {
  expect(transportsFor('Mozilla/5.0 TonalliNative/iOS')).toEqual(['ble']);
});

it('keeps Bluetooth and USB on Windows, Android and a plain browser', () => {
  for (const agent of ['Mozilla/5.0 TonalliNative/Android', 'Mozilla/5.0 (Windows NT 10.0) Edg/120', '', 'Mozilla/5.0 (iPhone; CPU iPhone OS 17_0) Safari']) {
    expect(transportsFor(agent)).toEqual(['ble', 'serial']);
  }
});

it('searches every connection and reports a failure only when nothing was found', async () => {
  const request = async (_route, { transport }) => {
    if (transport === 'ble') throw new Error('no Bluetooth');
    return { devices: [{ selector: 'COM3', name: 'COM3' }] };
  };
  expect(await findRadios(request, ['ble', 'serial'])).toEqual([{ selector: 'COM3', name: 'COM3', transport: 'serial' }]);
  await expect(findRadios(request, ['ble'])).rejects.toThrow('no Bluetooth');
  expect(await findRadios(async () => ({ devices: [] }), ['ble', 'serial'])).toEqual([]);
});

it('skips the hand-over question only for CYD boards', () => {
  expect(isBoard({ transport: 'ble', name: 'CYD_1a2b' })).toBe(true);
  expect(isBoard({ transport: 'ble', name: 'DS92_8773' })).toBe(false);
  expect(isBoard({ transport: 'serial', name: 'COM5' })).toBe(false);
});

it('writes a location the board can read and shows it in words', () => {
  const text = placeText({ latitude: 19.4326, longitude: -99.1332 });
  expect(text).toBe('geo:19.43260,-99.13320');
  expect(messageText(text, true)).toBe('Ubicación: 19.43260, -99.13320');
  expect(messageText('hola', true)).toBe('hola');
});

it('says that a message arrived only after the board confirmed it', () => {
  const sent = { status: 'radio_submitted', time: 1000 };
  expect(deliveryText(sent, true, false, 5000)).toBe('Sending…');
  expect(deliveryText(sent, true, false, 20000)).toContain('did not confirm');
  expect(deliveryText(sent, false, false, 20000)).toContain('remote delivery unknown');
  expect(deliveryText({ status: 'delivered' }, true, true)).toBe('✓ Recibido por la CYD');
  expect(deliveryText({ status: 'delivered', boards: 2 }, true, false)).toBe('✓ Received by the CYD and 2 more');
});
