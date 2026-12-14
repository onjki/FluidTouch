#include "core/reliability.h"
#include "core/ota_policy.h"
#include "network/web_log.h"
#include "config.h"
#include "build_info.h"
#include <Preferences.h>
#include <esp_chip_info.h>
#include <esp_ota_ops.h>
#include <esp_timer.h>
#include <esp_system.h>
#include <mbedtls/sha256.h>
#include <atomic>

#if defined(HARDWARE_P4_101) || defined(HARDWARE_P4_7)
#define FT_TARGET BOARD_VARIANT
#elif defined(HARDWARE_ADVANCE_V12)
#define FT_TARGET "elecrow-crowpanel-7-advance-v12"
#elif defined(HARDWARE_ADVANCE)
#define FT_TARGET "elecrow-crowpanel-7-advance-v13"
#elif defined(HARDWARE_BASIC)
#define FT_TARGET "elecrow-crowpanel-7-basic"
#else
#error Unknown FluidTouch board
#endif

#if CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE || CONFIG_APP_ROLLBACK_ENABLE
#define FT_ROLLBACK 1
// Override Arduino's weak hook. Do not accept a trial before setup runs.
extern "C" bool verifyRollbackLater(void) { return true; }
#else
#define FT_ROLLBACK 0
#endif

namespace Reliability {
namespace {
const char marker[]="FT-OTA-v1:" FT_TARGET ":end";
enum Boot { Disabled, Ready, Pending, Accepting, Failed, Confirmed };
std::atomic<Boot> boot{Disabled};
OtaPolicy::Trial trial;
std::atomic<bool> frameSeen{false};
esp_timer_handle_t timer=nullptr;
const char* const store="ft_health";

bool readHistory(Preferences& p,OtaPolicy::History& h) {
    if (!p.isKey("history1")) return true;
    if (p.getBytesLength("history1")!=sizeof(h) ||
        p.getBytes("history1",&h,sizeof(h))!=sizeof(h)) return false;
    for (auto& line:h.events) line[sizeof(line)-1]=0;
    return true;
}
void deadline(void*) {
    Boot expected=Pending;
    // A reset while still pending lets the bootloader abandon the trial.
    if (boot.compare_exchange_strong(expected,Failed)) esp_restart();
}
}

const char* target() {return FT_TARGET;}
const char* status() {
    switch (boot.load()) {
        case Ready: return "Rollback enabled in build";
        case Pending: case Accepting: return "Testing new image";
        case Failed: return "Unconfirmed boot";
        case Confirmed: return "Trial confirmed";
        default: return "Rollback unavailable";
    }
}
bool canUpdate() {
    Boot b=boot.load();
    return b==Ready || b==Confirmed;
}

const char* checkImage(const uint8_t* data, size_t n) {
    esp_chip_info_t info{};
    esp_chip_info(&info);
#if defined(HARDWARE_P4_101) || defined(HARDWARE_P4_7)
    const bool r3=strstr(target(),"-r3")!=nullptr;
    if ((info.revision>=300)!=r3) return "Running P4 target does not match silicon";
#endif
    const char* err=OtaPolicy::validate(data,n,CONFIG_IDF_FIRMWARE_CHIP_ID,
                                       info.revision,marker,sizeof(marker));
    if (err) return err;
    uint8_t sha[32];
    if (mbedtls_sha256(data,n-32,sha,0)!=0 || memcmp(sha,data+n-32,32))
        return "Image SHA-256 mismatch";
    return nullptr;
}

void record(const char* reason) {
    // Build and slot identify the recorder. A bootloader rollback can make
    // these different from the image which caused a reset.
    const auto* part=esp_ota_get_running_partition();
    char line[112];
    snprintf(line,sizeof(line),"%.30s | recorder %.16s %.12s %.16s +%lus",
             reason,FLUIDTOUCH_VERSION,FLUIDTOUCH_GIT,part?part->label:"?",millis()/1000UL);
    Preferences p;
    bool ok=false;
    if (p.begin(store,false)) {
        OtaPolicy::History h{};
        if (readHistory(p,h)) {
            h.add(line);
            ok=p.putBytes("history1",&h,sizeof(h))==sizeof(h);
        }
        p.end();
    }
    webLogMirrorf("health %s%s\n",line,ok?"":" [NVS write failed]");
}
String history() {
    String report;
    report.reserve(1400);
    report+="Target: "; report+=target(); report+="\nBoot: "; report+=status();
    report+="\nEvents, newest first (time since recorder boot)\n";
    Preferences p;
    if (!p.begin(store,true)) return report+"History unavailable\n";
    OtaPolicy::History h{};
    bool ok=readHistory(p,h);
    p.end();
    if (!ok) return report+"History read failed\n";
    if (!h.count()) report+="No recorded failures\n";
    for (unsigned i=0;i<h.count();++i) {
        report+="#"; report+=String(h.total-i); report+=" "; report+=h.newest(i); report+="\n";
    }
    return report;
}

void begin() {
    const auto* part=esp_ota_get_running_partition();
    esp_ota_img_states_t state=ESP_OTA_IMG_UNDEFINED;
    const esp_err_t rc=part?esp_ota_get_state_partition(part,&state):ESP_FAIL;
    if (FT_ROLLBACK && part && esp_ota_get_next_update_partition(nullptr)) {
        if (rc==ESP_OK && state==ESP_OTA_IMG_PENDING_VERIFY) {
            boot=Pending;
            esp_timer_create_args_t args{};
            args.callback=deadline;
            args.name="ota_trial";
            if (esp_timer_create(&args,&timer)!=ESP_OK ||
                esp_timer_start_once(timer,90000000ULL)!=ESP_OK)
                failTrial("trial timer failed");
        } else if (rc==ESP_OK && (state==ESP_OTA_IMG_VALID || state==ESP_OTA_IMG_UNDEFINED)) {
            boot=Ready;
        } else if (rc==ESP_ERR_NOT_FOUND) {
            // Blank otadata after a serial installation.
            boot=Ready;
        } else {
            boot=Failed;
        }
    }
    Preferences p;
    if (p.begin(store,false)) {
        String previous=p.isKey("trial") ? p.getString("trial","") : String("");
        if (boot==Pending) {
            if (!p.putString("trial",String(part->label)+" "+FLUIDTOUCH_GIT))
                webLogMirrorf("health: failed to journal trial\n");
        } else if (previous.length()) {
            bool changed=part && !previous.startsWith(String(part->label)+" ");
            if (changed) record((String("fallback from ")+previous).c_str());
            p.remove("trial");
        }
        p.end();
    }
    webLogMirrorf("OTA %s: %s\n",target(),status());
}

void failTrial(const char* reason) {
    Boot expected=Pending;
    if (!boot.compare_exchange_strong(expected,Failed)) return;
    record(reason);
    if (esp_ota_mark_app_invalid_rollback_and_reboot()!=ESP_OK)
        webLogMirrorf("No verified fallback. USB recovery may be needed.\n");
}
void noteFrame() {frameSeen.store(true,std::memory_order_relaxed);}
void tick() {
    if (boot!=Pending || !frameSeen.load(std::memory_order_relaxed) || !trial.healthy(millis())) return;
    Boot expected=Pending;
    if (!boot.compare_exchange_strong(expected,Accepting)) return;
    if (esp_ota_mark_app_valid_cancel_rollback()!=ESP_OK) {
        boot=Pending;
        failTrial("confirmation failed");
        return;
    }
    esp_timer_stop(timer);
    esp_timer_delete(timer);
    timer=nullptr;
    boot=Confirmed;
    Preferences p;
    if (p.begin(store,false)) {p.remove("trial"); p.end();}
    webLogMirrorf("OTA trial confirmed after 30s of UI health\n");
}
}
