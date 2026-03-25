#include "runtime_config.h"

#include <FS.h>
#include <SD.h>
#include <SPI.h>

#include "utilities.h"

namespace {

constexpr uint32_t JSON_DOC_CAPACITY = 8192;

bool parseUnits(const String &unitsRaw, RuntimeUnits &units)
{
    String value = unitsRaw;
    value.trim();

    if (value.equalsIgnoreCase("metric")) {
        units = RuntimeUnits::Metric;
        return true;
    }

    if (value.equalsIgnoreCase("imperial")) {
        units = RuntimeUnits::Imperial;
        return true;
    }

    return false;
}

const char *unitsToString(RuntimeUnits units)
{
    return units == RuntimeUnits::Imperial ? "imperial" : "metric";
}

bool trimAndValidateField(String &value,
                          const char *field,
                          size_t minLen,
                          size_t maxLen,
                          String &error)
{
    value.trim();

    if (value.length() < minLen || value.length() > maxLen) {
        error = String(field) + " length must be " + String(minLen) + ".." + String(maxLen);
        return false;
    }

    return true;
}

bool fieldAsString(JsonObjectConst obj,
                   const char *key,
                   String &out,
                   String &error)
{
    if (!obj.containsKey(key)) {
        error = String("Missing field: ") + key;
        return false;
    }

    if (!obj[key].is<const char *>() && !obj[key].is<String>()) {
        error = String("Field must be string: ") + key;
        return false;
    }

    out = obj[key].as<String>();
    return true;
}

void clearCities(RuntimeConfig &cfg)
{
    for (uint8_t i = 0; i < RuntimeConfig::kMaxCities; ++i) {
        cfg.cities[i] = "";
    }
    cfg.cityCount = 0;
}

} // namespace

const char *RuntimeConfigStore::configPath()
{
    return "/config/weather_config.json";
}

const char *RuntimeConfigStore::tmpConfigPath()
{
    return "/config/weather_config.tmp";
}

const char *RuntimeConfigStore::configDirPath()
{
    return "/config";
}

const char *RuntimeConfigStore::statusToString(RuntimeConfigStatus status)
{
    switch (status) {
        case RuntimeConfigStatus::Ok:
            return "Ok";
        case RuntimeConfigStatus::SdInitFailed:
            return "SdInitFailed";
        case RuntimeConfigStatus::MissingFile:
            return "MissingFile";
        case RuntimeConfigStatus::OpenReadFailed:
            return "OpenReadFailed";
        case RuntimeConfigStatus::JsonParseFailed:
            return "JsonParseFailed";
        case RuntimeConfigStatus::InvalidSchema:
            return "InvalidSchema";
        case RuntimeConfigStatus::OpenWriteFailed:
            return "OpenWriteFailed";
        case RuntimeConfigStatus::SerializeFailed:
            return "SerializeFailed";
        case RuntimeConfigStatus::RenameFailed:
            return "RenameFailed";
        default:
            return "Unknown";
    }
}

bool RuntimeConfigStore::begin(String &error)
{
    if (_mounted) {
        return true;
    }

    SPI.begin(SD_SCLK, SD_MISO, SD_MOSI, SD_CS);

    if (!SD.begin(SD_CS, SPI)) {
        error = "SD mount failed";
        _mounted = false;
        return false;
    }

    _mounted = true;
    return true;
}

bool RuntimeConfigStore::exists() const
{
    return _mounted && SD.exists(configPath());
}

