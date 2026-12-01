import test from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import vm from 'node:vm';

const source=readFileSync(new URL('../support/apps-script/Code.gs',import.meta.url),'utf8');
function relay(){
  const sent=[], cache=new Map();
  const services={
    console, PropertiesService:{getScriptProperties:()=>({getProperty:()=>'maintainer@example.org'})},
    Utilities:{DigestAlgorithm:{SHA_256:'sha256'},Charset:{UTF_8:'utf8'},
      computeDigest:(alg,text)=>createHash(alg).update(text).digest(),base64EncodeWebSafe:b=>b.toString('base64url'),
      newBlob:(text,type,name)=>({text,type,name})},
    LockService:{getScriptLock:()=>({tryLock:()=>true,releaseLock(){}})},
    CacheService:{getScriptCache:()=>({get:k=>cache.get(k),put:(k,v)=>cache.set(k,v)})},
    MailApp:{getRemainingDailyQuota:()=>100,sendEmail:m=>sent.push(m)},
    HtmlService:{createHtmlOutput:html=>html}
  };
  const context=vm.createContext(services);
  vm.runInContext(source,context);
  const data={category:'graphics',description:'Sample report',name:'',email:'',build:'QA',session:'current',log:'街\r\nñ',lang:'es'};
  const post=(overrides={})=>context.doPost({parameter:{...data,...overrides},postData:{length:200}});
  return {sent,services,data,post};
}

test('one copy with the reviewed log goes to the fixed recipient on retry',()=>{
  const r=relay();
  for(let i=0;i<2;i++) assert.match(r.post({to:'other@example.com'}),/Reporte aceptado/);
  assert.equal(r.sent.length,1);
  assert.equal(r.sent[0].to,'maintainer@example.org');
  assert.equal(r.sent[0].attachments[0].text,r.data.log);
  assert.equal(r.sent[0].attachments[0].name,'FF8_geometry.log');
});
test('errors allow retry and never claim acceptance',()=>{
  const r=relay();
  assert.match(r.post({category:'unknown'}),/Falló/);
  r.services.MailApp.getRemainingDailyQuota=()=>0;
  assert.match(r.post(),/Falló/);
  assert.equal(r.sent.length,0);
  r.services.MailApp.getRemainingDailyQuota=()=>1;
  assert.match(r.post({session:'previous'}),/aceptado/);
  assert.equal(r.sent[0].attachments[0].name,'FF8_geometry.previous.log');
  assert.match(r.post({session:'none',log:''}),/aceptado/);
  assert.equal(r.sent[1].attachments,undefined);
});
