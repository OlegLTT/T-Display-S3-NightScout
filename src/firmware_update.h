#pragma once
#include <Arduino.h>
#include <esp_ota_ops.h>
#include <freertos/FreeRTOS.h>
#include <mbedtls/sha256.h>
#include "ota_image.h"
#include "ota_check.h"

class FirmwareUpdate {
public:
    enum class State : uint8_t { Idle, Receiving, Checking, Downloading, Ready, Current, Error };
    struct Status {
        State state = State::Idle;
        size_t received = 0;
        size_t total = 0;
        char message[192] = {};
        char newVersion[16] = {};
        bool checkingVersion = false;
    };
    Status status() const;
    bool busy() const;
    bool ready() const { return status().state == State::Ready; }
    size_t capacity() const;
    bool startUpload(size_t size);
    bool write(const uint8_t* bytes, size_t size);
    bool finish();
    void abort(const char* reason);
    bool startGithub();
    void tickAvailability(uint32_t now, bool networkIdle);
    void requestAvailabilityCheck();
    bool updateAvailable() const;
    bool checkingAvailability() const;
    static const char* board();
    static const char* version();

private:
    mutable portMUX_TYPE _lock = portMUX_INITIALIZER_UNLOCKED;
    Status _status;
    ota_check::Monitor _monitor;
    bool _checkingAvailability = false;
    bool _checkRequested = false;
    struct Manifest {
        char version[16] = {};
        char sha256[65] = {};
        size_t size = 0;
    };
    esp_ota_handle_t _handle = 0;
    const esp_partition_t* _target = nullptr;
    bool _writing = false;
    uint8_t _prefix[ota_image::prefix_size] = {};
    size_t _prefixLength = 0;
    size_t _received = 0;
    size_t _total = 0;
    char _sha256[65] = {};
    char _expectedVersion[16] = {};
    mbedtls_sha256_context _hash;
    bool _hashStarted = false;
    bool claim(State state);
    bool initialize(size_t size);
    void setState(State state, const char* message);
    void downloadGithub();
    bool readManifest(Manifest& manifest, char* reason, size_t reasonSize);
    void checkAvailability();
    void recordManifest(const Manifest* manifest);
};
