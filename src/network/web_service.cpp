#include "network/web_service.h"

#include "config.h"
#include "diag/diag_console.h"
#include "network/fluidnc_client.h"
#include "network/web_log.h"

#include "core/reliability.h"
#include <WebServer.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <mbedtls/base64.h>

#include <atomic>
#include "ui/upload_manager.h"
#include <cstring>
#include <stdlib.h>

static WebServer server(80);
static bool s_started = false;
static bool s_listening = false;

static char s_sta_ssid[33] = {};
static char s_sta_pw[64] = {};
static char s_web_pw[41] = {};

static const char* s_ota_error = nullptr;
// WebServer processes one multipart request at a time on webTask.
static uint8_t* stagedImage=nullptr;
static size_t usedBytes=0,capacity=0;
static bool receiving=false,complete=false;
static const esp_partition_t* destination=nullptr;

static const char* k_hdrs[] = {"Authorization", "Last-Event-ID"};

static void loadCreds() {
    Preferences prefs;
    if (!prefs.begin(PREFS_SYSTEM_NAMESPACE, true)) return;
    prefs.getString("sta_ssid", s_sta_ssid, sizeof(s_sta_ssid));
    prefs.getString("sta_pw", s_sta_pw, sizeof(s_sta_pw));
    prefs.getString("web_pw", s_web_pw, sizeof(s_web_pw));
    prefs.end();
}

static bool passwordMatches() {
    if (s_web_pw[0] == '\0') return true;
    if (!server.hasHeader("Authorization")) return false;
    String header = server.header("Authorization");
    if (!header.startsWith("Basic ")) return false;
    String b64 = header.substring(6);
    b64.trim();
    unsigned char out[96];
    size_t olen = 0;
    int rc = mbedtls_base64_decode(out, sizeof(out) - 1, &olen,
                                   reinterpret_cast<const unsigned char*>(b64.c_str()),
                                   b64.length());
    if (rc != 0 || olen == 0) return false;
    out[olen] = 0;
    char* colon = strchr(reinterpret_cast<char*>(out), ':');
    const char* pw = colon ? colon + 1 : reinterpret_cast<char*>(out);
    return strcmp(pw, s_web_pw) == 0;
}

static bool allow() {
    if (passwordMatches()) return true;
    server.requestAuthentication(BASIC_AUTH, "FluidTouch");
    return false;
}

// Only the HTTP task owns the image. The machine task can veto a transfer.
static std::atomic<bool> otaRunning{false}, motionSeen{false};
// Set at beginTransfer when the controller was connected and not already
// disconnected, so a later Run/Jog/Hold/Home/SD can abort this upload.
// A disconnect by itself never sets this and never cancels OTA.
static bool motionAbortArmed=false;
bool WebService::otaActive() { return otaRunning.load(); }
void WebService::noteMachineActivity() {
    if (otaRunning.load()) motionSeen.store(true);
}
static bool motionActive() {
    const FluidNCStatus& st = FluidNCClient::getStatus();
    return st.state==STATE_RUN || st.state==STATE_JOG || st.state==STATE_HOLD ||
           st.state==STATE_HOME || st.is_sd_printing ||
           FluidNCClient::isXModemTransferActive() || UploadManager::isUploading();
}
static void beginTransfer() {
    motionSeen=false;
    const FluidNCStatus& st = FluidNCClient::getStatus();
    motionAbortArmed = st.is_connected && st.state != STATE_DISCONNECTED;
    otaRunning=true;
}
static bool machineBusy() {
    // Starting an upload: Run/Jog/Hold/Home/SD (and a file/xmodem transfer)
    // block. Disconnected does not.
    if (!otaRunning.load()) return motionActive();
    // In progress: abort only if this upload started on a live, motion-capable
    // link and the controller then entered an active motion state.
    if (!motionAbortArmed) return false;
    return motionSeen.load() || motionActive();
}

static const char* stateName(MachineState state) {
    switch (state) {
        case STATE_IDLE: return "Idle";
        case STATE_RUN: return "Run";
        case STATE_HOLD: return "Hold";
        case STATE_JOG: return "Jog";
        case STATE_ALARM: return "Alarm";
        case STATE_DOOR: return "Door";
        case STATE_CHECK: return "Check";
        case STATE_HOME: return "Home";
        case STATE_SLEEP: return "Sleep";
        case STATE_DISCONNECTED: return "Disconnected";
        default: return "Unknown";
    }
}

