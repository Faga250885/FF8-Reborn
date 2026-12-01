R"FF8REPORT(
<meta name="referrer" content="no-referrer"><title>FF8 Reborn</title>
<style>
:root{color-scheme:dark;font:24px/1.12 Reborn,system-ui,sans-serif;color:#fafaff;background:#090d1d}
*{box-sizing:border-box}body{margin:0;min-height:100vh;background:radial-gradient(ellipse at 50% 18%,#242e53,transparent 72%);padding:clamp(16px,4vw,58px) 16px}
main{max-width:880px;margin:auto;text-shadow:1px 2px #101327}
.panel,button{border:2px solid #b9bfd4;border-radius:6px;box-shadow:inset 1px 1px #eef0fa,inset -2px -2px #353753;
 background:linear-gradient(180deg,#404787 0 12%,#373e7c 12% 26%,#303672 26% 40%,#262d67 40% 55%,#20255e 55% 70%,#191e52 70% 85%,#121644 85%)}
header{display:flex;align-items:center;justify-content:space-between;gap:12px;padding:12px 24px;margin-bottom:10px}header small,#version{font-size:21px;color:#bce8ff}
h1{font:inherit;font-size:42px;line-height:1;margin:2px 0 4px}#version{white-space:nowrap}
form{display:grid;grid-template-columns:1.06fr 1fr;gap:10px;align-items:start}.fields,.log{padding:20px;display:grid;gap:14px}
label,details{display:grid;gap:5px}label span,#reviewLabel{color:#cbebff}
input,textarea,select,button{width:100%;font:inherit;color:inherit;text-shadow:inherit}input,textarea,select{padding:7px 9px;border:1px solid #8289ae;border-radius:3px;background:#111737}
textarea{resize:vertical}select{cursor:pointer}p{margin:0}.note{font-size:22px;line-height:1.16}
.location{display:grid;gap:5px;font-size:20px;color:#bccded}.location code,#preview{color:#eef4ff;font:14px/1.45 ui-monospace,monospace;overflow-wrap:anywhere}
summary{cursor:pointer}details[open] textarea{margin-top:7px}.actions{grid-column:1/-1;padding:12px;display:flex;align-items:center;flex-wrap:wrap;gap:10px}
button{width:auto;padding:7px 16px;cursor:pointer}button[type=submit]{background:linear-gradient(#495abc 0 30%,#374bb1 30% 63%,#293c9b 63%);border-color:#dceaff}
button:disabled{opacity:.62}button:hover,summary:hover{color:#b6f7ff}:focus-visible{outline:2px solid #a4f5ff;outline-offset:2px}
#download{justify-self:start}#status{font-size:20px}#status:empty{display:none}[hidden]{display:none!important}
@media(max-width:710px){form{grid-template-columns:1fr}.fields,.log{padding:16px}body{padding:12px}header{padding:12px 16px}h1{font-size:34px}.actions button{flex:1 1 190px}}
</style>
<main><header class="panel"><div><small>FF8 REBORN</small><h1 id="heading"></h1></div><p id="version"></p></header>
<form id="report"><div class="fields panel"><label><span id="categoryLabel"></span><select id="category" required></select></label>
<label><span id="descriptionLabel"></span><textarea id="description" rows="4" maxlength="4000" required></textarea></label>
<label><span id="nameLabel"></span><input id="reporter" maxlength="80" autocomplete="name"></label>
<label><span id="emailLabel"></span><input id="email" type="email" maxlength="254" autocomplete="email"></label>
</div><div class="log panel"><label><span id="sessionLabel"></span><select id="session"></select></label>
<p class="note" id="privacy"></p><p class="location" id="location"><span id="pathLabel"></span><code id="pathValue"></code></p>
<details id="review"><summary id="reviewLabel"></summary><textarea id="preview" rows="8" aria-labelledby="reviewLabel"></textarea></details>
<button type="button" id="download"></button></div>
<div class="actions panel"><button type="submit" id="send"></button><button type="button" id="save"></button><output aria-live="polite" id="status"></output></div></form></main>
<script>
'use strict';
const $=id=>document.getElementById(id);
const languages=['en','es','fr','de','it','ja'];
const locale=languages[Number($('language').value)]||'en';
document.documentElement.lang=locale;
const strings={
en:['Report a bug','Type of issue','What happened? How can we reproduce it?','Name (optional)','Email for a reply (optional)','Attach a session log','Current session','Previous session','No attachment','Review or edit the log','Send report by email','Save report to file','Email delivery is unavailable. You can save a copy.','Sending…','Report accepted for email delivery.','Could not send. Retry or save a copy.','Graphics|Performance|Crash or freeze|Controls|Installation or update|Other'],
es:['Reportar un error','Tipo de error','¿Qué ocurrió y cómo podemos repetirlo?','Nombre (opcional)','Correo para recibir respuesta (opcional)','Adjuntar registro de una sesión','Sesión actual','Sesión anterior','Sin adjunto','Revisar o editar el registro','Enviar reporte por correo','Guardar reporte en un archivo','El envío por correo no está disponible. Puedes guardar una copia.','Enviando…','Reporte aceptado para envío por correo.','No se pudo enviar. Reintenta o guarda una copia.','Gráficos|Rendimiento|Cierre o bloqueo|Controles|Instalación o actualización|Otro'],
fr:['Signaler un bug','Type de problème','Que s’est-il passé et comment le reproduire ?','Nom (facultatif)','E-mail de réponse (facultatif)','Joindre un journal','Session actuelle','Session précédente','Sans pièce jointe','Consulter ou modifier le journal','Envoyer par e-mail','Enregistrer le rapport','Envoi indisponible. Vous pouvez enregistrer une copie.','Envoi…','Rapport accepté pour envoi par e-mail.','Échec de l’envoi. Réessayez ou enregistrez une copie.','Graphismes|Performances|Plantaison ou blocage|Commandes|Installation ou mise à jour|Autre'],
de:['Fehler melden','Fehlerart','Was ist passiert und wie lässt es sich wiederholen?','Name (optional)','E-Mail für Rückfragen (optional)','Protokoll anhängen','Aktuelle Sitzung','Vorherige Sitzung','Kein Anhang','Protokoll prüfen oder bearbeiten','Bericht per E-Mail senden','Bericht speichern','E-Mail-Versand nicht verfügbar. Du kannst eine Kopie speichern.','Wird gesendet…','Bericht zum E-Mail-Versand angenommen.','Senden fehlgeschlagen. Erneut versuchen oder Kopie speichern.','Grafik|Leistung|Absturz oder Stillstand|Steuerung|Installation oder Update|Sonstiges'],
it:['Segnala un errore','Tipo di errore','Cosa è successo e come si può riprodurre?','Nome (facoltativo)','Email per la risposta (facoltativa)','Allega il registro','Sessione attuale','Sessione precedente','Nessun allegato','Controlla o modifica il registro','Invia segnalazione per email','Salva segnalazione','Invio non disponibile. Puoi salvare una copia.','Invio…','Segnalazione accettata per l’invio via email.','Invio fallito. Riprova o salva una copia.','Grafica|Prestazioni|Arresto o blocco|Comandi|Installazione o aggiornamento|Altro'],
ja:['不具合を報告','不具合の種類','何が起きましたか？ 再現手順も記入してください。','名前（任意）','返信用メール（任意）','ログを添付','今回のプレイ','前回のプレイ','添付しない','ログの確認・編集','メールで報告する','報告をファイルに保存','メール送信は利用できません。ファイルに保存できます。','送信中…','メール送信を受け付けました。','送信できませんでした。再試行するか保存してください。','グラフィック|パフォーマンス|クラッシュ・フリーズ|操作|インストール・更新|その他']
};
const t=strings[locale];
['heading','categoryLabel','descriptionLabel','nameLabel','emailLabel','sessionLabel'].forEach((id,i)=>$(id).textContent=t[i]);
document.title=t[0]+' · FF8 Reborn';
$('version').textContent=$('build').value;
const categories=['graphics','performance','crash','controls','installation','other'];
t[16].split('|').forEach((v,i)=>$('category').add(new Option(v,categories[i])));
['current','previous','none'].forEach((v,i)=>{if(v==='none'||$(v).value)$('session').add(new Option(t[6+i],v));});
const info={
 en:['This text log describes how the mod draws the game, including geometry, frame timing and graphics settings. You can review, edit or omit it. Only the form and the log you choose are sent when you press Send.','File on your device','Download this log'],
 es:['Este registro de texto describe cómo el mod dibuja el juego, incluida la geometría, los tiempos de cada fotograma y los ajustes gráficos. Puedes revisarlo, editarlo u omitirlo. Al pulsar Enviar, solo se envían el formulario y el registro que elijas.','Archivo en tu equipo','Descargar este registro'],
 fr:['Ce journal texte décrit le rendu du jeu, la géométrie, la durée des images et les réglages graphiques. Vous pouvez le consulter, le modifier ou l’omettre. Seuls le formulaire et le journal choisi sont transmis lors de l’envoi.','Fichier sur votre appareil','Télécharger ce journal'],
 de:['Das Textprotokoll enthält Angaben zu Geometrie, Bildzeiten und Grafikeinstellungen. Du kannst es prüfen, bearbeiten oder weglassen. Erst beim Senden werden das Formular und das gewählte Protokoll übertragen.','Datei auf deinem Gerät','Dieses Protokoll herunterladen'],
 it:['Il registro di testo descrive la geometria, i tempi dei fotogrammi e le impostazioni grafiche. Puoi leggerlo, modificarlo o escluderlo. Quando premi Invia vengono trasmessi solo il modulo e il registro scelto.','File sul dispositivo','Scarica questo registro'],
 ja:['このテキストログには、ゲームの描画処理、モデルの形状、フレーム時間、描画設定が記録されます。内容は確認・編集でき、添付を外すこともできます。送信を押したときだけ、フォームの内容と選んだログを送信します。','端末上のファイル','このログをダウンロード']
}[locale];
$('privacy').textContent=info[0];$('pathLabel').textContent=info[1];$('download').textContent=info[2];
function logName(){return $('session').value==='previous'?'FF8_geometry.previous.log':'FF8_geometry.log';}
function refreshLog(){
 const active=['current','previous'].includes($('session').value);
 $('preview').value=active?$($('session').value).value:'';
 for(const id of ['review','location','download'])$(id).hidden=!active;
 const dir=$('logFolder').value;
 $('pathValue').textContent=active?(dir?dir.replace(/[\\/]$/,'')+(dir.startsWith('/')?'/':'\\'):'')+logName():'';
}
$('session').onchange=refreshLog;refreshLog();
$('reviewLabel').textContent=t[9];$('send').textContent=t[10];$('save').textContent=t[11];
let endpoint;
try{const url=new URL($('endpoint').value);if(url.protocol==='https:'&&!url.username&&!url.password)endpoint=url.href;}catch{}
// FormSubmit's native multipart endpoint accepts real file attachments and displays
// its confirmation (or CAPTCHA) in the browser. Only enable it for an activated ID.
const providerForm=endpoint&&new URL(endpoint).origin==='https://formsubmit.co';
const googleForm=endpoint&&/^https:\/\/script\.google\.com\/macros\/s\/[a-zA-Z0-9_-]+\/exec$/.test(endpoint);
if(providerForm&&!/^\/[a-f0-9]{32}\/?$/i.test(new URL(endpoint).pathname))endpoint=undefined;
if(!endpoint){$('send').disabled=true;$('status').textContent=t[12];}
else if(providerForm){$('status').textContent={
 en:'Delivery via FormSubmit.',es:'El envío se realiza a través de FormSubmit.',fr:'Envoi via FormSubmit.',
 de:'Versand über FormSubmit.',it:'Invio tramite FormSubmit.',ja:'FormSubmit 経由で送信します。'
}[locale];}
function payload(){return {category:$('category').value,description:$('description').value.trim(),name:$('reporter').value.trim(),email:$('email').value.trim(),build:$('build').value,session:$('session').value,log:$('preview').value};}
function submitToProvider(data){
 document.getElementById('providerPost')?.remove();
 const form=document.createElement('form');form.id='providerPost';
 form.method='post';form.enctype=googleForm?'application/x-www-form-urlencoded':'multipart/form-data';
 form.action=endpoint;form.target='_blank';form.rel='noopener';form.hidden=true;
 form.addEventListener('formdata',event=>{
   const fields=event.formData;
   if(googleForm){
     for(const [key,value] of Object.entries(data))fields.set(key,value);
     fields.set('lang',locale);
     return;
   }
   fields.set('_url','https://github.com/Faga250885/FF8-Reborn');
   fields.set('_subject','[FF8 Reborn] '+data.category);
   fields.set('version',data.build);fields.set('description',data.description);
   if(data.name)fields.set('name',data.name);
   if(data.email)fields.set('email',data.email);
   if(data.session!=='none'&&data.log){
     const filename=data.session==='previous'?'FF8_geometry.previous.log':'FF8_geometry.log';
     fields.set('attachment',new File([data.log],filename,{type:'text/plain;charset=utf-8'}));
   }
 },{once:true});
 document.body.appendChild(form);form.submit();
}
function downloadFile(contents,type,name){const link=document.createElement('a');
 link.href=URL.createObjectURL(new Blob([contents],{type}));link.download=name;link.click();setTimeout(()=>URL.revokeObjectURL(link.href),10000);}
$('download').onclick=()=>downloadFile($('preview').value,'text/plain;charset=utf-8',logName());
$('save').onclick=()=>downloadFile(JSON.stringify(payload(),null,2),'application/json','FF8-Reborn-report.json');
$('report').onsubmit=async event=>{
 event.preventDefault();if(!endpoint||$('send').disabled)return;
 const data=payload();if(!data.description){$('description').focus();return;}
 if(providerForm||googleForm){submitToProvider(data);return;}
 $('send').disabled=true;$('status').textContent=t[13];
 const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),25000);
 try{const res=await fetch(endpoint,{method:'POST',credentials:'omit',redirect:'error',headers:{'Content-Type':'application/json'},body:JSON.stringify(data),signal:controller.signal});
 if(!res.ok||(await res.json()).accepted!==true)throw Error();$('status').textContent=t[14];}
 catch{$('send').disabled=false;$('status').textContent=t[15];}finally{clearTimeout(timer);}
};
</script>
)FF8REPORT"
