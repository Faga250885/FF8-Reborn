// Run behind an HTTPS reverse proxy. Credentials and the recipient stay on the server.
import http from 'node:http';
import { createHash } from 'node:crypto';
import { pathToFileURL } from 'node:url';

const categories = new Set(['graphics', 'performance', 'crash', 'controls', 'installation', 'other']);
const logNames = {current: 'FF8_geometry.log', previous: 'FF8_geometry.previous.log', none: ''};
const bodyLimit = 256 * 1024;
const hour = 3600000;

export function createReporter({from, to, key, deliver = fetch}) {
  if (!from || !to || !key) throw new Error('Set REPORT_FROM, REPORT_TO and RESEND_API_KEY.');
  let windowEnd = 0, count = 0;
  const clients = new Map();
  return http.createServer({requestTimeout: 15000, headersTimeout: 10000}, async (req, res) => {
    // Local reports run in the system browser with an opaque file origin.
    res.setHeader('Access-Control-Allow-Origin', 'null');
    res.setHeader('Cache-Control', 'no-store');
    const finish = (status, accepted = false) => {
      res.writeHead(status, {'Content-Type': 'application/json'});
      res.end(JSON.stringify({accepted}));
    };
    if (req.url !== '/reports') return finish(404);
    if (req.headers.origin && req.headers.origin !== 'null') return finish(403);
    if (req.method === 'OPTIONS') {
      res.setHeader('Access-Control-Allow-Methods', 'POST');
      res.setHeader('Access-Control-Allow-Headers', 'Content-Type');
      res.writeHead(204).end();
      return;
    }
    if (req.method !== 'POST') return finish(405);
    if (req.headers['content-type']?.split(';')[0] !== 'application/json') return finish(415);
    let size = 0;
    const chunks = [];
    try {
      for await (const chunk of req) {
        size += chunk.length;
        if (size > bodyLimit) return finish(413);
        chunks.push(chunk);
      }
      const d = JSON.parse(Buffer.concat(chunks).toString('utf8'));
      const bounded = (key, max) => typeof d[key] === 'string' && d[key].length <= max;
      if (!d || !categories.has(d.category) || !Object.hasOwn(logNames, d.session) ||
          !bounded('description',4000) || !d.description.trim() || !bounded('name',80) ||
          !bounded('email',254) || (d.email && !/^[^\s@,;<>]+@[^\s@,;<>]+[.][^\s@,;<>]+$/u.test(d.email)) ||
          !bounded('build',80) || !bounded('log',64*1024) || (d.session === 'none' && d.log)) return finish(400);
      if (Date.now() >= windowEnd) {
        clients.clear(); count = 0; windowEnd = Date.now() + hour;
      }
      // Trust only the actual peer. A reverse proxy without per-client filtering shares this limit.
      const peer = req.socket.remoteAddress;
      if (count >= 60 || (clients.get(peer) || 0) >= 10) return finish(429);
      clients.set(peer, (clients.get(peer) || 0) + 1);
      count++;
      const message = {from, to: [to], subject: '[FF8 Reborn] ' + d.category,
        text: [d.build, d.name, d.email, d.description].filter(Boolean).join('\n\n')};
      if (d.email) message.reply_to = d.email;
      if (d.log) message.attachments = [{filename: logNames[d.session], content: Buffer.from(d.log,'utf8').toString('base64')}];
      const body = JSON.stringify(message);
      try {
        const result = await deliver('https://api.resend.com/emails', {method: 'POST', body,
          headers: {Authorization: 'Bearer ' + key, 'Content-Type': 'application/json',
            'Idempotency-Key': createHash('sha256').update(body).digest('hex')},
          signal: AbortSignal.timeout(15000)});
        if (!result.ok || typeof (await result.json()).id !== 'string') return finish(502);
        return finish(202, true);
      } catch { return finish(502); }
    } catch { return finish(400); }
  });
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const {REPORT_FROM: from, REPORT_TO: to, RESEND_API_KEY: key, PORT = '8787'} = process.env;
  createReporter({from,to,key}).listen(Number(PORT),'127.0.0.1');
}
