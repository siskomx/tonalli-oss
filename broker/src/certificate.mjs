import { readFile, writeFile, rename } from 'node:fs/promises';
import { X509Certificate, createPrivateKey, randomBytes } from 'node:crypto';
import path from 'node:path';
import selfsigned from 'selfsigned';
import { localNetworks } from './config.mjs';

const DAYS=365, RENEW_BEFORE=30*24*60*60*1000;

/** Self-signed identity for localhost and this computer's private addresses. */
export function createCertificate(addresses=[], keyPair) {
  const ips=[...new Set([...localNetworks().map(n=>n.address),...addresses])];
  return selfsigned.generate([{name:'commonName',value:'localhost'}],{
    keyType:'ec',curve:'P-256',algorithm:'sha256',days:DAYS,...(keyPair?{keyPair}:{}),
    extensions:[{name:'subjectAltName',altNames:[{type:2,value:'localhost'},...ips.map(ip=>({type:7,ip}))]}],
  });
}

/**
 * Renews the broker's own certificate shortly before it expires, or when it does not cover the
 * chosen address. The key and name stay the same, so Tonalli apps that saved this broker still trust
 * it; browsers show their warning again because the fingerprint changes. A certificate the owner
 * supplied is never touched. Returns the new certificate, or null when nothing was needed.
 */
export async function renewCertificate(directory, config, now=Date.now()) {
  if(config.mode!=='local')return null;
  const file=path.join(directory,'tls-cert.pem');
  const pem=await readFile(file),current=new X509Certificate(pem);
  if(current.subject!=='CN=localhost'||current.issuer!==current.subject||!current.verify(current.publicKey))return null;
  const covered=['0.0.0.0','127.0.0.1','::1'].includes(config.bind)||current.checkIP(config.bind);
  if(covered && Date.parse(current.validTo)-now>RENEW_BEFORE)return null;
  const key=createPrivateKey(await readFile(path.join(directory,'tls-key.pem')));
  if(!current.checkPrivateKey(key))return null;
  const next=await createCertificate(config.bind==='0.0.0.0'?[]:[config.bind],{
    privateKey:key.export({type:'pkcs8',format:'pem'}),publicKey:current.publicKey.export({type:'spki',format:'pem'}),
  });
  const renewed=new X509Certificate(next.cert);
  if(!renewed.checkPrivateKey(key))throw Error('The renewed certificate does not match the saved key');
  await writeFile(path.join(directory,'tls-cert.previous.pem'),pem,{mode:0o600});
  const staging=path.join(directory,`tls-cert-${randomBytes(8).toString('hex')}.tmp`);
  await writeFile(staging,next.cert,{mode:0o600,flag:'wx'});
  await rename(staging,file);
  return renewed;
}
