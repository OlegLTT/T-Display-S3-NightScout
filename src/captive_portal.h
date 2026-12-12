// Точка доступа и веб-настройки: DNS-перенаправление и сохранение параметров.
#pragma once
#include "app_constants.h"
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>

#include "settings.h"
#include "logs.h"
#include "firmware_update.h"

class CaptivePortal {
public:
  bool begin(LogBuffer* logs, SettingsStore* store, AppSettings* settings);
  void stop();
  bool active() const { return _active; }

  void tick();
  void setRestartAllowed(bool allowed) { _restartAllowed = allowed; }
  void scheduleRestart() {
    if (_ota.busy()) return;
    _restartPending = true; _restartAt = millis(); _restartDelay = 150;
  }
  bool updating() const { return _ota.busy(); }
  void checkFirmwareUpdates(uint32_t now, bool networkIdle) { _ota.tickAvailability(now, networkIdle && !_restartPending); }
  void requestFirmwareCheck() { _ota.requestAvailabilityCheck(); }
  FirmwareUpdate::Status firmwareStatus() const { return _ota.status(); }
  bool startFirmwareUpdate() {
    return _active && !_restartPending && !_ota.busy() && !_ota.checkingAvailability() && _ota.startGithub();
  }
  bool firmwareUpdateAvailable() const { return _ota.updateAvailable(); }
  const String& apSsid() const { return _apSsid; }
  const String& apPass() const { return _apPass; }
  IPAddress apIP() const { return _apIP; }

private:
  bool _active = false;
  bool _restartPending = false;
  bool _restartAllowed = true;
  uint32_t _restartAt = 0;
  uint32_t _restartDelay = 150;
  FirmwareUpdate _ota;
  char _otaToken[33] = {};
  bool _uploadOwned = false;
  bool _uploadEnded = false;
  bool _uploadRejected = false;

  WebServer _srv{80};
  DNSServer _dns;

  LogBuffer* _logs = nullptr;
  SettingsStore* _store = nullptr;
  AppSettings* _settings = nullptr;

  IPAddress _apIP = IPAddress(192, 168, 4, 1);
  String _apSsid = app_constants::portal_ssid;
  String _apPass = "12345678";

  bool _evtInstalled = false;

  void logI(const String& s);
  void logE(const String& s);

  String htmlPage() const;
  void handleCfg();
  void handleSave();
  bool readConnectionForm(AppSettings& settings);
  bool otaAuthorized();
  String otaStatusJson() const;
  void handleOtaUpload();
  void finishOtaUpload();

};
