/* The setup page served to the phone. Plain HTML + a little JavaScript,
 * dark theme with the turquoise accent, Turkish or English by the device
 * language. No external resources: the phone has no internet while it is
 * on the setup network. */
#include "kfb_prov_priv.h"

static const char PAGE_HEAD[] =
    "<!DOCTYPE html><html><head><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>Kanguru Fridge Buddy</title><style>"
    "body{margin:0;background:#000;color:#fff;font:16px system-ui,sans-serif}"
    "main{max-width:420px;margin:0 auto;padding:24px 18px}"
    "h1{color:#2EC4B6;font-size:22px;margin:0 0 4px}"
    "p{color:#8A9BA8;margin:6px 0 18px}"
    "label{display:block;margin:14px 0 6px;color:#8A9BA8;font-size:14px}"
    "select,input{width:100%;box-sizing:border-box;padding:12px;border-radius:12px;border:1px solid #22303A;"
    "background:#0B1214;color:#fff;font-size:16px}"
    "button{width:100%;margin-top:20px;padding:14px;border:0;border-radius:24px;background:#2EC4B6;"
    "color:#000;font-size:17px;font-weight:600}"
    "button:disabled{opacity:.5}"
    "#st{margin-top:18px;padding:12px;border-radius:12px;background:#10191C;display:none}"
    ".ok{color:#5CC97B}.bad{color:#F2A541}"
    "small{color:#8A9BA8}"
    "</style></head><body><main>";

static const char PAGE_BODY_TR[] =
    "<h1>Kanguru Fridge Buddy</h1><p>Cihazın bağlanacağı ev ağını seç.</p>"
    "<form id=f><label>Wi-Fi ağı</label><select id=s></select>"
    "<input id=h placeholder='Gizli ağ adı' style='display:none;margin-top:8px'>"
    "<label>Şifre</label><input id=p type=password autocomplete=off placeholder='Açık ağ ise boş bırak'>"
    "<label><input type=checkbox id=v style='width:auto'> Şifreyi göster</label>"
    "<button id=b>Bağlan</button></form><div id=st></div>"
    "<p><small>Şifre yalnızca cihazda saklanır.</small></p>";

static const char PAGE_BODY_EN[] =
    "<h1>Kanguru Fridge Buddy</h1><p>Choose the home network for the device.</p>"
    "<form id=f><label>Wi-Fi network</label><select id=s></select>"
    "<input id=h placeholder='Hidden network name' style='display:none;margin-top:8px'>"
    "<label>Password</label><input id=p type=password autocomplete=off placeholder='Leave empty for an open network'>"
    "<label><input type=checkbox id=v style='width:auto'> Show password</label>"
    "<button id=b>Connect</button></form><div id=st></div>"
    "<p><small>The password is stored on the device only.</small></p>";

/* T: texts in the device language, passed in as a JS object. */
static const char PAGE_SCRIPT[] =
    "<script>"
    "const $=i=>document.getElementById(i);"
    "fetch('/api/scan').then(r=>r.json()).then(l=>{"
    "l.forEach(a=>{const o=document.createElement('option');o.value=a.s;"
    "o.textContent=a.s+'  '+(a.r>-60?'\\u2582\\u2584\\u2586':a.r>-75?'\\u2582\\u2584':'\\u2582')+(a.o?'':' \\u{1F512}');"
    "$('s').appendChild(o)});"
    "const o=document.createElement('option');o.value='';o.textContent=T.hidden;$('s').appendChild(o)});"
    "$('s').onchange=()=>{$('h').style.display=$('s').value?'none':'block'};"
    "$('v').onchange=()=>{$('p').type=$('v').checked?'text':'password'};"
    "function poll(){fetch('/api/status').then(r=>r.json()).then(j=>{"
    "const st=$('st');st.style.display='block';"
    "if(j.state=='testing'){st.className='';st.textContent=T.testing;setTimeout(poll,1000)}"
    "else if(j.state=='ok'){st.className='ok';st.textContent=T.ok}"
    "else if(j.state=='failed'){st.className='bad';st.textContent=T.failed+' ('+j.reason+')';$('b').disabled=false}"
    "else setTimeout(poll,1000)}).catch(()=>setTimeout(poll,1500))}"
    "$('f').onsubmit=e=>{e.preventDefault();const s=$('s').value||$('h').value;if(!s)return;"
    "$('b').disabled=true;$('st').style.display='block';$('st').className='';$('st').textContent=T.testing;"
    "fetch('/api/wifi',{method:'POST',headers:{'Content-Type':'application/json'},"
    "body:JSON.stringify({ssid:s,pass:$('p').value})}).then(r=>{if(r.ok)setTimeout(poll,1500);"
    "else{$('st').className='bad';$('st').textContent=T.bad;$('b').disabled=false}})"
    ".catch(()=>setTimeout(poll,2000))};"
    "</script></main></body></html>";

static const char T_TR[] =
    "<script>const T={hidden:'Diğer (gizli ağ)…',testing:'Bağlanılıyor… Cihazın ekranına da bakabilirsin.',"
    "ok:'Bağlandı! Kurulum cihazda devam ediyor, bu sayfayı kapatabilirsin.',"
    "failed:'Bağlanamadı. Şifreyi kontrol edip tekrar dene',bad:'Ağ adı veya şifre geçersiz (şifre 8-64 karakter).'}"
    "</script>";
static const char T_EN[] =
    "<script>const T={hidden:'Other (hidden network)…',testing:'Connecting… You can also watch the device screen.',"
    "ok:'Connected! Setup continues on the device, you can close this page.',"
    "failed:'Could not connect. Check the password and try again',bad:'Invalid network name or password (8-64 characters).'}"
    "</script>";

esp_err_t kfb_prov_send_page(httpd_req_t *req, bool turkish)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = httpd_resp_send_chunk(req, PAGE_HEAD, HTTPD_RESP_USE_STRLEN);
    if (err == ESP_OK) {
        err = httpd_resp_send_chunk(req, turkish ? PAGE_BODY_TR : PAGE_BODY_EN, HTTPD_RESP_USE_STRLEN);
    }
    if (err == ESP_OK) {
        err = httpd_resp_send_chunk(req, turkish ? T_TR : T_EN, HTTPD_RESP_USE_STRLEN);
    }
    if (err == ESP_OK) {
        err = httpd_resp_send_chunk(req, PAGE_SCRIPT, HTTPD_RESP_USE_STRLEN);
    }
    if (err == ESP_OK) {
        err = httpd_resp_send_chunk(req, NULL, 0);
    }
    return err;
}
