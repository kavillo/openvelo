/* The phone page of ov_upload.c. One source for both languages: each visible text is T("Italian", "English").
 * No apostrophe inside a text: it would end the quoted attribute or JavaScript string around it.
 * Everything is in this one text, with no picture and no font of its own: the colours are those of the device themes
 * (ov_theme.c), day or night as the phone is set. The ids are the names the script uses.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#define OV_PAGE_CSS \
    ":root{color-scheme:light dark;--b:#f2f4f7;--s:#fff;--l:#d3d9e1;--t:#14181d;--m:#59646f;--a:#1266f1;--i:#fff}" \
    "@media(prefers-color-scheme:dark){:root{--b:#101418;--s:#1a1e24;--l:#2d343e;--t:#f2f5f8;--m:#9aa5b1;--a:#4d94ff;--i:#000}}" \
    "*{box-sizing:border-box}body{font:17px/1.4 system-ui,sans-serif;background:var(--b);color:var(--t);max-width:560px;margin:auto;padding:16px}" \
    "h1{font-size:26px;margin:4px 0 16px}h2{font-size:19px;margin:0 0 4px}p{color:var(--m);font-size:15px;margin:0 0 12px}" \
    "section{background:var(--s);border:1px solid var(--l);border-radius:14px;padding:16px;margin-bottom:16px}" \
    "label{display:block;color:var(--m);font-size:14px;margin-bottom:12px}" \
    "input{display:block;width:100%;font:inherit;font-size:17px;color:var(--t);background:var(--b);border:1px solid var(--l);border-radius:10px;padding:11px;margin:4px 0 12px}" \
    "label input{margin-bottom:0}button{width:100%;font:inherit;font-weight:600;color:var(--i);background:var(--a);border:0;border-radius:10px;padding:13px}" \
    "button:disabled{opacity:.5}output{display:block;white-space:pre-line;overflow-wrap:anywhere;margin-top:10px}output:empty{display:none}" \
    "#r{max-height:320px;overflow:auto}#r a{display:flex;justify-content:space-between;color:var(--a);text-decoration:none;padding:12px 0;border-top:1px solid var(--l)}" \
    "#r span{color:var(--m);font-size:14px}"
#define OV_PAGE(T) \
    "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'>" \
    "<title>OpenVelo</title><style>" OV_PAGE_CSS "</style><h1>OpenVelo</h1>" \
    "<section><h2>" T("Le tue corse", "Your rides") "</h2>" \
    "<p>" T("Tocca una corsa per scaricare il file .fit.", "Tap a ride to download the .fit file.") "</p><div id=r>...</div></section>" \
    "<section><h2>" T("Invia percorsi", "Send routes") "</h2><p>" \
    T("Puoi scegliere pi&ugrave; file insieme.", "You can choose several files together.") "</p>" \
    "<input type=file id=f accept='.gpx' multiple><button id=b>" T("Invia", "Send") "</button><output id=m></output></section>" \
    "<section><h2>" T("Invia una mappa", "Send a map") "</h2><p>" \
    T("File .map, .ovroads o .ovtowns. Riavvia il dispositivo dopo l'invio.", "A .map, .ovroads or .ovtowns file. Restart the device after sending.") "</p>" \
    "<input type=file id=g accept='.map,.ovroads,.ovtowns'><button id=h>" T("Invia la mappa", "Send the map") "</button><output id=q></output></section>" \
    "<section><h2>" T("Nomi", "Names") "</h2><p>" T("Cambia quelli che vuoi, poi salva.", "Change the ones you want, then save.") "</p>" \
    "<label>" T("Il tuo nome", "Your name") "<input id=n name=name maxlength=23 autocomplete=off></label>" \
    "<div id=k></div><button id=c disabled>" T("Salva i nomi", "Save the names") "</button><output id=o></output></section>" \
    "<section><h2>" T("Rete Wi-Fi", "Wi-Fi network") "</h2><p>" \
    T("Per aggiornare ora e GPS da casa. Il dispositivo la ricorda.", "To update time and GPS at home. The device remembers it.") "</p>" \
    "<label>" T("Nome della rete", "Network name") "<input id=s maxlength=32 autocapitalize=off></label>" \
    "<label>Password<input id=w maxlength=64 autocapitalize=off autocomplete=off></label>" \
    "<button id=d>" T("Salva la rete", "Save the network") "</button><output id=e></output></section>" \
    "<script>async function send(url,body,out){out.textContent='" T("Invio...", "Sending...") "';try{const r=await fetch(url,{method:'POST',body});" \
    "out.textContent=await r.text();return r.ok}catch(x){out.textContent='" T("Invio non riuscito", "Sending failed") "'}}" \
    "b.onclick=async()=>{const l=[...f.files],z=l.length;let y=0,v='';if(!z){m.textContent='" T("Scegli un file GPX", "Choose a GPX file") "';return}" \
    "b.disabled=true;for(let i=0;i<z;i++){m.textContent='" T("Invio", "Sending") " '+(i+1)+'/'+z+'...';let u='" T("Invio non riuscito", "Sending failed") "';" \
    "try{const r=await fetch('/upload?t='+Math.floor(Date.now()/1000)+'&i='+(i+1)+'&n='+z+'&name='+encodeURIComponent(l[i].name),{method:'POST',body:l[i]});" \
    "u=await r.text();if(r.ok){y++;if(z>1)continue}}catch(x){}v+=(z>1?l[i].name+': ':'')+u+'\\n'}" \
    "m.textContent=(z>1?'" T("Percorsi ricevuti", "Routes received") ": '+y+'/'+z+'\\n':'')+v;b.disabled=false};" \
    "h.onclick=()=>{const x=g.files[0];if(!x){q.textContent='" T("Scegli un file", "Choose a file") "';return}" \
    "send('/map?name='+encodeURIComponent(x.name),x,q)};" \
    /* the names there are now, one "key=name" on each line; only the changed ones go back, so a name given by the device
     * still follows its language */ \
    "const names=[n];async function load(){try{const r=await fetch('/names');if(!r.ok)throw 0;for(const l of (await r.text()).split('\\n')){" \
    "const i=l.indexOf('='),d=l.slice(0,i);if(i<1)continue;let x=n;if(d!='name'){const z=document.createElement('label');" \
    "z.textContent=(d[0]=='b'?'" T("Bici", "Bike") "':'" T("Attivit\xC3\xA0", "Activity") "')+' '+(+d[1]+1);" \
    "x=document.createElement('input');x.name=d;x.maxLength=23;x.autocomplete='off';z.append(x);k.append(z);names.push(x)}x.defaultValue=l.slice(i+1)}" \
    "c.disabled=false}catch(x){o.textContent='" T("Nomi non disponibili, ricarica la pagina", "Names not available, reload the page") "'}}" \
    "c.onclick=async()=>{const p=new URLSearchParams();for(const x of names)if(!x.value.trim())x.value=x.defaultValue;" \
    "const l=names.filter(x=>x.value!=x.defaultValue);if(!l.length){o.textContent='" T("Nessun nome cambiato", "No name changed") "';return}" \
    "for(const x of l)p.set(x.name,x.value);if(await send('/profile',p.toString(),o))for(const x of l)x.defaultValue=p.get(x.name)};" \
    "d.onclick=()=>{const p=new URLSearchParams();p.set('ssid',s.value);p.set('pass',w.value);send('/wifi',p.toString(),e)};" \
    "load().then(()=>fetch('/rides')).then(x=>x.text()).then(t=>{r.innerHTML=t||'" T("Nessuna corsa", "No rides") "'}).catch(()=>{r.textContent='" \
    T("Elenco non disponibile", "List not available") "'})</script>"

#define OV_PAGE_IT(it, en) it
#define OV_PAGE_EN(it, en) en
static const char k_page_it[] = OV_PAGE(OV_PAGE_IT);
static const char k_page_en[] = OV_PAGE(OV_PAGE_EN);
