import React,{useEffect,useRef,useState} from 'react';
import Experimental from '../../ui/Experimental.jsx';
import {useApp} from '../../app/context.js';
import ChatMessageBubble from '../chat/ChatMessageBubble.jsx';
import {deliveryText,findRadios,isBoard,isBoardFirmware,messageText,placeText} from './transport.js';
const links={wifi:'Wi-Fi',ble:'Bluetooth',serial:'USB'};
const wait=ms=>new Promise(resolve=>setTimeout(resolve,ms));
export default function RadioChat({onReady}){
  const {csrf,language}=useApp(),es=language==='es';
  const [state,setState]=useState(null),[picked,setPicked]=useState(''),[handoff,setHandoff]=useState(false),[channel,setChannel]=useState(''),[accepted,setAccepted]=useState(false),[draft,setDraft]=useState(''),[error,setError]=useState(''),[busy,setBusy]=useState(false);
  const alive=useRef(true),control=useRef(null),epoch=useRef(null);
  const scroll=useRef(null),bottom=useRef(true);
  const nonce=useRef(crypto.randomUUID().replaceAll('-',''));
  const [devices,setDevices]=useState([]);
  const [searched,setSearched]=useState(false),[other,setOther]=useState(false);
  const enable=useRef(null);
  // Android asks for Bluetooth access on its own screen. It must open inside the tap; then keep trying while it is up.
  async function withRadio(action){enable.current?.click();for(let tries=0;;tries++){try{return await action();}catch(e){if(e.status!==403||!enable.current||tries>=30||!alive.current)throw e;await wait(1000);}}}
  async function discover(){setBusy(true);setError('');try{const found=await withRadio(()=>findRadios((route,body)=>request(route,body,control.current?.signal)));if(alive.current){setDevices(found);setSearched(true);setPicked(found.length===1?'0':'');}}catch(e){if(alive.current&&e.name!=='AbortError')setError(e.message);}finally{if(alive.current)setBusy(false);}}
  function connect(device){void perform('/connect',{transport:device.transport,selector:device.selector,name:device.name||'',handoff:true});}
  async function request(route,body,signal){const response=await fetch('/api/connections/radio'+route,{method:body===undefined?'GET':'POST',credentials:'same-origin',cache:'no-store',signal,headers:{'X-Tonalli-Csrf':csrf,'Content-Type':'application/json'},...(body===undefined?{}:{body:JSON.stringify(body)})});const value=await response.json().catch(()=>({}));if(!response.ok)throw Object.assign(Error(value.error||(es?'La radio no está disponible en esta versión.':'Radio is unavailable in this build.')),{status:response.status});return value;}
  useEffect(()=>{alive.current=true;const controller=new AbortController();control.current=controller;let timer;
    async function poll(){try{const value=await request('',undefined,controller.signal);if(alive.current){if(epoch.current!==value.epoch){epoch.current=value.epoch;setChannel('');setAccepted(false);setDraft('');nonce.current=crypto.randomUUID().replaceAll('-','');}setState(value);onReady?.({destination:'radio'});}}catch(e){if(alive.current&&e.name!=='AbortError'){setError(e.message);onReady?.({destination:'radio',unavailable:true});}}finally{if(alive.current)timer=setTimeout(poll,1500);}}
    void poll();return()=>{alive.current=false;clearTimeout(timer);controller.abort();};
  },[csrf]);
  async function perform(route,body){if(busy&&route!=='/stop')return;setBusy(true);setError('');try{const call=()=>request(route,route==='/send'?{...body,nonce:nonce.current}:body,control.current.signal);await(route==='/connect'?withRadio(call):call());if(alive.current){setState(await request('',undefined,control.current.signal));if(route==='/send'){setDraft('');nonce.current=crypto.randomUUID().replaceAll('-','');}}}catch(e){if(alive.current&&e.name!=='AbortError')setError(e.message);}finally{if(alive.current)setBusy(false);}}
  useEffect(()=>{bottom.current=true;},[channel]);
  useEffect(()=>{if(scroll.current&&bottom.current)scroll.current.scrollTop=scroll.current.scrollHeight;},[state?.messages.filter(m=>String(m.channel)===channel).at(-1)?.id,channel]);
  const board=isBoardFirmware(state?.firmware);
  const send=text=>perform('/send',{epoch:state.epoch,channel:Number(channel),firmware:state.firmware,text});
  function sendPlace(){setBusy(true);setError('');navigator.geolocation.getCurrentPosition(
    ({coords})=>{if(!alive.current)return;setBusy(false);nonce.current=crypto.randomUUID().replaceAll('-','');void send(placeText(coords));},
    ()=>{if(!alive.current)return;setBusy(false);setError(es?'No se pudo obtener tu ubicación. Revisa el permiso y que esté activada.':'Your location is unavailable. Check the permission and that location is on.');},
    {enableHighAccuracy:true,timeout:20000,maximumAge:30000});}
  useEffect(()=>{if(!channel&&state?.channels.length===1)setChannel(String(state.channels[0].index));},[state,channel]); // one channel needs no choice
  const device=devices[Number(picked)],chosen=picked!==''&&device,saved=!other&&state?.device;
  const free=radio=>isBoard(radio)||handoff;
  const handover=radio=>!isBoard(radio)&&<label className="block"><input type="checkbox" checked={handoff} onChange={e=>setHandoff(e.target.checked)}/>{es?'Desconecté el otro cliente y cedo esta radio a Tonalli.':'I disconnected the other client and hand this radio to Tonalli.'}</label>;
  const connected=state?.status==='connected';const current=state?.channels.find(c=>String(c.index)===channel);
  return <section className="space-y-4"><h2>{es?'Radio y canales':'Radio & channels'}</h2><Experimental /><p>{es?'Conecta una radio y escribe. Tonalli usa la conexión que funcione, por ejemplo Wi-Fi o Bluetooth, y vuelve a conectar si se pierde. No cambia los canales ni la configuración de la radio.':'Connect a radio and write. Tonalli uses whichever connection works, such as Wi-Fi or Bluetooth, and reconnects if it drops. It does not change the radio’s channels or settings.'}</p>{error&&<p role="alert">{error}</p>}{state?.error&&<p role="alert">{state.error}</p>}
    {/Android/i.test(navigator.userAgent)&&<a ref={enable} href="/native/chat-radio" hidden aria-hidden="true" tabIndex={-1}/>}
    <p role="status">{connected?`${es?'Conectado':'Connected'}${links[state.link]?` · ${links[state.link]}`:''}`:state?.status==='connecting'?(es?'Conectando…':'Connecting…'):state?.status==='stopping'?(es?'Deteniendo…':'Stopping…'):(es?'Desconectado':'Disconnected')}</p>
    {state?.status==='connecting'||connected||state?.status==='stopping'?<button className="secondary-button" onClick={()=>void perform('/stop',{})}>{es?'Detener y liberar radio':'Stop and release radio'}</button>:<form className="app-card space-y-3" onSubmit={e=>{e.preventDefault();if(saved)connect(saved);else if(chosen)connect(chosen);}}>
      {saved?<>{handover(saved)}<button className="chat-control" disabled={busy||!free(saved)}>{es?'Conectar':'Connect'} · {saved.name||saved.selector}</button>
        <button type="button" className="secondary-button" disabled={busy} onClick={()=>{setOther(true);setHandoff(false);}}>{es?'Usar otra radio':'Use another radio'}</button></>:<>
      <button type="button" className={chosen?'secondary-button':'chat-control'} disabled={busy} onClick={()=>void discover()}>{busy?(es?'Buscando…':'Searching…'):(es?'Buscar radios':'Find radios')}</button>
      {searched&&!busy&&!devices.length&&<p role="status">{es?'No se encontró ninguna radio. Enciéndela y acércala.':'No radio found. Turn it on and bring it closer.'}</p>}
      {devices.length>0&&<><label className="block">{es?'Radio':'Radio'}<select required className="block border p-2" value={picked} onChange={e=>{setPicked(e.target.value);setHandoff(false);}}><option value="">{es?'Elige una radio':'Choose a radio'}</option>{devices.map((item,index)=><option key={item.transport+item.selector} value={index}>{item.name} · {links[item.transport]}</option>)}</select></label>
      {chosen&&handover(chosen)}
      <button className="chat-control" disabled={busy||!chosen||!free(chosen)}>{es?'Conectar':'Connect'}</button></>}</>}
    </form>}
    {Boolean(state?.nodes?.length)&&<details className="app-card" data-testid="radio-nodes"><summary>{es?'Nodos conocidos por esta radio':'Nodes known to this radio'} · {state.nodes.length}</summary><p>{es?'Este directorio no indica quién está conectado ahora.':'This directory does not show who is online now.'}{!connected&&' '+(es?'Última conexión.':'Last connection.')}</p><ul className="max-h-64 overflow-y-auto space-y-2">{state.nodes.map(node=><li key={node.id}><bdi>{node.long_name||node.short_name||node.id}</bdi>{node.short_name&&node.short_name!==node.long_name&&<> · <bdi>{node.short_name}</bdi></>} <code>{node.id}</code></li>)}</ul></details>}
    {state?.channels.length>0&&<><p>{!connected&&(es?'Historial guardado · radio desconectada · ':'Saved history · radio disconnected · ')}Firmware: {state.firmware}</p><label className="block">{es?'Canal':'Channel'}<select className="block border p-2" value={channel} disabled={busy} onChange={e=>{setChannel(e.target.value);setDraft('');setAccepted(false);nonce.current=crypto.randomUUID().replaceAll('-','');}}><option value="">{es?'Elige un canal':'Choose a channel'}</option>{state.channels.map(c=><option key={c.index} value={c.index}>{c.name} · {c.index+1}</option>)}</select></label>
      {(current?.uplink_enabled||current?.downlink_enabled)&&<p>{es?'Este canal permite reenvío en la configuración de la propia radio. Tonalli conserva esos ajustes.':'This channel permits forwarding in the radio’s own configuration. Tonalli preserves those settings.'}</p>}
      <div ref={scroll} onScroll={event=>{const element=event.currentTarget;bottom.current=element.scrollHeight-element.scrollTop-element.clientHeight<80;}} role="log" aria-label={es?'Mensajes de radio':'Radio messages'} className="app-card h-[40dvh] overflow-y-auto space-y-3">{state.messages.filter(m=>String(m.channel)===channel).map(m=><article key={m.id}><p>{m.origin==='radio'?state.nodes?.find(n=>n.id===m.node)?.long_name||m.node:(es?'Este dispositivo':'This device')}</p><ChatMessageBubble t={key=>key} message={{role:m.origin==='radio'?'peer':'user',content:messageText(m.text,es),timestamp:new Date(m.time||0)}}/><p>{deliveryText(m,board,es)}</p></article>)}</div>
      <form className="space-y-3" onSubmit={e=>{e.preventDefault();void send(draft);}}>{!board&&<label className="block"><input type="checkbox" checked={accepted} disabled={!connected||!current||busy} onChange={e=>setAccepted(e.target.checked)}/>{es?'Autorizo enviar en este canal con el firmware mostrado.':'I authorize sending on this channel with the firmware shown.'}</label>}<label className="block">{es?'Mensaje':'Message'}<textarea className="block w-full border rounded p-3" value={draft} maxLength={200} disabled={!connected||!current||busy} onChange={e=>{setDraft(e.target.value);nonce.current=crypto.randomUUID().replaceAll('-','');}}/></label><button className="chat-control" disabled={!connected||!current||!(accepted||board)||busy||!draft.trim()||new TextEncoder().encode(draft).length>200}>{es?'Enviar':'Send'} · {current?.name||'—'}</button>
      {board&&connected&&<button type="button" className="secondary-button" disabled={busy||!current} onClick={sendPlace}>{es?'Enviar mi ubicación':'Send my location'}</button>}</form>
      {board&&connected&&<label className="block"><input type="checkbox" checked={Boolean(state.assist)} disabled={busy} onChange={e=>void perform('/assist',{allow:e.target.checked})}/>{es?'Permitir que esta placa pregunte a la IA y busque en los libros de este dispositivo.':'Let this board ask the AI and search the books on this device.'}</label>}
    </>}
  </section>;
}
