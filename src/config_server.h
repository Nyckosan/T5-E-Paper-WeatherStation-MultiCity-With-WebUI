#pragma once

#include <Arduino.h>
#include <WebServer.h>

#include "runtime_config.h"

enum class ConfigServerMode {
    Stopped,
    Sta,
    Ap,
};

class ConfigServer {
public:
    ConfigServer(RuntimeConfigStore &store, RuntimeConfig &runtimeConfig);

    bool beginSta();
    bool beginAp(const String &apSsid);
    void stop();

    void handleClient();

    bool rebootPending() const;
    bool shouldRebootNow(uint32_t nowMs) const;

    ConfigServerMode mode() const;
    String modeLabel() const;
    const String &apSsid() const;

private:
    void registerRoutes();
    void queueDeferredReboot();

    void handleRoot();
    void handleGetStatus();
    void handleGetConfig();
    void handlePostConfig();
    void handlePostReboot();
    void handleNotFound();

    void sendJson(int statusCode, const String &payload);
    void sendError(int statusCode, const String &errorCode, const String &message, const String &field = "");
    bool parseConfigPayload(RuntimeConfig &cfg, String &error, String &errorField);
    String ipForCurrentMode() const;

    RuntimeConfigStore &_store;
    RuntimeConfig &_runtimeConfig;
    WebServer _server;

    bool _routesRegistered = false;
    bool _running = false;
    bool _rebootPending = false;
    uint32_t _rebootAtMs = 0;
    ConfigServerMode _mode = ConfigServerMode::Stopped;
    String _apSsid;
};

