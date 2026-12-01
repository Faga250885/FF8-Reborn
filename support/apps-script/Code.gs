// Private script property REPORT_TO holds the maintainer's address.
function doPost(event) {
  const data = event.parameter || {};
  const messages = {
    en: ['Report accepted for email delivery.', 'Delivery failed. Return to the report and retry.'],
    es: ['Reporte aceptado para envío por correo.', 'Falló el envío. Vuelve al reporte y reintenta.'],
    de: ['Bericht zum Versand angenommen.', 'Versand fehlgeschlagen. Bitte erneut versuchen.'],
    fr: ['Rapport accepté pour envoi.', 'Échec de l’envoi. Revenez au rapport et réessayez.'],
    it: ['Segnalazione accettata per l’invio.', 'Invio fallito. Torna al modulo e riprova.'],
    ja: ['報告のメール送信を受け付けました。', '送信できませんでした。フォームに戻って再試行してください。']
  };
  const labels = Object.prototype.hasOwnProperty.call(messages, data.lang) ? messages[data.lang] : messages.en;
  let accepted = false;
  try {
    if (event.postData && event.postData.length <= 512 * 1024) accepted = deliverReport(data);
  } catch (error) {
    console.warn('FF8 report delivery failed');
  }
  return HtmlService.createHtmlOutput('<meta name="viewport" content="width=device-width"><title>FF8 Reborn</title><h1>FF8 Reborn</h1><p>' +
    labels[accepted ? 0 : 1] + '</p>');
}

function deliverReport(data) {
  const categories = ['graphics', 'performance', 'crash', 'controls', 'installation', 'other'];
  const sessions = ['current', 'previous', 'none'];
  const limits = {description: 4000, name: 80, email: 254, build: 80, log: 65536};
  if (!categories.includes(data.category) || !sessions.includes(data.session)) return false;
  for (const key of Object.keys(limits)) {
    if (typeof data[key] !== 'string' || data[key].length > limits[key]) return false;
  }
  if (!data.description.trim() || (data.session === 'none' && data.log) ||
      (data.email && !/^[^\s@,;<>]+@[^\s@,;<>]+\.[^\s@,;<>]+$/.test(data.email))) return false;
  const recipient = PropertiesService.getScriptProperties().getProperty('REPORT_TO');
  if (!recipient) return false;
  const content = JSON.stringify([data.category, data.description, data.name, data.email, data.build, data.session, data.log]);
  const key = Utilities.base64EncodeWebSafe(Utilities.computeDigest(Utilities.DigestAlgorithm.SHA_256, content, Utilities.Charset.UTF_8));
  const lock = LockService.getScriptLock();
  if (!lock.tryLock(8000)) return false;
  try {
    const cache = CacheService.getScriptCache();
    if (cache.get(key)) return true;
    if (MailApp.getRemainingDailyQuota() < 1) return false;
    const message = {to: recipient, subject: '[FF8 Reborn] ' + data.category,
      body: [data.build, data.name, data.email, data.description].filter(Boolean).join('\n\n')};
    if (data.email) message.replyTo = data.email;
    if (data.log) {
      const filename = data.session === 'previous' ? 'FF8_geometry.previous.log' : 'FF8_geometry.log';
      message.attachments = [Utilities.newBlob(data.log, 'text/plain', filename)];
    }
    MailApp.sendEmail(message);
    cache.put(key, 'sent', 21600);
    return true;
  } finally {
    lock.releaseLock();
  }
}
