const categories = new Set(['graphics', 'performance', 'crash', 'controls', 'installation', 'other']);
const files = {current: 'FF8_geometry.log', previous: 'FF8_geometry.previous.log', none: ''};
const limits = {category: 32, session: 12, build: 80, name: 80, email: 254, description: 4000, log: 65536};
const maxBody = 256 * 1024;

function respond(status) {
  return Response.json({accepted: status === 202}, {status, headers: {
    'Cache-Control': 'no-store', 'Access-Control-Allow-Origin': 'null',
    'Access-Control-Allow-Methods': 'POST', 'Access-Control-Allow-Headers': 'Content-Type'
  }});
}

async function readReport(request) {
  const reader = request.body.getReader(), decoder = new TextDecoder('utf-8', {fatal: true});
  let size = 0, text = '';
  for (;;) {
    const {done, value} = await reader.read();
    if (done) break;
    size += value.length;
    if (size > maxBody) {
      await reader.cancel();
      return null;
    }
    text += decoder.decode(value, {stream: true});
  }
  const d = JSON.parse(text + decoder.decode());
  if (!d || !Object.entries(limits).every(([key,max]) => typeof d[key] === 'string' && d[key].length <= max) ||
      !categories.has(d.category) || !Object.hasOwn(files, d.session) || !d.description.trim() ||
      (d.session === 'none' && d.log) || (d.email && !/^[^\s@,;<>]+@[^\s@,;<>]+\.[^\s@,;<>]+$/u.test(d.email))) return null;
  return d;
}

export default {
  async fetch(request, env) {
    if (new URL(request.url).pathname !== '/reports') return respond(404);
    const origin = request.headers.get('Origin');
    if (origin && origin !== 'null') return respond(403);
    if (request.method === 'OPTIONS') return respond(200);
    if (request.method !== 'POST') return respond(405);
    if (request.headers.get('Content-Type')?.split(';')[0] !== 'application/json') return respond(415);
    let d;
    try { d = await readReport(request); } catch { return respond(400); }
    if (!d) return respond(400);
    const peer = request.headers.get('CF-Connecting-IP') || 'unknown';
    if (!(await env.REPORT_LIMIT.limit({key: peer})).success) return respond(429);
    const message = {
      from: {email: env.REPORT_FROM, name: 'FF8 Reborn'}, to: env.REPORT_TO,
      subject: '[FF8 Reborn] ' + d.category,
      text: [d.build, d.name, d.email, d.description].filter(Boolean).join('\n\n')
    };
    if (d.email) message.replyTo = d.email;
    if (d.log) message.attachments = [{filename: files[d.session], type: 'text/plain', disposition: 'attachment', content: d.log}];
    try {
      await env.EMAIL.send(message);
      return respond(202);
    } catch (error) {
      console.warn('Report delivery failed', error?.code || 'unknown');
      return respond(502);
    }
  }
};