static const char k_logs_page[] = R"HTML(<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>FluidTouch &middot; Diagnostics</title>
<style>
*{box-sizing:border-box}
:root{color-scheme:dark;--edge:#2c3e49;--accent:#55e2c0;--muted:#a0b5c1}
body{margin:0;background:#0c141b;color:#e5eff4;font:14px/1.45 system-ui,sans-serif;height:100vh;height:100dvh;overflow:hidden;display:grid;grid-template-rows:auto minmax(0,1fr);padding:0 clamp(8px,3vw,40px) clamp(8px,3vw,32px)}
header,nav,.bar,form,.tools{display:flex;align-items:center;gap:10px}
header,.bar{justify-content:space-between}
header{padding:16px 0}
strong{font-size:19px;letter-spacing:-.6px}
strong span,a,.prompt{color:var(--accent)}
a{text-decoration:none}
a:hover{text-decoration:underline}
main,dialog{background:#14212b;border:1px solid var(--edge);border-radius:12px;overflow:hidden}
main{display:grid;grid-template-rows:auto minmax(0,1fr) auto;min-width:0}
.bar,form{padding:10px 14px}
h1,h2{margin:0;font-size:16px}
input,button{font:inherit;color:inherit;min-width:0;padding:8px 12px;background:#1b2d39;border:1px solid #3d5261;border-radius:7px}
button,label{cursor:pointer}
button:hover{border-color:var(--accent)}
button[type=submit]{background:var(--accent);color:#072620;border:0;font-weight:650}
input{background:#0b151e;accent-color:var(--accent)}
input[type=checkbox]{vertical-align:middle}
:focus-visible{outline:2px solid var(--accent);outline-offset:-2px}
#log{margin:0;min-height:0;min-width:0;overflow:auto;overscroll-behavior:contain;scrollbar-gutter:stable;overflow-anchor:none;white-space:pre-wrap;overflow-wrap:anywhere;background:#080f15;color:#d2e2eb;font:13px/1.65 ui-monospace,Consolas,monospace;padding:14px 16px;border-block:1px solid var(--edge)}
#log:empty:before{content:"Waiting for log messages\2026";color:var(--muted)}
#cmd{display:grid;grid-template-columns:auto minmax(0,1fr) auto;gap:6px}
#cmdtext{font:14px/1.5 ui-monospace,monospace;width:100%}
.prompt{font:700 18px monospace}
output{display:block;grid-column:1/-1;color:var(--muted);overflow:auto;max-height:12vh;overflow-wrap:anywhere}
output:empty{display:none}
dialog{width:min(440px,94vw);max-height:90dvh;overflow:auto;padding:18px;color:inherit}
dialog::backdrop{background:#03090dcc}
dialog form{padding:14px 0;display:grid;align-items:stretch;border-top:1px solid var(--edge)}
dialog .bar{padding:0 0 12px}
small{color:var(--muted)}
@media(max-width:540px),(max-height:440px){
 header,.bar,form{padding:6px}body{font-size:12px}strong{font-size:16px}h1{font-size:14px}
 nav,.tools{gap:6px}button,input{padding:6px 8px}#log{padding:9px;font-size:12px}
}
</style></head><body>
<header><strong>Fluid<span>Touch</span></strong><nav><a href="/update">Firmware update</a><button id="settings">Settings</button></nav></header>
<main>
<div class="bar"><h1>Panel log</h1><div class="tools">
<label><input id="follow" type="checkbox" checked> Auto-scroll</label>
<button id="clear" type="button">Clear</button></div></div>
<pre id="log" tabindex="0" aria-label="Panel log messages"></pre>
<form id="cmd"><span class="prompt" aria-hidden="true">&gt;</span>
<input id="cmdtext" aria-label="Diagnostic command" placeholder="Diagnostic command" autocomplete="off" spellcheck="false" required>
<button type="submit">Send</button><output id="cmdmsg"></output></form>
</main>
<dialog id="panel">
<a href="/logs/history">Crash history</a><div class="bar"><h2>Panel settings</h2><button id="close">Close</button></div>
<form id="sta"><b>Wi-Fi</b>
<input name="ssid" aria-label="Network name" placeholder="Network name (SSID)" required maxlength="32">
<input name="password" type="password" aria-label="Wi-Fi password" placeholder="Wi-Fi password" maxlength="63">
<button type="submit">Save panel Wi-Fi</button><output></output></form>
<form id="pw"><b>Web access</b><small>Any username works. Saving an empty password disables login.</small>
<input name="password" type="password" aria-label="Web password" placeholder="Web password" maxlength="40">
<button type="submit">Save web password</button><output></output></form>
<small>During UART connection, the log includes received lines and byte counts. Remote commands exclude tap, click, press, release, swipe, factoryreset, wifiset and wifitest.</small>
</dialog>
<script>
const byId=id=>document.getElementById(id);
const log=byId('log'), follow=byId('follow'), panel=byId('panel');
byId('settings').onclick=()=>panel.showModal();
byId('close').onclick=()=>panel.close();
function tail(){if(follow.checked) log.scrollTop=log.scrollHeight;}
follow.onchange=tail;
new ResizeObserver(tail).observe(log);
const es=new EventSource('/logs/stream');
let length=0;
es.onmessage=ev=>{
  if(!ev.data)return;
  const text=ev.data+'\n';
  log.append(document.createTextNode(text));
  length+=text.length;
  if(length>80000){
    const height=log.scrollHeight,top=log.scrollTop;
    while(length>60000 && log.childNodes.length>1){
      length-=log.firstChild.length;
      log.firstChild.remove();
    }
    if(!follow.checked)log.scrollTop=top-(height-log.scrollHeight);
  }
  tail();
};
async function post(url,body){
  const r=await fetch(url,{method:'POST',body});
  const msg=await r.text();
  if(!r.ok)throw Error(msg||r.statusText);
  return msg;
}
byId('clear').onclick=async()=>{
  try{await post('/logs/clear');log.replaceChildren();length=0;byId('cmdmsg').textContent='';}
  catch(e){byId('cmdmsg').textContent=e.message;}
};
function bind(id,url){
  const form=byId(id),out=form.querySelector('output');
  form.onsubmit=async ev=>{
    ev.preventDefault();
    if(id==='pw'&&!form.elements.password.value&&!confirm('Disable web login?'))return;
    const body=id==='cmd'?new URLSearchParams({cmd:byId('cmdtext').value}):new URLSearchParams(new FormData(form));
    try{out.textContent=await post(url,body);}
    catch(e){out.textContent=e.message;}
  };
}
bind('cmd','/logs/cmd');
bind('sta','/logs/station');
bind('pw','/logs/password');
</script></body></html>)HTML";

static void handleLogs() {
    if (!allow()) return;
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "text/html", k_logs_page);
}

static uint8_t* rawBuf(size_t* cap) {
    static uint8_t* buf = nullptr;
    static size_t n = 0;
    if (!buf) {
        n = 20 * 1024;
        buf = static_cast<uint8_t*>(heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!buf) {
            n = 4096;
            buf = static_cast<uint8_t*>(malloc(n));
        }
    }
    *cap = buf ? n : 0;
    return buf;
}

static char* sseBuf(size_t* cap) {
    static char* buf = nullptr;
    static size_t n = 0;
    if (!buf) {
        n = 28 * 1024;
        buf = static_cast<char*>(heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!buf) {
            n = 6 * 1024;
            buf = static_cast<char*>(malloc(n));
        }
    }
    *cap = buf ? n : 0;
    return buf;
}

static void handleStream() {
    if (!allow()) return;
    if (WebService::otaActive()) {
        // Keep the EventSource alive without competing for the upload socket.
        server.send(200,"text/event-stream","retry: 2500\n: firmware upload\n\n");
        return;
    }
    uint32_t from = 0;
    if (server.hasHeader("Last-Event-ID")) {
        from = strtoul(server.header("Last-Event-ID").c_str(), nullptr, 10);
    }
    size_t raw_cap = 0;
    uint8_t* raw = rawBuf(&raw_cap);
    size_t sse_cap = 0;
    char* out = sseBuf(&sse_cap);
    if (!raw || !out || raw_cap == 0 || sse_cap < 64) {
        server.send(500, "text/plain", "log buffer unavailable");
        return;
    }
    uint32_t next = from;
    size_t n = webLogRead(from, raw, raw_cap, &next);
    // The id is patched after formatting so a full ring that does not fit
    // this response is not marked as already delivered.
    int head = snprintf(out, sse_cap, "retry: 400\nid: %010lu\n", 0UL);
    if (head < 0) head = 0;
    size_t used = static_cast<size_t>(head);
    if (used >= sse_cap) used = sse_cap - 1;
    size_t id_at = used;
    bool at_line = true;
    size_t consumed = 0;
    for (size_t i = 0; i < n && used + 8 < sse_cap; i++) {
        unsigned char c = raw[i];
        consumed = i + 1;
        if (c == '\r') continue;
        if (c == '\n') {
            out[used++] = '\n';
            at_line = true;
            continue;
        }
        if (at_line) {
            memcpy(out + used, "data: ", 6);
            used += 6;
            at_line = false;
        }
        if (c < 32 || c > 126) c = '.';
        out[used++] = static_cast<char>(c);
    }
    uint32_t id = next;
    if (n > 0 && consumed < n) id = next - static_cast<uint32_t>(n - consumed);
    char idbuf[16];
    snprintf(idbuf, sizeof(idbuf), "%010lu", static_cast<unsigned long>(id));
    if (id_at >= 11) memcpy(out + id_at - 11, idbuf, 10);
    if (used + 2 < sse_cap) {
        out[used++] = '\n';
        out[used++] = '\n';
    }
    server.sendHeader("Cache-Control", "no-cache");
    server.sendHeader("Connection", "close");
    server.setContentLength(used);
    server.send(200, "text/event-stream", "");
    server.sendContent(out, used);
}

static void handleClear() {
    if (!allow()) return;
    webLogClear();
    server.send(200, "text/plain", "cleared");
}

static void handleCmd() {
    if (!allow()) return;
#if ENABLE_DIAG_CONSOLE
    String cmd = server.arg("cmd");
    cmd.trim();
    if (cmd.length() == 0 || cmd.length() > 140) {
        server.send(400, "text/plain", "empty command");
        return;
    }
    char line[160];
    strncpy(line, cmd.c_str(), sizeof(line) - 1);
    line[sizeof(line) - 1] = '\0';
    if (!diagSubmitWeb(line)) {
        server.send(503, "text/plain", "console busy");
        return;
    }
    server.send(200, "text/plain", "OK");
#else
    server.send(404, "text/plain", "diagnostic console is not in this build");
#endif
}

static void handlePassword() {
    if (!allow()) return;
    String pw = server.arg("password");
    if (pw.length() > 40) {
        server.send(400, "text/plain", "too long");
        return;
    }
    WebService::setWebPassword(pw.c_str());
    server.send(200, "text/plain", pw.length() ? "web password saved" : "web password cleared");
}

static void handleStation() {
    if (!allow()) return;
    String ssid = server.arg("ssid");
    String pw = server.arg("password");
    ssid.trim();
    if (ssid.length() == 0 || ssid.length() > 32 || pw.length() > 63) {
        server.send(400, "text/plain", "ssid required, max 32 / password max 63");
        return;
    }
    WebService::setStation(ssid.c_str(), pw.c_str());
    server.send(200, "text/plain", "panel Wi-Fi saved");
}

static void handleUpdatePage() {
    if (!allow()) return;
    bool slot = esp_ota_get_next_update_partition(nullptr) != nullptr;
    MachineState state = FluidNCClient::getStatus().state;
    String html;
    html.reserve(8500);
    html += R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>FluidTouch &middot; Firmware update</title>
<style>
*{box-sizing:border-box}
:root{color-scheme:dark;--accent:#55e2c0;--edge:#2c3e49;--muted:#a0b5c1}
body{margin:0;background:#0c141b;color:#e5eff4;font:14px/1.5 system-ui,sans-serif;padding:0 clamp(12px,3vw,40px) 22px}
header,.row,section,footer{display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap}
header{padding:16px 0}
strong{font-size:19px;letter-spacing:-.6px}
strong span,a,code{color:var(--accent)}
a{text-decoration:none}a:hover{text-decoration:underline}
main{max-width:720px;margin:clamp(8px,6vh,72px) auto;background:#14212b;border:1px solid var(--edge);border-radius:14px}
article,footer{padding:clamp(16px,3vw,28px)}
h1{font-size:clamp(22px,4vw,28px);margin:0;letter-spacing:-.6px}
p{color:var(--muted);margin:6px 0 16px}
section{border-block:1px solid var(--edge);padding:14px 0;margin-bottom:18px;justify-content:start;gap:12px 36px;color:var(--muted)}
b{color:#e5eff4;margin-left:8px}
button{background:#1b2d39;border:1px solid #3d5261;border-radius:7px;padding:9px 14px;color:inherit;font:inherit;font-weight:600;cursor:pointer}
button:hover{border-color:var(--accent)}
button:disabled{opacity:.5;cursor:default}
#go{background:var(--accent);color:#072620;border:0}
#pick{background:#080f15;border:1px dashed #547282;border-radius:9px;padding:18px}
#file{overflow-wrap:anywhere;flex:1 1 180px}
small{display:block;color:var(--muted);font-size:13px}
progress{width:100%;height:8px;display:block;margin:20px 0 8px;border:0;accent-color:var(--accent);border-radius:6px;overflow:hidden}
progress::-webkit-progress-bar{background:#304451}progress::-webkit-progress-value{background:var(--accent)}
#msg{overflow-wrap:anywhere;flex:1;font-size:13px}
.error{color:#ffac99}
footer{border-top:1px solid var(--edge);padding-block:18px}
footer small{flex:1 1 220px}
@media(max-width:480px){button{width:100%}main{margin-top:4px}section{gap:8px 16px}}
</style></head><body>
<header><strong>Fluid<span>Touch</span></strong><a href="/logs">&larr; Panel log</a></header>
<main><article>
<h1>Firmware update</h1>
<p>Choose the application image for your panel. Use <code>firmware.bin</code> from your PlatformIO build.</p>
<section><div>Machine<b id="state">)HTML";
    html += stateName(state);
    html += R"HTML(</b></div><div>OTA slot<b id="slot">)HTML";
    html += slot ? "Available" : "Unavailable";
    html += "</b></div><div>Target<b>";
    html += Reliability::target();
    html += "</b></div><div>Boot<b id=boot>";
    html += Reliability::status();
    html += "</b></div>";
    html += Reliability::canUpdate() ? "<div id=ready hidden>yes</div>" : "<div id=ready hidden>no</div>";
    html += R"HTML(<a href="/logs/history">Crash history</a></section>
<div id="pick" class="row"><div id="file">No file selected<small>Application image &middot; .bin</small></div>
<input hidden type="file" id="f" accept=".bin"><button id="choose">Choose file</button></div>
<progress max="100" value="0" id="bar" aria-label="Upload progress"></progress>
<div class="row"><output id="msg" role="status">Waiting for a file</output><span id="pct">0%</span></div>
</article><footer><small>Keep the panel powered until it restarts.</small>
<button id="go" disabled>Upload and reboot</button></footer></main>
<script>
const el=id=>document.getElementById(id),go=el('go'),choose=el('choose'),input=el('f');
const blocked=el('slot').textContent!=='Available'?'No OTA slot on this panel.':
 el('ready').textContent!=='yes'?el('boot').textContent+'. Refresh after boot checks.':
 ['Run','Jog','Hold','Home'].includes(el('state').textContent)?'Machine busy. Refresh after motion stops.':'';
let file=null;
function status(text,error=false){el('msg').textContent=text;el('msg').className=error?'error':'';}
function percent(n){el('bar').value=n;el('pct').textContent=n+'%';}
function select(f){
 file=null;go.disabled=true;percent(0);
 el('file').textContent=f?f.name:'No file selected';
 if(!f)return status('Waiting for a file');
 if(!/\.bin$/i.test(f.name)||/factory/i.test(f.name)||!f.size)
   return status('Choose a non-empty firmware.bin application image. Factory images are unsupported.',true);
 file=f;go.disabled=false;
 status('Ready to upload ('+(f.size/1048576).toFixed(2)+' MiB)');
}
if(blocked){choose.disabled=true;status(blocked,true);}
choose.onclick=()=>input.click();
input.onchange=()=>select(input.files[0]);
function fail(text){status(text,true);choose.disabled=false;go.disabled=!file;}
const chunkSize=32768;
let session='',offset=0;
input.addEventListener('change',()=>{session='';offset=0;go.textContent='Upload and reboot';});
function token(){
 return Array.from(crypto.getRandomValues(new Uint8Array(12)),v=>v.toString(16).padStart(2,'0')).join('');
}
async function sendPart(start,end){
 for(let attempt=0;attempt<5;attempt++){
  if(attempt){
   status('Connection interrupted. Retrying this block ('+attempt+'/4)...');
   await new Promise(resolve=>setTimeout(resolve,500*2**attempt));
  }else status('Sending firmware...');
  const body=new FormData();
  body.append('session',session);
  body.append('offset',String(start));
  body.append('size',String(file.size));
  body.append('part',file.slice(start,end),'part.bin');
  const controller=new AbortController();
  const timer=setTimeout(()=>controller.abort(),12000);
  let response,answer;
  try{
   response=await fetch('/update/part',{method:'POST',body,signal:controller.signal});
   answer=(await response.text()).trim();
  }catch(e){continue;}
  finally{clearTimeout(timer);}
  if(response.ok && answer===String(end))return;
  if(response.status>=500 || response.status===408)continue;
  session='';offset=0;
  throw Error(answer.slice(0,160)||'Panel refused the block. Restart the upload.');
 }
 throw Error('Connection interrupted. Resume within 2 minutes or select the file again.');
}
go.onclick=async()=>{
 if(!file||blocked||go.disabled)return;
 go.disabled=choose.disabled=true;
 if(!session){session=token();offset=0;percent(0);}
 try{
  while(offset<file.size){
   const end=Math.min(offset+chunkSize,file.size);
   await sendPart(offset,end);
   offset=end;
   percent(Math.floor(100*offset/file.size));
  }
 }catch(e){go.textContent=session?'Resume upload':'Upload and reboot';return fail(e.message);}
 status('Received. Checking image and writing flash. Keep power connected.');
 // Never replay the commit request. A dropped response can mean the panel rebooted.
 try{
  const r=await fetch('/update/commit',{method:'POST',body:new URLSearchParams({session})});
  const result=(await r.text()).trim();
  if(!r.ok || result!=='OK'){
   session='';offset=0;go.textContent='Upload and reboot';
   return fail(result.slice(0,160)||'Update rejected');
  }
  status('Restarting. Check boot status after 30 seconds of healthy UI operation.');
 }catch(e){status('Confirmation lost. Check the panel log before trying again.',true);}
};
</script></body></html>)HTML";
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "text/html", html);
}

static String sessionId;
static uint32_t lastPartMs=0;
static void discardUpload(const char* reason=nullptr) {
    otaRunning=false;
    motionSeen=false;
    motionAbortArmed=false;
    sessionId="";
    heap_caps_free(stagedImage);
    stagedImage=nullptr;
    usedBytes=capacity=0;
    receiving=complete=false;
    destination=nullptr;
    s_ota_error=reason;
}

static const char* installImage() {
    if (s_ota_error) return s_ota_error;
    if (!complete || !destination || !usedBytes || !stagedImage) return "Incomplete application";
    if (!Reliability::canUpdate()) return "Boot not confirmed or rollback unavailable";
    if (machineBusy()) return "Machine busy";
    const char* error=Reliability::checkImage(stagedImage,usedBytes);
    if (error) return error;
    if (machineBusy()) return "Machine busy";
    esp_ota_handle_t handle;
    esp_err_t rc=esp_ota_begin(destination,usedBytes,&handle);
    if (rc!=ESP_OK) return esp_err_to_name(rc);
    for (size_t at=0;at<usedBytes;) {
        if (machineBusy()) {
            esp_ota_abort(handle);
            return "Machine became busy";
        }
        size_t chunk=usedBytes-at;
        if (chunk>4096) chunk=4096;
        rc=esp_ota_write(handle,stagedImage+at,chunk);
        if (rc!=ESP_OK) {
            esp_ota_abort(handle);
            return esp_err_to_name(rc);
        }
        at+=chunk;
        if (at%65536==0) delay(1);
    }
    rc=esp_ota_end(handle);
    if (rc!=ESP_OK) return esp_err_to_name(rc);
    if (machineBusy()) return "Machine busy. Boot slot unchanged";
    rc=esp_ota_set_boot_partition(destination);
    return rc==ESP_OK ? nullptr : esp_err_to_name(rc);
}

static void handleUpdateDone() {
    if (sessionId.length() && !complete) return server.send(409,"text/plain","Block upload active");
    if (!passwordMatches()) {
        discardUpload();
        allow();
        return;
    }
    const char* err=installImage();
    webLogMirrorf("[OTA] %s\n",err?err:"verified, restarting");
    discardUpload();
    if (err) {
        server.send(409,"text/plain",err);
        return;
    }
    server.send(200,"text/plain","OK");
    delay(400);
    ESP.restart();
}

static void handleUpdateUpload() {
    HTTPUpload& upload=server.upload();
    if (sessionId.length()) return;
    if (upload.status==UPLOAD_FILE_START) {
        if (receiving || complete || s_ota_error) return discardUpload("Expected one application");
        if (!passwordMatches()) return discardUpload("Login required");
        if (!Reliability::canUpdate()) return discardUpload("Boot not confirmed or rollback unavailable");
        if (machineBusy()) return discardUpload("Machine busy");
        String name=upload.filename;
        name.toLowerCase();
        if (upload.name!="firmware" || !name.endsWith(".bin") || name.indexOf("factory")>=0)
            return discardUpload("Choose the application firmware.bin");
        destination=esp_ota_get_next_update_partition(nullptr);
        if (!destination || destination==esp_ota_get_running_partition())
            return discardUpload("No inactive OTA slot");
        beginTransfer();
        receiving=true;
    } else if (upload.status==UPLOAD_FILE_WRITE && receiving) {
        if (machineBusy()) return discardUpload("Machine busy");
        size_t n=upload.currentSize;
        if (!n) return;
        if (n>destination->size-usedBytes) return discardUpload("Image exceeds slot size");
        if (usedBytes+n>capacity) {
            size_t next=(usedBytes+n+262143u)&~size_t(262143u);
            if (next>destination->size) next=destination->size;
            void* buf=heap_caps_realloc(stagedImage,next,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
            if (!buf) return discardUpload("Insufficient free PSRAM to stage image");
            stagedImage=static_cast<uint8_t*>(buf);
            capacity=next;
        }
        memcpy(stagedImage+usedBytes,upload.buf,n);
        usedBytes+=n;
    } else if (upload.status==UPLOAD_FILE_END && receiving) {
        receiving=false;
        complete=usedBytes && usedBytes==upload.totalSize;
        if (!complete) discardUpload("Incomplete upload");
    } else if (upload.status==UPLOAD_FILE_ABORTED) {
        discardUpload();
    }
}

// A partial HTTP request never changes the acknowledged prefix. Only a
// complete block is copied to the image, and a repeated ACK is idempotent.
static constexpr size_t blockBytes=32768;
static uint8_t* block=nullptr;
static size_t blockUsed=0;
static bool blockDone=false,blockBad=false;
static void resetBlock() {
    heap_caps_free(block);
    block=nullptr;
    blockUsed=0;
    blockDone=blockBad=false;
}
static void readBlock() {
    HTTPUpload& u=server.upload();
    if (u.status==UPLOAD_FILE_START) {
        if (block || blockBad || u.name!="part" || !passwordMatches()) {blockBad=true;return;}
        block=static_cast<uint8_t*>(heap_caps_malloc(blockBytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        if (!block) blockBad=true;
    } else if (u.status==UPLOAD_FILE_WRITE && block && !blockBad) {
        if (u.currentSize>blockBytes-blockUsed) {blockBad=true;return;}
        memcpy(block+blockUsed,u.buf,u.currentSize);
        blockUsed+=u.currentSize;
    } else if (u.status==UPLOAD_FILE_END) {
        blockDone=block && blockUsed && u.totalSize==blockUsed;
    } else if (u.status==UPLOAD_FILE_ABORTED) {
        resetBlock();
        if (sessionId.length()) discardUpload("Upload aborted");
    }
}
static void rejectBlock(const char* reason, bool closeSession=false) {
    if (closeSession) discardUpload(reason);
    server.send(409,"text/plain",reason);
}
static bool decimal(const String& value,size_t& out) {
    if (!value.length() || value.length()>8) return false;
    out=0;
    for (size_t i=0;i<value.length();++i) {
        if (value[i]<'0'||value[i]>'9') return false;
        out=10*out+(value[i]-'0');
    }
    return true;
}
static void acceptBlock() {
    if (!allow()) return;
    String id=server.arg("session");
    size_t offset=0,total=0;
    bool fields=decimal(server.arg("offset"),offset) && decimal(server.arg("size"),total);
    bool bad=!blockDone || blockBad || id.length()!=24 || !fields ||
        !total || offset>=total || offset%blockBytes || blockUsed>total-offset ||
        (blockUsed<blockBytes && blockUsed!=total-offset);
    if (bad) return rejectBlock("Invalid or incomplete block", sessionId.length() && id==sessionId);
    if (!Reliability::canUpdate()) return rejectBlock("Boot not confirmed");
    if (machineBusy())
        return rejectBlock("Machine activity. Upload cancelled.", true);
    if (id!=sessionId) {
        if (offset) return rejectBlock("Session expired. Start the upload again.");
        if (sessionId.length()) return rejectBlock("Another upload is active. Retry after two minutes.");
        destination=esp_ota_get_next_update_partition(nullptr);
        if (!destination || destination==esp_ota_get_running_partition() || total>destination->size)
            return rejectBlock("Image does not fit an inactive OTA slot");
        stagedImage=static_cast<uint8_t*>(heap_caps_malloc(total,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        if (!stagedImage) return rejectBlock("Insufficient PSRAM for application");
        capacity=total;
        sessionId=id;
        beginTransfer();
        webLogMirrorf("[OTA] Receiving %u bytes in blocks\n",(unsigned)total);
    }
    if (capacity!=total || offset>usedBytes) return rejectBlock("Unexpected size or offset", true);
    if (offset==usedBytes) {
        memcpy(stagedImage+offset,block,blockUsed);
        usedBytes+=blockUsed;
    } else if (offset+blockUsed!=usedBytes || memcmp(stagedImage+offset,block,blockUsed)) {
        return rejectBlock("Conflicting retry", true);
    }
    lastPartMs=millis();
    server.send(200,"text/plain",String(usedBytes));
}
static void commitBlocks() {
    if (!allow()) return;
    if (!sessionId.length() || sessionId!=server.arg("session") || usedBytes!=capacity)
        return rejectBlock("No matching complete upload");
    complete=true;
    webLogMirrorf("[OTA] All blocks acknowledged. Validating image\n");
    handleUpdateDone();
}

static void webTask(void*) {
    for (;;) {
        if (WiFi.status() == WL_CONNECTED) {
            if (!s_listening) {
                server.collectHeaders(k_hdrs, 2);
                server.begin(WebService::port());
                s_listening = true;
                Serial.printf("Web log: %s\n", WebService::logsUrl().c_str());
                Serial.printf("Web update: %s\n", WebService::updateUrl().c_str());
            }
            server.handleClient();
            // Request parsing and its upload callbacks run synchronously.
            // Release any orphaned buffer after a dropped HTTP request.
            if (block || blockBad) resetBlock();
            if (!sessionId.length() && (stagedImage || receiving || s_ota_error)) discardUpload();
        } else if (s_listening) {
            server.stop();
            s_listening = false;
        }
        if (sessionId.length() && (machineBusy() || millis()-lastPartMs>120000UL)) {
            webLogMirrorf("[OTA] Cancelled at %u bytes: %s\n",(unsigned)usedBytes,
                          machineBusy()?"machine activity":"session timeout");
            discardUpload();
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void registerRoutes() {
    server.on("/", HTTP_GET, handleLogs);
    server.on("/logs", HTTP_GET, handleLogs);
    server.on("/logs/history", HTTP_GET, [](){
        if (!allow()) return;
        server.sendHeader("Cache-Control","no-store");
        server.send(200,"text/plain",Reliability::history());
    });
    server.on("/logs/stream", HTTP_GET, handleStream);
    server.on("/logs/clear", HTTP_POST, handleClear);
    server.on("/logs/cmd", HTTP_POST, handleCmd);
    server.on("/logs/password", HTTP_POST, handlePassword);
    server.on("/logs/station", HTTP_POST, handleStation);
    server.on("/update/part", HTTP_POST, acceptBlock, readBlock);
    server.on("/update/commit", HTTP_POST, commitBlocks);
    server.on("/update", HTTP_GET, handleUpdatePage);
    server.on("/update", HTTP_POST, [](){
        if (sessionId.length()) return rejectBlock("Block upload in progress");
        handleUpdateDone();
    }, handleUpdateUpload);
}

uint16_t WebService::port() {
#if ENABLE_SCREENSHOT_SERVER
    return 8080;
#else
    return 80;
#endif
}

static String origin() {
    if (WiFi.status() != WL_CONNECTED) return String();
    String url = "http://";
    url += WiFi.localIP().toString();
    if (WebService::port() != 80) {
        url += ":";
        url += String(WebService::port());
    }
    return url;
}

String WebService::logsUrl() {
    String url = origin();
    if (!url.length()) return url;
    url += "/logs";
    return url;
}

String WebService::updateUrl() {
    String url = origin();
    if (!url.length()) return url;
    url += "/update";
    return url;
}

void WebService::start() {
    if (s_started) return;
    s_started = true;
    loadCreds();
    registerRoutes();
    xTaskCreatePinnedToCore(webTask, "web", 16384, nullptr, 1, nullptr, 0);
}

void WebService::setStation(const char* ssid, const char* password) {
    if (!ssid) ssid = "";
    if (!password) password = "";
    strncpy(s_sta_ssid, ssid, sizeof(s_sta_ssid) - 1);
    s_sta_ssid[sizeof(s_sta_ssid) - 1] = '\0';
    strncpy(s_sta_pw, password, sizeof(s_sta_pw) - 1);
    s_sta_pw[sizeof(s_sta_pw) - 1] = '\0';
    Preferences prefs;
    if (prefs.begin(PREFS_SYSTEM_NAMESPACE, false)) {
        prefs.putString("sta_ssid", s_sta_ssid);
        prefs.putString("sta_pw", s_sta_pw);
        prefs.end();
    }
    start();
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(s_sta_ssid, s_sta_pw);
    Serial.printf("Panel Wi-Fi: joining %s\n", s_sta_ssid);
}

void WebService::clearStation() {
    s_sta_ssid[0] = '\0';
    s_sta_pw[0] = '\0';
    Preferences prefs;
    if (prefs.begin(PREFS_SYSTEM_NAMESPACE, false)) {
        prefs.remove("sta_ssid");
        prefs.remove("sta_pw");
        prefs.end();
    }
}

void WebService::describeStation(char* buf, size_t len) {
    char ip[16] = "none";
    char joined[33] = "none";
    if (WiFi.status() == WL_CONNECTED) {
        strncpy(ip, WiFi.localIP().toString().c_str(), sizeof(ip) - 1);
        strncpy(joined, WiFi.SSID().c_str(), sizeof(joined) - 1);
    }
    snprintf(buf, len, "panelwifi saved=%s joined=%s ip=%s",
             s_sta_ssid[0] ? s_sta_ssid : "none", joined, ip);
}

void WebService::setWebPassword(const char* password) {
    if (!password) password = "";
    strncpy(s_web_pw, password, sizeof(s_web_pw) - 1);
    s_web_pw[sizeof(s_web_pw) - 1] = '\0';
    Preferences prefs;
    if (prefs.begin(PREFS_SYSTEM_NAMESPACE, false)) {
        prefs.putString("web_pw", s_web_pw);
        prefs.end();
    }
}

size_t WebService::passwordLength() {
    return strlen(s_web_pw);
}

// Begin STA unless this SSID is already associated or already associating.
// A second begin() would drop the web log session. Does not open FluidNC.
static void joinStation(const char* ssid, const char* password) {
    if (!ssid || !ssid[0]) {
        Serial.println("Panel Wi-Fi: no saved SSID, web log stays offline");
        return;
    }
    if (WiFi.SSID().equals(ssid)) {
        WiFi.setAutoReconnect(true);
        Serial.printf("Panel Wi-Fi: %s %s\n",
                      WiFi.status() == WL_CONNECTED ? "already on" : "already joining",
                      ssid);
        return;
    }
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(ssid, password ? password : "");
    Serial.printf("Panel Wi-Fi: joining %s for the web log\n", ssid);
}

void WebService::joinSavedStation() {
    start();
    if (s_sta_ssid[0]) {
        joinStation(s_sta_ssid, s_sta_pw);
        return;
    }
    MachineConfig slots[MAX_MACHINES];
    MachineConfigManager::loadMachines(slots);
    for (int i = 0; i < MAX_MACHINES; i++) {
        if (slots[i].is_configured && slots[i].ssid[0]) {
            joinStation(slots[i].ssid, slots[i].password);
            return;
        }
    }
    joinStation(nullptr, nullptr);
}

void WebService::joinForMachine(const MachineConfig& selected) {
    if (selected.connection_type == CONN_WIFI || selected.connection_type == CONN_ESPNOW) return;
    start();
    if (s_sta_ssid[0]) {
        joinStation(s_sta_ssid, s_sta_pw);
        return;
    }
    if (selected.ssid[0]) {
        joinStation(selected.ssid, selected.password);
        return;
    }
    MachineConfig slots[MAX_MACHINES];
    MachineConfigManager::loadMachines(slots);
    for (int i = 0; i < MAX_MACHINES; i++) {
        if (slots[i].is_configured && slots[i].ssid[0]) {
            joinStation(slots[i].ssid, slots[i].password);
            return;
        }
    }
    joinStation(nullptr, nullptr);
}
