import test from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import vm from 'node:vm';

const source=readFileSync(new URL('../src/bug_report_form.inc',import.meta.url),'utf8')
  .split('<script>')[1].split('</script>')[0];

function fixture(session){
  const elements=new Map();
  const field=id=>{
    if(!elements.has(id))elements.set(id,{value:'',add(){},focus(){}});
    return elements.get(id);
  };
  const endpoint='https://formsubmit.co/'+'a'.repeat(32);
  for(const [id,value] of Object.entries({language:'1',build:'deck QA',current:'current bytes',
      previous:'previous bytes',session,endpoint}))field(id).value=value;
  let posted;
  const document={getElementById:id=>id==='providerPost'?null:field(id),documentElement:{},body:{appendChild(){}},
    createElement(){return {addEventListener(_,cb){this.prepare=cb;},remove(){},
      submit(){const fields=new FormData();this.prepare({formData:fields});posted={fields,endpoint:this.action,type:this.enctype};}};}};
  vm.runInNewContext(source,{document,URL,FormData,File,Option:class{}});
  return {field,posted:()=>posted,endpoint};
}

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