RuntimeConfigStatus RuntimeConfigStore::load(RuntimeConfig &out, String &error)
{
    if (!_mounted) {
        error = "SD not initialized";
        return RuntimeConfigStatus::SdInitFailed;
    }

    if (!SD.exists(configPath())) {
        error = "Missing config file";
        return RuntimeConfigStatus::MissingFile;
    }

    File file = SD.open(configPath(), FILE_READ);
    if (!file) {
        error = "Failed to open config file for reading";
        return RuntimeConfigStatus::OpenReadFailed;
    }

    DynamicJsonDocument doc(JSON_DOC_CAPACITY);
    const DeserializationError jsonError = deserializeJson(doc, file);
    file.close();

    if (jsonError) {
        error = String("JSON parse error: ") + jsonError.c_str();
        return RuntimeConfigStatus::JsonParseFailed;
    }

    const JsonObjectConst root = doc.as<JsonObjectConst>();
    RuntimeConfig parsed;
    if (!fromJson(root, parsed, error)) {
        return RuntimeConfigStatus::InvalidSchema;
    }

    if (!validateAndNormalize(parsed, error)) {
        return RuntimeConfigStatus::InvalidSchema;
    }

    out = parsed;
    error = "";
    return RuntimeConfigStatus::Ok;
}

RuntimeConfigStatus RuntimeConfigStore::save(const RuntimeConfig &cfg, String &error)
{
    if (!_mounted) {
        error = "SD not initialized";
        return RuntimeConfigStatus::SdInitFailed;
    }

    RuntimeConfig normalized = cfg;
    if (!validateAndNormalize(normalized, error)) {
        return RuntimeConfigStatus::InvalidSchema;
    }

    if (!ensureConfigDir(error)) {
        return RuntimeConfigStatus::OpenWriteFailed;
    }

    DynamicJsonDocument doc(JSON_DOC_CAPACITY);
    JsonObject root = doc.to<JsonObject>();
    toJson(normalized, root);

    SD.remove(tmpConfigPath());

    File file = SD.open(tmpConfigPath(), FILE_WRITE);
    if (!file) {
        error = "Failed to open temp config file for writing";
        return RuntimeConfigStatus::OpenWriteFailed;
    }

    const size_t written = serializeJson(doc, file);
    file.flush();
    file.close();

    if (written == 0) {
        SD.remove(tmpConfigPath());
        error = "Failed to serialize config JSON";
        return RuntimeConfigStatus::SerializeFailed;
    }

    if (SD.exists(configPath()) && !SD.remove(configPath())) {
        SD.remove(tmpConfigPath());
        error = "Failed to remove existing config file";
        return RuntimeConfigStatus::RenameFailed;
    }

    if (!SD.rename(tmpConfigPath(), configPath())) {
        SD.remove(tmpConfigPath());
        error = "Failed to rename temp config file";
        return RuntimeConfigStatus::RenameFailed;
    }

    error = "";
    return RuntimeConfigStatus::Ok;
}

bool RuntimeConfigStore::validateAndNormalize(RuntimeConfig &cfg, String &error)
{
    if (cfg.version != RuntimeConfig::kVersion) {
        error = "Unsupported config version";
        return false;
    }

    if (!trimAndValidateField(cfg.wifiSsid, "wifi.ssid", 1, 32, error)) {
        return false;
    }

    if (!trimAndValidateField(cfg.wifiPassword, "wifi.password", 1, 63, error)) {
        return false;
    }

    if (!trimAndValidateField(cfg.owmApiKey, "owm.api_key", 8, 128, error)) {
        return false;
    }

    if (cfg.cityCount == 0 || cfg.cityCount > RuntimeConfig::kMaxCities) {
        error = "cities must contain 1..20 entries";
        return false;
    }

    String uniqueCities[RuntimeConfig::kMaxCities];
    uint8_t uniqueCount = 0;

    for (uint8_t i = 0; i < cfg.cityCount; ++i) {
        String city = cfg.cities[i];
        city.trim();

        if (city.isEmpty()) {
            error = "cities contains empty entry";
            return false;
        }

        if (city.length() > 64) {
            error = "city entry exceeds 64 characters";
            return false;
        }

        bool duplicate = false;
        for (uint8_t j = 0; j < uniqueCount; ++j) {
            if (uniqueCities[j].equalsIgnoreCase(city)) {
                duplicate = true;
                break;
            }
        }

        if (!duplicate) {
            uniqueCities[uniqueCount] = city;
            ++uniqueCount;
        }
    }

    if (uniqueCount == 0) {
        error = "cities must contain at least one unique entry";
        return false;
    }

    if (cfg.defaultCityIndex >= uniqueCount) {
        error = "default_city_index out of range";
        return false;
    }

    clearCities(cfg);
    for (uint8_t i = 0; i < uniqueCount; ++i) {
        cfg.cities[i] = uniqueCities[i];
    }
    cfg.cityCount = uniqueCount;

    error = "";
    return true;
}

