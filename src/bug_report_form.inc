R"FF8REPORT(
<meta name="referrer" content="no-referrer"><title>FF8 Reborn</title>
<style>
:root{color-scheme:dark;font:16px/1.45 system-ui;background:#111921;color:#edf3fa}
main{max-width:42rem;margin:auto;padding:1rem}h1{margin:.1em 0}
form{display:grid;gap:.8rem}label,details{display:grid;gap:.25rem}
input,textarea,select,button{box-sizing:border-box;width:100%;font:inherit;padding:.55rem;border:1px solid #627280;border-radius:.35rem}
textarea{resize:vertical}button{cursor:pointer;background:#243544;color:white}
button[type=submit]{background:#105a76}button:disabled{opacity:.6} #preview{font:13px monospace} [hidden]{display:none}
</style>
<main><small>FF8 Reborn</small><h1 id="heading"></h1><p id="version"></p>
<form id="report"><label><span id="categoryLabel"></span><select id="category" required></select></label>
<label><span id="descriptionLabel"></span><textarea id="description" rows="4" maxlength="4000" required></textarea></label>
<label><span id="nameLabel"></span><input id="reporter" maxlength="80" autocomplete="name"></label>
<label><span id="emailLabel"></span><input id="email" type="email" maxlength="254" autocomplete="email"></label>
<label><span id="sessionLabel"></span><select id="session"></select></label>
<details id="review"><summary id="reviewLabel"></summary><textarea id="preview" rows="8" aria-labelledby="reviewLabel"></textarea></details>
<button type="submit" id="send"></button><button type="button" id="save"></button><output aria-live="polite" id="status"></output></form></main>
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
function refreshLog(){const el=$($('session').value);$('preview').value=el?el.value:'';$('review').hidden=!el;}
$('session').onchange=refreshLog;refreshLog();
$('reviewLabel').textContent=t[9];$('send').textContent=t[10];$('save').textContent=t[11];
let endpoint;
try{const url=new URL($('endpoint').value);if(url.protocol==='https:'&&!url.username&&!url.password)endpoint=url.href;}catch{}
// FormSubmit's native multipart endpoint accepts real file attachments and displays
// its confirmation (or CAPTCHA) in the browser. Only enable it for an activated ID.
const providerForm=endpoint&&new URL(endpoint).origin==='https://formsubmit.co';
if(providerForm&&!/^\/[a-f0-9]{32}\/?$/i.test(new URL(endpoint).pathname))endpoint=undefined;
if(!endpoint){$('send').disabled=true;$('status').textContent=t[12];}
else if(providerForm){$('status').textContent={
 en:'Delivery via FormSubmit.',es:'El envío se realiza a través de FormSubmit.',fr:'Envoi via FormSubmit.',
 de:'Versand über FormSubmit.',it:'Invio tramite FormSubmit.',ja:'FormSubmit 経由で送信します。'
}[locale];}
function payload(){return {category:$('category').value,description:$('description').value.trim(),name:$('reporter').value.trim(),email:$('email').value.trim(),build:$('build').value,session:$('session').value,log:$('preview').value};}
function submitToFormSubmit(data){
 document.getElementById('providerPost')?.remove();
 const form=document.createElement('form');form.id='providerPost';
 form.method='post';form.enctype='multipart/form-data';form.action=endpoint;form.hidden=true;
 form.addEventListener('formdata',event=>{
   const fields=event.formData;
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
$('save').onclick=()=>{const data=payload(),blob=new Blob([JSON.stringify(data,null,2)],{type:'application/json'}),link=document.createElement('a');
 link.href=URL.createObjectURL(blob);link.download='FF8-Reborn-report.json';link.click();setTimeout(()=>URL.revokeObjectURL(link.href),10000);};
$('report').onsubmit=async event=>{
 event.preventDefault();if(!endpoint||$('send').disabled)return;
 const data=payload();if(!data.description){$('description').focus();return;}
 if(providerForm){submitToFormSubmit(data);return;}
 $('send').disabled=true;$('status').textContent=t[13];
 const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),25000);
 try{const res=await fetch(endpoint,{method:'POST',credentials:'omit',redirect:'error',headers:{'Content-Type':'application/json'},body:JSON.stringify(data),signal:controller.signal});
 if(!res.ok||(await res.json()).accepted!==true)throw Error();$('status').textContent=t[14];}
 catch{$('send').disabled=false;$('status').textContent=t[15];}finally{clearTimeout(timer);}
};
</script>
)FF8REPORT"
