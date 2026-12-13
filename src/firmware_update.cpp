#include "firmware_update.h"
#include "app_constants.h"
#include "ota_board.h"
#include "ota_ca.h"
#include "ota_manifest.h"
#include "ota_tls_client.h"
#include "network_gate.h"
#include "logs.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <WiFi.h>
#include <GSON.h>
#include <ctime>
#include <cstdio>
#include <algorithm>
#include <mbedtls/ssl.h>

extern const ota_image::Descriptor ns_ota_descriptor;
namespace {
constexpr char base_url[] = "https://olegltt.github.io/T-Display-S3-NightScout/";
constexpr uint32_t idle_timeout_ms = 15000;
constexpr uint32_t download_timeout_ms = 300000;
bool active(FirmwareUpdate::State state) {
    using State = FirmwareUpdate::State;
    return state == State::Receiving || state == State::Checking
        || state == State::Downloading || state == State::Ready;
}
void configure(HTTPClient& http) {
    http.useHTTP10(true); // Known Content-Length, no compressed/chunked firmware.
    http.setReuse(false);
    http.setTimeout(idle_timeout_ms);
    http.setConnectTimeout(idle_timeout_ms);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    http.setUserAgent("NightscoutMonitor-OTA");
}
void transportFailure(char* reason, size_t size, int http, int tls, const char* fallback, uint32_t flags) {
    if (tls == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) {
        const char* detail = flags & MBEDTLS_X509_BADCERT_CN_MISMATCH ? "имя сервера не совпало"
            : flags & MBEDTLS_X509_BADCERT_EXPIRED ? "истёк срок сертификата"
            : flags & MBEDTLS_X509_BADCERT_FUTURE ? "сертификат ещё не действует"
            : flags & MBEDTLS_X509_BADCERT_EXT_KEY_USAGE ? "назначение сертификата не подходит"
            : flags & MBEDTLS_X509_BADCERT_NOT_TRUSTED ? "нет доверия к цепочке сертификатов"
            : "сертификат сервера не прошёл проверку";
        std::snprintf(reason, size, "TLS %d: %s. Флаги 0x%08lX.", tls, detail, (unsigned long)flags);
        return;
    }
    std::snprintf(reason, size, "HTTP %d / TLS %d: %s.", http, tls,
                  tls == MBEDTLS_ERR_SSL_ALLOC_FAILED || tls == MBEDTLS_ERR_X509_ALLOC_FAILED
                      ? "недостаточно памяти для HTTPS" : fallback);
}
void logCertificateFailure(const OtaTlsClient& client, int tls) {
    if (tls != MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) return;
    const time_t epoch = time(nullptr);
    tm utc;
    char date[32] = {};
    if (gmtime_r(&epoch, &utc)) strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", &utc);
    logs::logEf("[OTA] TLS flags=0x%08lX UTC=%s epoch=%lu", (unsigned long)client.verifyFlags, date, (unsigned long)epoch);
    if (client.peerSubject[0]) logs::logEf("[OTA] Peer subject: %s", client.peerSubject);
    if (client.peerIssuer[0]) logs::logEf("[OTA] Peer issuer: %s", client.peerIssuer);
}
}

