#include "ui_settings.h"
#include "captive_portal.h"
#include "ota_image.h"
#include <cstdio>

// Referencing the descriptor retains its model/version identity in USB images.
extern const ota_image::Descriptor ns_ota_descriptor;

void ui_settings_update_from_portal(const CaptivePortal& portal) {
    const auto ip = portal.apIP();
    char url[32];
    std::snprintf(url, sizeof(url), "http://%u.%u.%u.%u/", unsigned(ip[0]), unsigned(ip[1]), unsigned(ip[2]), unsigned(ip[3]));
    ui_settings_update_connection(portal.apSsid().c_str(), portal.apPass().c_str(), url);
    char version[48];
#if defined(BOARD_TDISPLAY_S3)
    std::snprintf(version, sizeof(version), "v%s", ns_ota_descriptor.version);
#else
    std::snprintf(version, sizeof(version), "Прошивка %s", ns_ota_descriptor.version);
#endif
    ui_settings_set_firmware_info(version);
}