bool RuntimeConfigStore::fromJson(JsonObjectConst root, RuntimeConfig &cfg, String &error)
{
    clearCities(cfg);

    if (root.isNull()) {
        error = "Config root is not an object";
        return false;
    }

    if (!root.containsKey("version") || !root["version"].is<uint16_t>()) {
        error = "Missing or invalid field: version";
        return false;
    }
    cfg.version = root["version"].as<uint16_t>();

    const JsonObjectConst wifi = root["wifi"].as<JsonObjectConst>();
    if (wifi.isNull()) {
        error = "Missing object: wifi";
        return false;
    }

    if (!fieldAsString(wifi, "ssid", cfg.wifiSsid, error)) {
        return false;
    }

    if (!fieldAsString(wifi, "password", cfg.wifiPassword, error)) {
        return false;
    }

    const JsonObjectConst owm = root["owm"].as<JsonObjectConst>();
    if (owm.isNull()) {
        error = "Missing object: owm";
        return false;
    }

    if (!fieldAsString(owm, "api_key", cfg.owmApiKey, error)) {
        return false;
    }

    const JsonObjectConst weather = root["weather"].as<JsonObjectConst>();
    if (weather.isNull()) {
        error = "Missing object: weather";
        return false;
    }

    String unitsValue;
    if (!fieldAsString(weather, "units", unitsValue, error)) {
        return false;
    }

    if (!parseUnits(unitsValue, cfg.units)) {
        error = "weather.units must be metric or imperial";
        return false;
    }

    const JsonArrayConst cities = root["cities"].as<JsonArrayConst>();
    if (cities.isNull()) {
        error = "Missing array: cities";
        return false;
    }

    if (cities.size() == 0 || cities.size() > RuntimeConfig::kMaxCities) {
        error = "cities must contain 1..20 entries";
        return false;
    }

    for (JsonVariantConst city : cities) {
        if (!city.is<const char *>() && !city.is<String>()) {
            error = "cities entries must be strings";
            return false;
        }

        cfg.cities[cfg.cityCount] = city.as<String>();
        ++cfg.cityCount;
    }

    if (!root.containsKey("default_city_index") || !root["default_city_index"].is<uint8_t>()) {
        error = "Missing or invalid field: default_city_index";
        return false;
    }

    cfg.defaultCityIndex = root["default_city_index"].as<uint8_t>();
    return true;
}

void RuntimeConfigStore::toJson(const RuntimeConfig &cfg, JsonObject root)
{
    root["version"] = cfg.version;

    JsonObject wifi = root.createNestedObject("wifi");
    wifi["ssid"] = cfg.wifiSsid;
    wifi["password"] = cfg.wifiPassword;

    JsonObject owm = root.createNestedObject("owm");
    owm["api_key"] = cfg.owmApiKey;

    JsonObject weather = root.createNestedObject("weather");
    weather["units"] = unitsToString(cfg.units);

    JsonArray cities = root.createNestedArray("cities");
    for (uint8_t i = 0; i < cfg.cityCount; ++i) {
        cities.add(cfg.cities[i]);
    }

    root["default_city_index"] = cfg.defaultCityIndex;
}

bool RuntimeConfigStore::ensureConfigDir(String &error)
{
    if (SD.exists(configDirPath())) {
        return true;
    }

    if (!SD.mkdir(configDirPath())) {
        error = "Failed to create config directory";
        return false;
    }

    return true;
}