const char* FirmwareUpdate::board() { return ns_ota_descriptor.board; }
const char* FirmwareUpdate::version() { return ns_ota_descriptor.version; }
FirmwareUpdate::Status FirmwareUpdate::status() const {
    portENTER_CRITICAL(&_lock);
    Status value = _status;
    strlcpy(value.newVersion, _monitor.newVersion(), sizeof(value.newVersion));
    value.checkingVersion = _checkingAvailability;
    portEXIT_CRITICAL(&_lock);
    return value;
}
bool FirmwareUpdate::busy() const { return active(status().state); }
bool FirmwareUpdate::updateAvailable() const {
    portENTER_CRITICAL(&_lock);
    const bool value = _monitor.available();
    portEXIT_CRITICAL(&_lock);
    return value;
}
bool FirmwareUpdate::checkingAvailability() const {
    portENTER_CRITICAL(&_lock);
    const bool value = _checkingAvailability;
    portEXIT_CRITICAL(&_lock);
    return value;
}
void FirmwareUpdate::requestAvailabilityCheck() {
    portENTER_CRITICAL(&_lock);
    _checkRequested = true;
    portEXIT_CRITICAL(&_lock);
}
void FirmwareUpdate::tickAvailability(uint32_t now, bool networkIdle) {
    const bool online = WiFi.status() == WL_CONNECTED
        && time(nullptr) > app_constants::valid_epoch_seconds;
    portENTER_CRITICAL(&_lock);
    const bool idle = networkIdle && !_checkingAvailability && !active(_status.state);
    const bool due = _monitor.due(now, online, idle);
    const bool start = idle && online && (due || _checkRequested);
    if (start) { _checkingAvailability = true; _checkRequested = false; }
    portEXIT_CRITICAL(&_lock);
    if (!start) return;
    if (!capacity() || xTaskCreate([](void* instance) {
        static_cast<FirmwareUpdate*>(instance)->checkAvailability();
        vTaskDelete(nullptr);
    }, "firmware-check", 12288, this, 1, nullptr) != pdPASS) {
        portENTER_CRITICAL(&_lock);
        _monitor.complete(now, nullptr, version());
        _checkingAvailability = false;
        portEXIT_CRITICAL(&_lock);
    }
}
void FirmwareUpdate::recordManifest(const Manifest* manifest) {
    portENTER_CRITICAL(&_lock);
    _monitor.complete(millis(), manifest ? manifest->version : nullptr, version());
    portEXIT_CRITICAL(&_lock);
}
void FirmwareUpdate::checkAvailability() {
    network_access::FirmwareLease lease;
    Manifest manifest;
    char reason[192];
    const bool valid = lease && readManifest(manifest, reason, sizeof(reason));
    recordManifest(valid ? &manifest : nullptr);
    portENTER_CRITICAL(&_lock);
    _checkingAvailability = false;
    portEXIT_CRITICAL(&_lock);
}
size_t FirmwareUpdate::capacity() const {
    const auto* target = esp_ota_get_next_update_partition(nullptr);
    const auto* running = esp_ota_get_running_partition();
    // A legacy Core Basic table can return the running app as its only OTA slot.
    return target && running && target->address != running->address ? target->size : 0;
}
void FirmwareUpdate::setState(State state, const char* message) {
    portENTER_CRITICAL(&_lock);
    _status.state = state;
    strlcpy(_status.message, message, sizeof(_status.message));
    _status.received = _received;
    _status.total = _total;
    portEXIT_CRITICAL(&_lock);
}
bool FirmwareUpdate::claim(State state) {
    portENTER_CRITICAL(&_lock);
    const bool accepted = !active(_status.state) && !_checkingAvailability;
    if (accepted) { _status = Status{}; _status.state = state; _checkRequested = false; }
    portEXIT_CRITICAL(&_lock);
    if (!accepted) return false;
    _received = _total = _prefixLength = 0;
    _sha256[0] = _expectedVersion[0] = 0;
    _target = nullptr;
    _writing = false;
    return true;
}
void FirmwareUpdate::abort(const char* reason) {
    if (_writing) esp_ota_abort(_handle);
    _writing = false;
    if (_hashStarted) mbedtls_sha256_free(&_hash);
    _hashStarted = false;
    setState(State::Error, reason);
}
bool FirmwareUpdate::initialize(size_t size) {
    if (!capacity()) { abort("Для OTA нужна первая установка через USB с новой разметкой."); return false; }
    _target = esp_ota_get_next_update_partition(nullptr);
    if (!ota_image::image_size(size, _target->size)) {
        abort("Размер файла не подходит. Выберите firmware.bin для своей платы."); return false;
    }
    _total = size;
    _prefixLength = _received = 0;
    mbedtls_sha256_init(&_hash);
    mbedtls_sha256_starts_ret(&_hash, 0);
    _hashStarted = true;
    return true;
}
bool FirmwareUpdate::startUpload(size_t size) {
    if (!claim(State::Receiving)) return false;
    if (!initialize(size)) return false;
    setState(State::Receiving, "Приём прошивки… Не отключайте питание.");
    return true;
}
bool FirmwareUpdate::write(const uint8_t* bytes, size_t size) {
    const State state = status().state;
    if (state != State::Receiving && state != State::Downloading) return false;
    if (!size) return true;
    if (size > _total - _received) { abort("Файл длиннее заявленного размера."); return false; }
    const uint8_t* original = bytes;
    const size_t originalSize = size;
    if (_prefixLength < sizeof(_prefix)) {
        const size_t copy = std::min(size, sizeof(_prefix) - _prefixLength);
        memcpy(_prefix + _prefixLength, bytes, copy);
        _prefixLength += copy;
        bytes += copy;
        size -= copy;
        if (_prefixLength == sizeof(_prefix)) {
            if (!ota_image::header(_prefix, sizeof(_prefix), board(), NS_OTA_CHIP,
                                   _expectedVersion[0] ? _expectedVersion : nullptr)) {
                abort("Это не OTA-приложение для данной платы. Нужен её firmware.bin."); return false;
            }
            if (esp_ota_begin(_target, _total, &_handle) != ESP_OK) {
                abort("Не удалось начать запись прошивки."); return false;
            }
            _writing = true;
            if (esp_ota_write(_handle, _prefix, sizeof(_prefix)) != ESP_OK) {
                abort("Ошибка записи прошивки."); return false;
            }
        }
    }
    if (size && esp_ota_write(_handle, bytes, size) != ESP_OK) {
        abort("Ошибка записи прошивки."); return false;
    }
    mbedtls_sha256_update_ret(&_hash, original, originalSize);
    _received += originalSize;
    portENTER_CRITICAL(&_lock);
    _status.received = _received;
    _status.total = _total;
    portEXIT_CRITICAL(&_lock);
    return true;
}
bool FirmwareUpdate::finish() {
    if (!_writing || _received != _total) { abort("Загрузка прервалась. Прошивка не установлена."); return false; }
    uint8_t digest[32];
    mbedtls_sha256_finish_ret(&_hash, digest);
    mbedtls_sha256_free(&_hash);
    _hashStarted = false;
    char hex[65];
    for (unsigned i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", digest[i]);
    if (_sha256[0] && strcmp(hex, _sha256)) { abort("Контрольная сумма прошивки не совпала."); return false; }
    // esp_ota_end validates the complete ESP image, including its appended SHA-256.
    const esp_err_t ended = esp_ota_end(_handle);
    _writing = false;
    if (ended != ESP_OK) { abort("Проверка целостности прошивки не пройдена."); return false; }
    if (esp_ota_set_boot_partition(_target) != ESP_OK) {
        abort("Не удалось выбрать новую прошивку для запуска."); return false;
    }
    setState(State::Ready, "Прошивка проверена. Перезагрузка…");
    return true;
}
bool FirmwareUpdate::startGithub() {
    if (!claim(State::Checking)) return false;
    setState(State::Checking, "Проверка обновления из GitHub…");
    if (xTaskCreate([](void* instance) {
        static_cast<FirmwareUpdate*>(instance)->downloadGithub();
        vTaskDelete(nullptr);
    }, "firmware-update", 12288, this, 1, nullptr) != pdPASS) {
        abort("Недостаточно памяти. Попробуйте загрузку файла."); return false;
    }
    return true;
}
bool FirmwareUpdate::readManifest(Manifest& manifest, char* reason, size_t reasonSize) {
    const auto fail = [reason, reasonSize](const char* text) {
        strlcpy(reason, text, reasonSize); return false;
    };
    if (!capacity()) return fail("Для OTA нужна первая установка через USB с новой разметкой.");
    if (WiFi.status() != WL_CONNECTED) return fail("Подключите дисплей к домашнему Wi-Fi и повторите обновление.");
    if (time(nullptr) <= app_constants::valid_epoch_seconds) {
        return fail("Дождитесь синхронизации часов с интернетом и повторите.");
    }
    OtaTlsClient connection;
    connection.setCACert(ota_github_ca);
    connection.setHandshakeTimeout(15);
    HTTPClient http;
    configure(http);
    // A changing query avoids a stale CDN copy after a new release is published.
    const String feed = String(base_url) + "ota/" + board() + ".json?t=" + String(uint32_t(time(nullptr)));
    if (!http.begin(connection, feed)) {
        return fail("Не удалось открыть сервер обновлений.");
    }
    http.addHeader("Cache-Control", "no-cache");
    const uint32_t heapBefore = ESP.getFreeHeap(), largestBefore = ESP.getMaxAllocHeap();
    const int response = http.GET();
    if (response != 200 || http.getSize() <= 0 || http.getSize() > 2048) {
        char tlsText[80] = {};
        const int tls = connection.lastError(tlsText, sizeof(tlsText));
        logs::logEf("[OTA] Manifest HTTP=%d TLS=%d size=%d heap=%lu largest=%lu: %s", response, tls,
                    http.getSize(), (unsigned long)heapBefore, (unsigned long)largestBefore, tlsText);
        logCertificateFailure(connection, tls);
        if (response != 200) transportFailure(reason, reasonSize, response, tls, "нет ответа GitHub", connection.verifyFlags);
        else std::snprintf(reason, reasonSize, "HTTP 200: размер описания %d Б.", http.getSize());
        http.end(); return false;
    }
    const int manifestSize = http.getSize();
    String body = http.getString();
    http.end();
    if (int(body.length()) != manifestSize) {
        snprintf(reason, reasonSize, "Описание получено не полностью: %u из %d байт. Повторите обновление.",
                 unsigned(body.length()), manifestSize);
        return false;
    }
    // GSON requires the opening/closing braces at the exact buffer boundaries.
    // GitHub/JSON editors may add LF, CRLF, surrounding whitespace or a UTF-8 BOM.
    const auto document = ota_manifest::document(body.c_str(), body.length());
    if (!document) return fail("Сервер вернул некорректное описание обновления.");
    gson::Parser parser;
    if (!parser.reserve(24)) return fail("Недостаточно памяти для описания обновления. Повторите попытку.");
    if (!parser.parse(document.data, uint16_t(document.size)) || parser.hasError()) {
        snprintf(reason, reasonSize, "Ошибка JSON описания обновления: код %u, позиция %u.",
                 unsigned(parser.getError()), unsigned(parser.errorIndex()));
        return false;
    }
    const String targetVersion = parser["version"].toString();
    const String targetBoard = parser["board"].toString();
    const String hash = parser["sha256"].toString();
    const String url = parser["url"].toString();
    const int size = parser["size"].toInt();
    unsigned versionParts[3];
    const String expectedUrl = String(base_url) + "firmware/v" + targetVersion + "/" + board() + "-app.bin";
    if (!parser["schema"].is(gson::Type::Int) || parser["schema"].toInt() != 1
        || !parser["size"].is(gson::Type::Int) || parser["size"].toString().length() > 8
        || targetBoard != board()
        || targetVersion.length() >= sizeof(manifest.version)
        || !ota_image::version(targetVersion.c_str(), versionParts)
        || !ota_image::sha256(hash.c_str()) || url != expectedUrl
        || size <= 0 || !ota_image::image_size(size, capacity())) {
        return fail("Описание обновления не подходит для этой платы.");
    }
    strlcpy(manifest.version, targetVersion.c_str(), sizeof(manifest.version));
    strlcpy(manifest.sha256, hash.c_str(), sizeof(manifest.sha256));
    manifest.size = size;
    return true;
}
void FirmwareUpdate::downloadGithub() {
    network_access::FirmwareLease lease;
    if (!lease) { abort("Сеть занята. Повторите обновление."); return; }
    Manifest manifest;
    char reason[192];
    const bool valid = readManifest(manifest, reason, sizeof(reason));
    recordManifest(valid ? &manifest : nullptr);
    if (!valid) { abort(reason); return; }
    if (!ota_image::newer(manifest.version, version())) {
        setState(State::Current, "Установлена последняя версия прошивки."); return;
    }
    if (!initialize(manifest.size)) return;
    strlcpy(_sha256, manifest.sha256, sizeof(_sha256));
    strlcpy(_expectedVersion, manifest.version, sizeof(_expectedVersion));
    setState(State::Downloading, "Загрузка прошивки из GitHub… Не отключайте питание.");
    OtaTlsClient connection;
    connection.setCACert(ota_github_ca);
    connection.setHandshakeTimeout(15);
    HTTPClient http;
    configure(http);
    const String url = String(base_url) + "firmware/v" + manifest.version + "/" + board() + "-app.bin";
    if (!http.begin(connection, url)) { abort("Не удалось открыть файл прошивки."); return; }
    const int response = http.GET();
    if (response != 200 || http.getSize() != int(manifest.size)) {
        char tlsText[80] = {};
        const int tls = connection.lastError(tlsText, sizeof(tlsText));
        logs::logEf("[OTA] Firmware HTTP=%d TLS=%d size=%d expected=%lu: %s", response, tls,
                    http.getSize(), (unsigned long)manifest.size, tlsText);
        logCertificateFailure(connection, tls);
        if (response != 200) transportFailure(reason, sizeof(reason), response, tls, "не удалось получить файл прошивки", connection.verifyFlags);
        else std::snprintf(reason, sizeof(reason), "Размер файла %d, ожидалось %lu Б.", http.getSize(), (unsigned long)manifest.size);
        http.end(); abort(reason); return;
    }
    auto* stream = http.getStreamPtr();
    uint8_t buffer[2048];
    uint32_t lastData = millis();
    const uint32_t started = lastData;
    while (_received < _total) {
        const int available = stream->available();
        if (available > 0) {
            const size_t wanted = std::min(std::min(size_t(available), sizeof(buffer)), _total - _received);
            const int count = stream->read(buffer, wanted);
            if (count > 0) {
                if (!write(buffer, size_t(count))) { http.end(); return; }
                lastData = millis();
            }
        } else if (!http.connected()) {
            http.end(); abort("Соединение прервалось. Повторите обновление."); return;
        }
        if (uint32_t(millis() - lastData) >= idle_timeout_ms
            || uint32_t(millis() - started) >= download_timeout_ms) {
            http.end(); abort("Истекло время загрузки. Повторите обновление."); return;
        }
        vTaskDelay(1);
    }
    http.end();
    finish();
}
