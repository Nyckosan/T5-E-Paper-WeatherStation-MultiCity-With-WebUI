#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

#include <stdint.h>

enum class RuntimeConfigStatus {
    Ok,
    SdInitFailed,
    MissingFile,
    OpenReadFailed,
    JsonParseFailed,
    InvalidSchema,
    OpenWriteFailed,
    SerializeFailed,
    RenameFailed
};

enum class RuntimeUnits {
    Metric,
    Imperial
};

struct RuntimeConfig {
    static constexpr uint16_t kVersion = 1;
    static constexpr uint8_t kMaxCities = 20;

    uint16_t version = kVersion;
    String wifiSsid;
    String wifiPassword;
    String owmApiKey;
    RuntimeUnits units = RuntimeUnits::Metric;
    String cities[kMaxCities];
    uint8_t cityCount = 0;
    uint8_t defaultCityIndex = 0;
};

class RuntimeConfigStore {
public:
    bool begin(String &error);

    RuntimeConfigStatus load(RuntimeConfig &out, String &error);
    RuntimeConfigStatus save(const RuntimeConfig &cfg, String &error);

    bool exists() const;

    static bool validateAndNormalize(RuntimeConfig &cfg, String &error);
    static bool fromJson(JsonObjectConst root, RuntimeConfig &cfg, String &error);
    static void toJson(const RuntimeConfig &cfg, JsonObject root);

    static const char *configPath();
    static const char *tmpConfigPath();
    static const char *configDirPath();
    static const char *statusToString(RuntimeConfigStatus status);

private:
    bool ensureConfigDir(String &error);

    bool _mounted = false;
};
