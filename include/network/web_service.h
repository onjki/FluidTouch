#ifndef WEB_SERVICE_H
#define WEB_SERVICE_H

#include <Arduino.h>
#include "ui/machine_config.h"

// HTTP log viewer and firmware upload. The listener runs on its own task.
// Port 80, except on builds that already bind port 80 for screenshots.
class WebService {
public:
    static void start();
    static bool otaActive();
    static void noteMachineActivity();

    // Join the log/OTA station at boot, before a machine is selected.
    // Saved panel Wi-Fi wins, otherwise the first configured slot with an
    // SSID. Auto-reconnect stays on. Does not select a machine and does not
    // open a FluidNC connection.
    static void joinSavedStation();

    // Same station choice once a serial machine is open: panel Wi-Fi, then
    // this machine's SSID, then any other slot. No-op for Wi-Fi and ESP-NOW
    // machines (those already own the radio) and when no SSID is stored.
    // Does not change the FluidNC connection type.
    static void joinForMachine(const MachineConfig& selected);

    static void setStation(const char* ssid, const char* password);
    static void clearStation();
    static void describeStation(char* buf, size_t len);

    // Empty password disables the login. The value is never logged.
    static void setWebPassword(const char* password);
    static size_t passwordLength();

    static uint16_t port();
    static String logsUrl();
    static String updateUrl();
};

#endif
