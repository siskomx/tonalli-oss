import assert from 'node:assert/strict';
import test from 'node:test';
import {mkdtemp,readFile,writeFile,rm,readdir} from 'node:fs/promises';
import {X509Certificate} from 'node:crypto';
import os from 'node:os';
import path from 'node:path';
import {createCertificate,renewCertificate} from '../src/certificate.mjs';
import {rateLimiter,loginLimiter} from '../src/limits.mjs';
import {openHistory} from '../src/history.mjs';

async function folder(t){const directory=await mkdtemp(path.join(os.tmpdir(),'tonalli-broker-test-'));t.after(()=>rm(directory,{recursive:true,force:true}));return directory;}
const DAY=24*60*60*1000;

test('one address guessing passwords does not lock other people out',()=>{
  let time=0;const limited=loginLimiter(rateLimiter(()=>time));
  for(let i=0;i<10;i++)assert.equal(limited('http-login','10.0.0.9','owner'),false);
  assert.equal(limited('http-login','10.0.0.9','owner'),true);
  for(let i=0;i<200;i++)limited('http-login','10.0.0.9','owner');
  assert.equal(limited('http-login','10.0.0.9','reader'),true,'an address also has an overall limit');
  assert.equal(limited('http-login','10.0.0.2','owner'),false);
  time=60001;assert.equal(limited('http-login','10.0.0.9','owner'),false);
});

test('the generated certificate is renewed with the same key only when it needs to be',async t=>{
  const directory=await folder(t),pems=await createCertificate();
  const file=path.join(directory,'tls-cert.pem');
  await writeFile(file,pems.cert);await writeFile(path.join(directory,'tls-key.pem'),pems.private);
  const before=new X509Certificate(pems.cert),config={mode:'local',bind:'127.0.0.1'};
  assert.equal(await renewCertificate(directory,config),null);
  assert.equal(await renewCertificate(directory,{mode:'hosted',bind:'127.0.0.1'},Date.now()+400*DAY),null);
  // An address this computer received after the first start.
  assert.equal(before.checkIP('10.99.88.77'),undefined);
  const moved=await renewCertificate(directory,{mode:'local',bind:'10.99.88.77'});
  assert.ok(moved.checkIP('10.99.88.77')&&moved.checkIP('127.0.0.1')&&moved.checkHost('localhost'));
  const renewed=await renewCertificate(directory,config,Date.now()+340*DAY);
  assert.ok(renewed);assert.notEqual(renewed.fingerprint256,before.fingerprint256);
  assert.ok(renewed.verify(before.publicKey),'apps that saved the first certificate still trust the key');
  assert.equal(renewed.issuer,before.subject);
  assert.deepEqual((await readdir(directory)).sort(),['tls-cert.pem','tls-cert.previous.pem','tls-key.pem']);
});

test('a certificate supplied by the owner is never replaced',async t=>{
  const directory=await folder(t);
  const {generate}=(await import('selfsigned')).default;
  const pems=await generate([{name:'commonName',value:'chat.example.org'}],{keyType:'ec',curve:'P-256',algorithm:'sha256'});
  await writeFile(path.join(directory,'tls-cert.pem'),pems.cert);await writeFile(path.join(directory,'tls-key.pem'),pems.private);
  assert.equal(await renewCertificate(directory,{mode:'local',bind:'10.0.0.5'},Date.now()+400*DAY),null);
  assert.equal(await readFile(path.join(directory,'tls-cert.pem'),'utf8'),pems.cert);
});

test('chat history works again after its helper process stops',{skip:process.platform==='win32'},async t=>{
  const directory=await folder(t),helper=path.join(directory,'helper');
  await writeFile(path.join(directory,'history.key'),'a'.repeat(64));
  await writeFile(helper,`#!${process.execPath}
const lines=require('node:readline').createInterface({input:process.stdin});let started=false;
lines.on('line',line=>{if(!started){started=true;console.log('{"ready":true}');return;}
const value=JSON.parse(line);if(value.op==='crash')process.exit(1);console.log(JSON.stringify({id:value.id,result:process.pid}));});
`,{mode:0o700});
  const history=await openHistory(directory,helper);t.after(()=>history.close());
  const first=await history.request({op:'list'});
  await assert.rejects(history.request({op:'crash'}),/unavailable/);
  const [second,third]=await Promise.all([history.request({op:'list'}),history.request({op:'list'})]);
  assert.notEqual(second,first);assert.equal(third,second,'only one helper is started');
  await history.close();await assert.rejects(history.request({op:'list'}));
});
