import test from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import vm from 'node:vm';

const source=readFileSync(new URL('../src/bug_report_form.inc',import.meta.url),'utf8')
  .split('<script>')[1].split('</script>')[0];

function fixture(session, endpoint='https://formsubmit.co/'+'a'.repeat(32)){
  const elements=new Map();
  const field=id=>{
    if(!elements.has(id))elements.set(id,{value:'',add(){},focus(){}});
    return elements.get(id);
  };
  for(const [id,value] of Object.entries({language:'1',build:'deck QA',current:'current bytes',
      previous:'previous bytes',logFolder:'/example/game',session,endpoint}))field(id).value=value;
  let posted,download;
  class LocalURL extends URL {
    static createObjectURL(blob){download={blob};return 'blob:test';}
  }
  const document={getElementById:id=>id==='providerPost'?null:field(id),documentElement:{},body:{appendChild(){}},
    createElement(){return {addEventListener(_,cb){this.prepare=cb;},remove(){},click(){download.name=this.download;},
      submit(){const fields=new FormData();this.prepare({formData:fields});posted={fields,endpoint:this.action,type:this.enctype,target:this.target};}};}};
  vm.runInNewContext(source,{document,URL:LocalURL,Blob,FormData,File,setTimeout(){},Option:class{}});
  return {field,posted:()=>posted,download:()=>download,endpoint};
}

test('download matches the reviewed attachment and keeps the device path private',async()=>{
  const f=fixture('previous');
  assert.equal(f.field('pathValue').textContent,'/example/game/FF8_geometry.previous.log');
  f.field('preview').value='Geometría\nテスト';
  f.field('download').onclick();
  assert.equal(f.posted(),undefined);
  assert.equal(f.download().name,'FF8_geometry.previous.log');
  f.field('description').value='Prueba';
  await f.field('report').onsubmit({preventDefault(){}});
  assert.equal(await f.download().blob.text(),await f.posted().fields.get('attachment').text());
  assert.equal(f.posted().fields.has('logFolder'),false);
  f.field('session').value='none'; f.field('session').onchange();
  assert.equal(f.field('download').hidden,true);
  assert.equal(f.field('location').hidden,true);
});

test('Google relay sends the reviewed text and leaves the draft open',async()=>{
  const f=fixture('previous','https://script.google.com/macros/s/example/exec');
  f.field('description').value='Prueba';
  f.field('category').value='graphics';
  f.field('preview').value='古いログ\nsegunda línea';
  await f.field('report').onsubmit({preventDefault(){}});
  const post=f.posted();
  assert.equal(post.endpoint,f.endpoint);
  assert.equal(post.target,'_blank');
  assert.equal(post.type,'application/x-www-form-urlencoded');
  assert.equal(post.fields.get('log'),f.field('preview').value);
  assert.equal(post.fields.get('lang'),'es');
  assert.equal(post.fields.get('session'),'previous');
});

test('provider receives the reviewed session as a named file after explicit submission',async()=>{
  for(const session of ['previous','current','none']){
    const f=fixture(session);
    assert.equal(f.posted(),undefined);
    f.field('description').value='Prueba de extracción';
    f.field('category').value='crash';
    if(session!=='none')f.field('preview').value='Edited log ñ';
    await f.field('report').onsubmit({preventDefault(){}});
    const {fields,type,endpoint}=f.posted();
    assert.equal(type,'multipart/form-data');
    assert.equal(endpoint,f.endpoint);
    assert.equal(fields.get('description'),'Prueba de extracción');
    assert.equal(fields.has('email'),false);
    assert.equal(fields.has('attachment'),session!=='none');
    if(session!=='none'){
      const log=fields.get('attachment');
      assert.equal(await log.text(),'Edited log ñ');
      assert.equal(log.name,session==='previous'?'FF8_geometry.previous.log':'FF8_geometry.log');
    }
  }
});
