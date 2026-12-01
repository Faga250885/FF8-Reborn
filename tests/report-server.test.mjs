import test from 'node:test';
import assert from 'node:assert/strict';
import { once } from 'node:events';
import { createReporter } from '../support/report-server.mjs';

test('report submission, attachment, consent and delivery errors', async t => {
  const calls = [];
  let accepted = true;
  const server = createReporter({from:'mod@example.test',to:'maintainer@example.test',key:'test',
    deliver: async (_, options) => {
      calls.push(options);
      return Response.json(accepted ? {id:'test'} : {}, {status:accepted ? 200 : 503});
    }});
  server.listen(0,'127.0.0.1');
  await once(server,'listening');
  t.after(() => new Promise(resolve => server.close(resolve)));
  const url = 'http://127.0.0.1:' + server.address().port + '/reports';
  const report = {category:'crash',description:'画面が消えた',name:'',email:'',build:'deck test',
    session:'previous',log:'Previous session\nñ </textarea>'};
  const post = body => fetch(url,{method:'POST',headers:{Origin:'null','Content-Type':'application/json'},body:JSON.stringify(body)});
  const pre = await fetch(url,{method:'OPTIONS',headers:{Origin:'null'}});
  assert.equal(pre.status,204);
  assert.equal(pre.headers.get('access-control-allow-origin'),'null');
  assert.equal((await post({...report,category:'invalid'})).status,400);
  assert.equal((await post({...report,email:'bad\nheader'})).status,400);
  assert.equal((await post({...report,session:'none'})).status,400);
  assert.equal(calls.length,0);
  const sent = await post({...report,to:'outsider@example.test'});
  assert.equal(sent.status,202);
  assert.equal((await sent.json()).accepted,true);
  const mail = JSON.parse(calls[0].body);
  assert.deepEqual(mail.to,['maintainer@example.test']);
  assert.equal(mail.attachments[0].filename,'FF8_geometry.previous.log');
  assert.equal(Buffer.from(mail.attachments[0].content,'base64').toString(),report.log);
  await post(report);
  assert.equal(calls[0].headers['Idempotency-Key'],calls[1].headers['Idempotency-Key']);
  await post({...report,session:'none',log:'',email:'player@example.test'});
  assert.equal(JSON.parse(calls[2].body).reply_to,'player@example.test');
  assert.equal(JSON.parse(calls[2].body).attachments,undefined);
  accepted=false;
  const failed = await post(report);
  assert.equal(failed.status,502);
  assert.equal((await failed.json()).accepted,false);
});
