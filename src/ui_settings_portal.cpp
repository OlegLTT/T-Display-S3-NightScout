#include "ui_settings.h"
#include "captive_portal.h"
#include "firmware_version.h"
#include <cstdio>

void ui_settings_update_from_portal(const CaptivePortal& portal) {
    const auto ip = portal.apIP();
    char url[32];
    std::snprintf(url, sizeof(url), "http://%u.%u.%u.%u/", unsigned(ip[0]), unsigned(ip[1]), unsigned(ip[2]), unsigned(ip[3]));
    ui_settings_update_connection(portal.apSsid().c_str(), portal.apPass().c_str(), url);
    ui_settings_set_firmware_info("Прошивка " NS_FIRMWARE_VERSION);
}
