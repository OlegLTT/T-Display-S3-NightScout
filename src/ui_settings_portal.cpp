#include "ui_settings.h"
#include "captive_portal.h"
#include "board_config.h"
#include "logs.h"
#include <cstdio>

void ui_settings_update_from_portal(const CaptivePortal& portal) {
    const auto ip = portal.apIP();
    char url[32];
    std::snprintf(url, sizeof(url), "http://%u.%u.%u.%u/", unsigned(ip[0]), unsigned(ip[1]), unsigned(ip[2]), unsigned(ip[3]));
    ui_settings_update_connection(portal.apSsid().c_str(), portal.apPass().c_str(), url);
    const auto status = portal.firmwareStatus();
    using State = FirmwareUpdate::State;
#if defined(BOARD_M5CORE_S3)
    const char* hint = "Обновить: нажмите здесь";
#elif defined(BOARD_M5STACK)
    const char* hint = "Обновить: держите кнопку 1 (A) 6 сек.";
#else
    const char* hint = "Обновить: держите BOOT 6 сек.";
#endif
    char progress[128];
    if (status.checkingVersion || status.state == State::Checking) hint = "Проверка обновления...";
    else if (status.state == State::Downloading || status.state == State::Receiving) {
        std::snprintf(progress, sizeof(progress), "Загрузка: %u%%. Не отключайте питание.",
                      unsigned(status.total ? status.received * 100 / status.total : 0));
        hint = progress;
    } else if (status.state == State::Ready) {
#if defined(BOARD_M5CORE_S3)
        hint = "Обновление проверено. Перезапуск...";
#else
        hint = "Отпустите кнопку для перезапуска";
#endif
    }
    else if (status.state == State::Current && !status.newVersion[0]) hint = "Установлена последняя версия";
    else if (status.state == State::Error) {
        hint = status.message[0] ? status.message : "Ошибка обновления";
    }
    char text[256];
    std::snprintf(text, sizeof(text), "Прошивка %s%s%s\n%s", FirmwareUpdate::version(),
                  status.newVersion[0] ? " / новая " : "", status.newVersion, hint);
    logs::trimUtf8Tail(text);
    ui_settings_set_firmware_info(text, portal.updating() || status.checkingVersion);
}
