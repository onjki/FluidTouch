#include "network/web_service.h"

#include "config.h"
#include "diag/diag_console.h"
#include "network/fluidnc_client.h"
#include "network/web_log.h"

#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <mbedtls/base64.h>

#include <cstring>
#include <stdlib.h>

static WebServer server(80);
static bool s_started = false;
static bool s_listening = false;

static char s_sta_ssid[33] = {};
static char s_sta_pw[64] = {};
static char s_web_pw[41] = {};

static const char* s_ota_error = nullptr;
static bool s_ota_began = false;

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

static bool machineBusy() {
    MachineState state = FluidNCClient::getStatus().state;
    return state == STATE_RUN || state == STATE_JOG || state == STATE_HOLD;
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
<title>FluidTouch · Diagnostics</title>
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
#log:empty:before{content:"Waiting for log messages…";color:var(--muted)}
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
<div class="bar"><h2>Panel settings</h2><button id="close">Close</button></div>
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
    bool busy = machineBusy();
    String html;
    html.reserve(2200);
    html += R"HTML(<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>FluidTouch update</title>
<style>body{background:#111;color:#ddd;font:16px sans-serif;margin:24px}a{color:#7ddec8}
button,input{font:inherit;padding:8px}#s{white-space:pre-wrap}</style></head><body>
<p><a href="/logs">Live log</a></p><h1>Firmware update</h1>)HTML";
    html += "<p>Machine: ";
    html += stateName(state);
    html += slot ? ". OTA slot: yes." : ". OTA slot: no. This board's partition table has a single app.";
    html += busy ? " Upload is refused while the machine is Run, Jog, or Hold." : "";
    html += "</p>";
    html += R"HTML(<p>Upload <code>firmware.bin</code> from the PlatformIO build
(<code>.pio/build/&lt;env&gt;/firmware.bin</code>). Do not upload <code>firmware.factory.bin</code>.</p>
<input id=f type=file accept=".bin">
<button id=go type=button>Upload and reboot</button>
<pre id=s></pre>
<script>
document.getElementById('go').onclick=function(){
  var f=document.getElementById('f').files[0];
  var s=document.getElementById('s');
  if(!f){s.textContent='Choose firmware.bin';return;}
  if(/factory/i.test(f.name)){s.textContent='Use firmware.bin, not firmware.factory.bin';return;}
  var x=new XMLHttpRequest();
  x.open('POST','/update');
  x.upload.onprogress=function(e){
    if(e.lengthComputable) s.textContent='Uploading '+Math.floor(100*e.loaded/e.total)+'%';
  };
  x.onload=function(){s.textContent=x.status+' '+x.responseText;};
  x.onerror=function(){s.textContent='Upload failed (connection lost). If the panel rebooted, open the log page again.';};
  var b=new FormData();
  b.append('firmware', f, f.name);
  x.send(b);
};
</script></body></html>)HTML";
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "text/html", html);
}

static void handleUpdateDone() {
    if (!passwordMatches()) {
        allow();
        return;
    }
    if (s_ota_error) {
        const char* msg = s_ota_error;
        s_ota_error = nullptr;
        s_ota_began = false;
        server.send(409, "text/plain", msg);
        return;
    }
    if (Update.hasError()) {
        server.send(500, "text/plain", Update.errorString());
        return;
    }
    server.send(200, "text/plain", "OK");
    delay(400);
    ESP.restart();
}

static void handleUpdateUpload() {
    HTTPUpload& upload = server.upload();
    if (upload.status == UPLOAD_FILE_START) {
        s_ota_error = nullptr;
        s_ota_began = false;
        if (!passwordMatches()) {
            s_ota_error = "login required";
            return;
        }
        if (machineBusy()) {
            s_ota_error = "refused: machine is Run, Jog, or Hold";
            return;
        }
        if (upload.filename.indexOf("factory") >= 0) {
            s_ota_error = "upload firmware.bin, not firmware.factory.bin";
            return;
        }
        if (!esp_ota_get_next_update_partition(nullptr)) {
            s_ota_error = "this partition table has no OTA slot";
            return;
        }
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
            s_ota_error = Update.errorString();
            return;
        }
        s_ota_began = true;
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (s_ota_error || !s_ota_began) return;
        if (machineBusy()) {
            Update.abort();
            s_ota_began = false;
            s_ota_error = "refused: machine is Run, Jog, or Hold";
            return;
        }
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
            s_ota_error = Update.errorString();
            Update.abort();
            s_ota_began = false;
        }
    } else if (upload.status == UPLOAD_FILE_END) {
        if (s_ota_error || !s_ota_began) return;
        if (!Update.end(true)) {
            s_ota_error = Update.errorString();
            s_ota_began = false;
        }
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        if (s_ota_began) Update.abort();
        s_ota_began = false;
        if (!s_ota_error) s_ota_error = "upload aborted";
    }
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
        } else if (s_listening) {
            server.stop();
            s_listening = false;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void registerRoutes() {
    server.on("/", HTTP_GET, handleLogs);
    server.on("/logs", HTTP_GET, handleLogs);
    server.on("/logs/stream", HTTP_GET, handleStream);
    server.on("/logs/clear", HTTP_POST, handleClear);
    server.on("/logs/cmd", HTTP_POST, handleCmd);
    server.on("/logs/password", HTTP_POST, handlePassword);
    server.on("/logs/station", HTTP_POST, handleStation);
    server.on("/update", HTTP_GET, handleUpdatePage);
    server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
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
