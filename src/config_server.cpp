#include "config_server.h"

#include <ArduinoJson.h>
#include <WiFi.h>

#include "web_ui_assets.h"

namespace {

constexpr uint32_t kDeferredRebootDelayMs = 500;

const char *modeToCstr(ConfigServerMode mode)
{
    switch (mode) {
        case ConfigServerMode::Sta:
            return "sta";
        case ConfigServerMode::Ap:
            return "ap";
        default:
            return "stopped";
    }
}

} // namespace

ConfigServer::ConfigServer(RuntimeConfigStore &store, RuntimeConfig &runtimeConfig)
    : _store(store),
      _runtimeConfig(runtimeConfig),
      _server(80)
{
}

bool ConfigServer::beginSta()
{
    if (!_routesRegistered) {
        registerRoutes();
        _routesRegistered = true;
    }

    _mode = ConfigServerMode::Sta;
    _apSsid = "";

    if (!_running) {
        _server.begin();
        _running = true;
    }

    return true;
}

bool ConfigServer::beginAp(const String &apSsid)
{
    if (!_routesRegistered) {
        registerRoutes();
        _routesRegistered = true;
    }

    _mode = ConfigServerMode::Ap;
    _apSsid = apSsid;

    if (!_running) {
        _server.begin();
        _running = true;
    }

    return true;
}

void ConfigServer::stop()
{
    if (_running) {
        _server.stop();
        _running = false;
    }

    _mode = ConfigServerMode::Stopped;
    _apSsid = "";
}

void ConfigServer::handleClient()
{
    if (_running) {
        _server.handleClient();
    }
}

bool ConfigServer::rebootPending() const
{
    return _rebootPending;
}

bool ConfigServer::shouldRebootNow(uint32_t nowMs) const
{
    if (!_rebootPending) {
        return false;
    }

    return static_cast<int32_t>(nowMs - _rebootAtMs) >= 0;
}

ConfigServerMode ConfigServer::mode() const
{
    return _mode;
}

String ConfigServer::modeLabel() const
{
    return String(modeToCstr(_mode));
}

const String &ConfigServer::apSsid() const
{
    return _apSsid;
}

void ConfigServer::registerRoutes()
{
    _server.on("/", HTTP_GET, [this]() { handleRoot(); });
    _server.on("/api/status", HTTP_GET, [this]() { handleGetStatus(); });
    _server.on("/api/config", HTTP_GET, [this]() { handleGetConfig(); });
    _server.on("/api/config", HTTP_POST, [this]() { handlePostConfig(); });
    _server.on("/api/reboot", HTTP_POST, [this]() { handlePostReboot(); });
    _server.onNotFound([this]() { handleNotFound(); });
}

void ConfigServer::queueDeferredReboot()
{
    _rebootPending = true;
    _rebootAtMs = millis() + kDeferredRebootDelayMs;
}

void ConfigServer::handleRoot()
{
    _server.send_P(200, "text/html; charset=utf-8", kConfigUiHtml);
}

void ConfigServer::handleGetStatus()
{
    DynamicJsonDocument doc(512);
    doc["ok"] = true;
    doc["mode"] = modeToCstr(_mode);
    doc["ip"] = ipForCurrentMode();
    doc["ap_ssid"] = _apSsid;
    doc["config_path"] = RuntimeConfigStore::configPath();
    doc["city_cap"] = RuntimeConfig::kMaxCities;
    doc["reboot_pending"] = _rebootPending;

    String payload;
    serializeJson(doc, payload);
    sendJson(200, payload);
}

void ConfigServer::handleGetConfig()
{
    DynamicJsonDocument doc(4096);
    doc["ok"] = true;
    JsonObject cfg = doc.createNestedObject("config");
    RuntimeConfigStore::toJson(_runtimeConfig, cfg);

    String payload;
    serializeJson(doc, payload);
    sendJson(200, payload);
}

void ConfigServer::handlePostConfig()
{
    RuntimeConfig candidate;
    String error;
    String errorField;
    if (!parseConfigPayload(candidate, error, errorField)) {
        sendError(400, "VALIDATION_ERROR", error, errorField);
        return;
    }

    RuntimeConfigStatus saveStatus = _store.save(candidate, error);
    if (saveStatus != RuntimeConfigStatus::Ok) {
        sendError(500, "STORAGE_WRITE_FAILED", error);
        return;
    }

    _runtimeConfig = candidate;
    queueDeferredReboot();

    DynamicJsonDocument doc(256);
    doc["ok"] = true;
    doc["saved"] = true;
    doc["reboot_required"] = true;
    doc["message"] = "Configuration saved. Rebooting...";

    String payload;
    serializeJson(doc, payload);
    sendJson(200, payload);
}

void ConfigServer::handlePostReboot()
{
    queueDeferredReboot();

    DynamicJsonDocument doc(192);
    doc["ok"] = true;
    doc["reboot_required"] = true;
    doc["message"] = "Reboot scheduled";

    String payload;
    serializeJson(doc, payload);
    sendJson(200, payload);
}

void ConfigServer::handleNotFound()
{
    sendError(404, "NOT_FOUND", "Endpoint not found");
}

void ConfigServer::sendJson(int statusCode, const String &payload)
{
    _server.send(statusCode, "application/json", payload);
}

void ConfigServer::sendError(int statusCode, const String &errorCode, const String &message, const String &field)
{
    DynamicJsonDocument doc(512);
    doc["ok"] = false;
    doc["error_code"] = errorCode;
    doc["message"] = message;

    if (!field.isEmpty()) {
        JsonArray errors = doc.createNestedArray("errors");
        JsonObject err = errors.createNestedObject();
        err["field"] = field;
        err["message"] = message;
    }

    String payload;
    serializeJson(doc, payload);
    sendJson(statusCode, payload);
}

bool ConfigServer::parseConfigPayload(RuntimeConfig &cfg, String &error, String &errorField)
{
    if (!_server.hasArg("plain")) {
        error = "Missing JSON body";
        errorField = "body";
        return false;
    }

    DynamicJsonDocument doc(8192);
    const DeserializationError jsonErr = deserializeJson(doc, _server.arg("plain"));
    if (jsonErr) {
        error = String("Invalid JSON: ") + jsonErr.c_str();
        errorField = "body";
        return false;
    }

    JsonObjectConst obj = doc.as<JsonObjectConst>();
    if (obj.isNull()) {
        error = "JSON body must be an object";
        errorField = "body";
        return false;
    }

    JsonObjectConst cfgObj = obj;
    if (!obj["config"].isNull()) {
        cfgObj = obj["config"].as<JsonObjectConst>();
    }

    if (cfgObj.isNull()) {
        error = "Missing config object";
        errorField = "config";
        return false;
    }

    if (!RuntimeConfigStore::fromJson(cfgObj, cfg, error)) {
        errorField = "config";
        return false;
    }

    if (!RuntimeConfigStore::validateAndNormalize(cfg, error)) {
        errorField = "config";
        return false;
    }

    return true;
}

String ConfigServer::ipForCurrentMode() const
{
    if (_mode == ConfigServerMode::Ap) {
        return WiFi.softAPIP().toString();
    }

    if (_mode == ConfigServerMode::Sta && WiFi.status() == WL_CONNECTED) {
        return WiFi.localIP().toString();
    }

    return "0.0.0.0";
}
