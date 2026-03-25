#include <Arduino.h>

#include <WiFi.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <time.h>

#include "app_config.h"
#include "config_server.h"
#include "display_renderer.h"
#include "runtime_config.h"
#include "state_store.h"
#include "touch_input.h"
#include "weather_client.h"
#include "weather_types.h"

namespace {

constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 20000;
constexpr uint32_t NTP_WAIT_TIMEOUT_MS = 12000;
constexpr uint32_t DEFAULT_UPDATE_INTERVAL_SECONDS = 3600;

[[noreturn]] void runConfigPortal(const String &title, const String &detail);
String buildSetupApSsid();

DisplayRenderer gDisplay;
TouchInput gTouch;
StateStore gStateStore;
RuntimeConfigStore gRuntimeStore;
RuntimeConfig gRuntimeConfig;
ConfigServer gConfigServer(gRuntimeStore, gRuntimeConfig);
WeatherClient gWeather("");

CityState gCities[AppConfig::kRuntimeCityCap];
uint8_t gCityCount = 0;

const char *resetReasonLabel(esp_reset_reason_t reason)
{
    switch (reason) {
        case ESP_RST_UNKNOWN:
            return "unknown";
        case ESP_RST_POWERON:
            return "poweron";
        case ESP_RST_EXT:
            return "external";
        case ESP_RST_SW:
            return "software";
        case ESP_RST_PANIC:
            return "panic";
        case ESP_RST_INT_WDT:
            return "int_wdt";
        case ESP_RST_TASK_WDT:
            return "task_wdt";
        case ESP_RST_WDT:
            return "other_wdt";
        case ESP_RST_DEEPSLEEP:
            return "deepsleep";
        case ESP_RST_BROWNOUT:
            return "brownout";
        case ESP_RST_SDIO:
            return "sdio";
#if defined(ESP_RST_USB)
        case ESP_RST_USB:
            return "usb";
#endif
#if defined(ESP_RST_JTAG)
        case ESP_RST_JTAG:
            return "jtag";
#endif
        default:
            return "unmapped";
    }
}

const char *wakeupCauseLabel(esp_sleep_wakeup_cause_t cause)
{
    switch (cause) {
        case ESP_SLEEP_WAKEUP_UNDEFINED:
            return "undefined";
        case ESP_SLEEP_WAKEUP_ALL:
            return "all";
        case ESP_SLEEP_WAKEUP_EXT0:
            return "ext0";
        case ESP_SLEEP_WAKEUP_EXT1:
            return "ext1";
        case ESP_SLEEP_WAKEUP_TIMER:
            return "timer";
        case ESP_SLEEP_WAKEUP_TOUCHPAD:
            return "touchpad";
        case ESP_SLEEP_WAKEUP_ULP:
            return "ulp";
        case ESP_SLEEP_WAKEUP_GPIO:
            return "gpio";
        case ESP_SLEEP_WAKEUP_UART:
            return "uart";
        case ESP_SLEEP_WAKEUP_WIFI:
            return "wifi";
        case ESP_SLEEP_WAKEUP_COCPU:
            return "cocpu";
        case ESP_SLEEP_WAKEUP_COCPU_TRAP_TRIG:
            return "cocpu_trap";
        case ESP_SLEEP_WAKEUP_BT:
            return "bt";
        default:
            return "unmapped";
    }
}

void logBootDiagnostics()
{
    const esp_reset_reason_t resetReason = esp_reset_reason();
    const esp_sleep_wakeup_cause_t wakeCause = esp_sleep_get_wakeup_cause();

    Serial.printf("[boot] reset=%d (%s) wake=%d (%s)\r\n",
                  static_cast<int>(resetReason),
                  resetReasonLabel(resetReason),
                  static_cast<int>(wakeCause),
                  wakeupCauseLabel(wakeCause));
}

String maskedKeyInfo(const String &rawKey)
{
    String key = rawKey;
    key.trim();

    const size_t len = key.length();
    String suffix = key;
    if (len > 4) {
        suffix = key.substring(len - 4);
    }

    return "len=" + String(len) + ", suffix=" + suffix;
}

const char *runtimeConfigStatusLabel(RuntimeConfigStatus status)
{
    switch (status) {
        case RuntimeConfigStatus::Ok:
            return "ok";
        case RuntimeConfigStatus::SdInitFailed:
            return "sd_init_failed";
        case RuntimeConfigStatus::MissingFile:
            return "missing_file";
        case RuntimeConfigStatus::OpenReadFailed:
            return "open_read_failed";
        case RuntimeConfigStatus::JsonParseFailed:
            return "json_parse_failed";
        case RuntimeConfigStatus::InvalidSchema:
            return "invalid_schema";
        case RuntimeConfigStatus::OpenWriteFailed:
            return "open_write_failed";
        case RuntimeConfigStatus::SerializeFailed:
            return "serialize_failed";
        case RuntimeConfigStatus::RenameFailed:
            return "rename_failed";
        default:
            return "unknown";
    }
}

String runtimeConfigSetupReason(RuntimeConfigStatus status)
{
    switch (status) {
        case RuntimeConfigStatus::MissingFile:
            return "";
        case RuntimeConfigStatus::JsonParseFailed:
        case RuntimeConfigStatus::InvalidSchema:
            return "SD config is invalid";
        case RuntimeConfigStatus::OpenReadFailed:
            return "Cannot read SD config";
        case RuntimeConfigStatus::SdInitFailed:
            return "SD card init failed";
        case RuntimeConfigStatus::OpenWriteFailed:
        case RuntimeConfigStatus::SerializeFailed:
        case RuntimeConfigStatus::RenameFailed:
            return "Cannot save SD config";
        default:
            return "Setup required";
    }
}

bool useImperialUnits()
{
    return gRuntimeConfig.units == RuntimeUnits::Imperial;
}

uint8_t clampIndex(uint8_t candidate)
{
    if (gCityCount == 0) {
        return 0;
    }
    return static_cast<uint8_t>(candidate % gCityCount);
}

bool initializeCitiesFromRuntimeConfig()
{
    gCityCount = 0;
    for (uint8_t i = 0; i < AppConfig::kRuntimeCityCap; ++i) {
        gCities[i] = CityState{};
    }

    const uint8_t maxCities = static_cast<uint8_t>(RuntimeConfig::kMaxCities < AppConfig::kRuntimeCityCap
                                                        ? RuntimeConfig::kMaxCities
                                                        : AppConfig::kRuntimeCityCap);

    const uint8_t count = gRuntimeConfig.cityCount < maxCities ? gRuntimeConfig.cityCount : maxCities;
    for (uint8_t i = 0; i < count; ++i) {
        const String query = gRuntimeConfig.cities[i];
        if (query.isEmpty()) {
            continue;
        }

        gCities[gCityCount].query = query;
        ++gCityCount;
    }

    return gCityCount > 0;
}

bool connectWifi(const String &ssid, const String &password)
{
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(ssid.c_str(), password.c_str());

    const uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED) {
        delay(200);
        if ((millis() - start) > WIFI_CONNECT_TIMEOUT_MS) {
            return false;
        }
    }

    return true;
}

void disconnectWifi()
{
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
}

bool syncTime()
{
    configTime(0, 0, AppConfig::kNtpServer1, AppConfig::kNtpServer2);

    const uint32_t start = millis();
    while ((millis() - start) < NTP_WAIT_TIMEOUT_MS) {
        const time_t now = time(nullptr);
        if (now > 1700000000) {
            return true;
        }
        delay(200);
    }

    return false;
}

void refreshStaleFlags()
{
    const time_t now = time(nullptr);

    for (uint8_t i = 0; i < gCityCount; ++i) {
        CityState &city = gCities[i];
        if (!city.snapshot.valid) {
            city.snapshot.stale = true;
            continue;
        }

        if (now <= 0 || city.snapshot.fetchedAtEpoch <= 0) {
            city.snapshot.stale = true;
            continue;
        }

        const int64_t age = static_cast<int64_t>(now) - city.snapshot.fetchedAtEpoch;
        city.snapshot.stale = age > AppConfig::kStaleAfterSeconds;
    }
}

String statusDetailForCity(const CityState &city)
{
    if (!city.lastError.isEmpty()) {
        String detail = city.lastError;
        if (detail.length() > 72) {
            detail = detail.substring(0, 69) + "...";
        }
        return detail;
    }

    return "No data for " + city.query;
}

bool isApiKeyConfigError(const String &error)
{
    String lower = error;
    lower.toLowerCase();
    return lower.indexOf("api key") >= 0 ||
           lower.startsWith("http 401") ||
           lower.startsWith("http 403");
}

bool isGeocodeConfigError(const String &error)
{
    String lower = error;
    lower.toLowerCase();
    return lower.indexOf("geocoding returned no results") >= 0 ||
           lower.indexOf("no geocode match") >= 0 ||
           lower.indexOf("city query is empty") >= 0 ||
           lower.indexOf("no coordinates") >= 0;
}

bool isSetupRecoverableWeatherConfigError(const String &error)
{
    return isApiKeyConfigError(error) || isGeocodeConfigError(error);
}

String setupDetailForWeatherConfigError(const CityState &city)
{
    if (isApiKeyConfigError(city.lastError)) {
        return "API key failed for " + city.query;
    }
    if (isGeocodeConfigError(city.lastError)) {
        return "City geocode failed for " + city.query;
    }
    return "Weather config failed for " + city.query;
}

bool refreshCity(uint8_t cityIndex)
{
    if (cityIndex >= gCityCount) {
        return false;
    }

    CityState &city = gCities[cityIndex];
    const bool ok = gWeather.fetchCityWeather(city);
    if (!ok) {
        city.lastError = gWeather.lastError();
        city.snapshot.stale = true;
        Serial.println("[weather] Failed " + city.query + " -> " + city.lastError);

        if (isSetupRecoverableWeatherConfigError(city.lastError)) {
            runConfigPortal("Error: Verify Setup", setupDetailForWeatherConfigError(city));
        }
        return false;
    }

    city.lastError = "";
    city.snapshot.stale = false;
    gStateStore.saveCityState(cityIndex, city);

    Serial.println("[weather] Updated " + city.query + " -> " + city.resolvedName);
    return true;
}

uint32_t computeSleepSeconds()
{
    const uint32_t interval =
        (AppConfig::kUpdateIntervalSeconds == 0) ? DEFAULT_UPDATE_INTERVAL_SECONDS
                                                  : AppConfig::kUpdateIntervalSeconds;

    const time_t now = time(nullptr);
    if (now <= 0) {
        return interval;
    }

    const uint32_t secondsPastInterval = static_cast<uint32_t>(now) % interval;
    if (secondsPastInterval == 0) {
        return interval;
    }

    return interval - secondsPastInterval;
}

time_t currentRefreshBoundary(time_t now, uint32_t intervalSeconds)
{
    if (now <= 0 || intervalSeconds == 0) {
        return 0;
    }

    return now - (now % static_cast<time_t>(intervalSeconds));
}

void enterDeepSleep()
{
    const uint32_t sleepSeconds = computeSleepSeconds();
    const uint64_t sleepMicros = static_cast<uint64_t>(sleepSeconds) * 1000000ULL;
    esp_sleep_enable_timer_wakeup(sleepMicros);

    Serial.printf("[sleep] timer wake in %lu seconds\r\n", static_cast<unsigned long>(sleepSeconds));

    if (AppConfig::kEnableTouchWakeup) {
        const gpio_num_t touchPin = static_cast<gpio_num_t>(TouchPins::kTouchInt);
        const uint64_t touchMask = 1ULL << TouchPins::kTouchInt;

        pinMode(TouchPins::kTouchInt, INPUT_PULLUP);
        const bool wakeOnHigh = digitalRead(TouchPins::kTouchInt) == LOW;

        bool configuredDeepSleepTouchWake = false;
#if SOC_GPIO_SUPPORT_DEEPSLEEP_WAKEUP
        if (esp_sleep_is_valid_wakeup_gpio(touchPin)) {
            const esp_deepsleep_gpio_wake_up_mode_t deepSleepMode =
                wakeOnHigh ? ESP_GPIO_WAKEUP_GPIO_HIGH : ESP_GPIO_WAKEUP_GPIO_LOW;
            const esp_err_t deepSleepErr = esp_deep_sleep_enable_gpio_wakeup(touchMask, deepSleepMode);
            configuredDeepSleepTouchWake = (deepSleepErr == ESP_OK);
            if (!configuredDeepSleepTouchWake) {
                Serial.printf("[sleep] deep-sleep touch wake setup failed: %d\r\n", static_cast<int>(deepSleepErr));
            }
        }
#endif

        if (!configuredDeepSleepTouchWake) {
            Serial.printf("[sleep] touch wake unavailable on GPIO %d; timer wake only\r\n", TouchPins::kTouchInt);
        }
    }

    epd_poweroff_all();
    esp_deep_sleep_start();
}

uint8_t totalPageCount()
{
    return static_cast<uint8_t>(gCityCount + 1);
}

uint8_t clampPageIndex(uint8_t candidate)
{
    const uint8_t pages = totalPageCount();
    if (pages == 0) {
        return 0;
    }
    return static_cast<uint8_t>(candidate % pages);
}

String currentConfigUrl()
{
    if (gConfigServer.mode() == ConfigServerMode::Ap) {
        return "http://192.168.4.1";
    }

    if (gConfigServer.mode() == ConfigServerMode::Sta && WiFi.status() == WL_CONNECTED) {
        return "http://" + WiFi.localIP().toString();
    }

    return "";
}

void renderActivePage(uint8_t activePageIndex, bool forceFullRefresh, bool useImperial)
{
    const uint8_t pages = totalPageCount();
    const uint8_t pageIndex = clampPageIndex(activePageIndex);

    if (pageIndex >= gCityCount) {
        const bool configServerReachable =
            (gConfigServer.mode() == ConfigServerMode::Ap) ||
            ((gConfigServer.mode() == ConfigServerMode::Sta) && WiFi.status() == WL_CONNECTED);

        const uint8_t defaultCityIndex = clampIndex(gRuntimeConfig.defaultCityIndex);
        gDisplay.renderConfigPage(currentConfigUrl(),
                                  buildSetupApSsid(),
                                  configServerReachable,
                                  useImperial,
                                  gCityCount,
                                  defaultCityIndex,
                                  pageIndex,
                                  pages,
                                  forceFullRefresh);
        return;
    }

    const CityState &city = gCities[pageIndex];
    if (!city.snapshot.valid) {
        gDisplay.renderStatusMessage("Weather unavailable", statusDetailForCity(city), true);
        return;
    }

    gDisplay.renderDashboard(city, pageIndex, pages, forceFullRefresh, useImperial);
}

String buildSetupApSsid()
{
    const uint32_t chip = static_cast<uint32_t>(ESP.getEfuseMac() & 0xFFFFU);
    char suffix[5] = {0};
    snprintf(suffix, sizeof(suffix), "%04X", static_cast<unsigned int>(chip));
    return String(AppConfig::kConfigApSsidPrefix) + "-" + suffix;
}

[[noreturn]] void runConfigPortal(const String &title, const String &detail)
{
    disconnectWifi();

    const String apSsid = buildSetupApSsid();
    WiFi.mode(WIFI_AP);
    const bool apReady = WiFi.softAP(apSsid.c_str());
    if (!apReady) {
        gDisplay.renderStatusMessage("Setup error", "Failed to start AP mode", true);
    } else {
        gConfigServer.beginAp(apSsid);
        String message;
        if (!detail.isEmpty()) {
            message = detail + "\n\n";
        }
        message += "1. Connect to Wi-Fi: " + apSsid + "\n" +
                   "2. Open browser: http://192.168.4.1\n" +
                   "3. Fill settings and tap Save";

        Serial.println("[setup] " + detail);
        Serial.println("[setup] Join AP: " + apSsid);
        Serial.println("[setup] Open: http://192.168.4.1");
        Serial.println("[setup] Fill fields and tap Save.");

        gDisplay.renderStatusMessage(title, message, true);
    }

    while (true) {
        gConfigServer.handleClient();
        if (gConfigServer.shouldRebootNow(millis())) {
            ESP.restart();
        }
        delay(AppConfig::kConfigServerPollMs);
    }
}

} // namespace

void setup()
{
    Serial.begin(115200);
    delay(100);
    logBootDiagnostics();

    if (!gDisplay.begin()) {
        while (true) {
            delay(1000);
        }
    }

    gDisplay.renderStatusMessage("Boot", "Initializing weather station", true);

    if (!gStateStore.begin()) {
        gDisplay.renderStatusMessage("Storage error", "Failed to initialize state store", true);
        delay(4000);
        enterDeepSleep();
    }

    String configError;
    if (!gRuntimeStore.begin(configError)) {
        runConfigPortal("Error: Verify Setup", "SD card init failed");
    }

    RuntimeConfig loadedConfig;
    RuntimeConfigStatus loadStatus = gRuntimeStore.load(loadedConfig, configError);
    if (loadStatus != RuntimeConfigStatus::Ok) {
        Serial.println("[cfg] Runtime config load failed: " + String(runtimeConfigStatusLabel(loadStatus)) +
                       " (" + configError + ")");
        const String setupTitle =
            (loadStatus == RuntimeConfigStatus::MissingFile) ? "Setup required"
                                                             : "Error: Verify Setup";
        runConfigPortal(setupTitle, runtimeConfigSetupReason(loadStatus));
    }

    gRuntimeConfig = loadedConfig;
    gWeather.setApiKey(gRuntimeConfig.owmApiKey);

    Serial.println("[cfg] OWM key " + maskedKeyInfo(gRuntimeConfig.owmApiKey));
    Serial.println(String("[cfg] Units ") +
                   (gRuntimeConfig.units == RuntimeUnits::Imperial ? "imperial" : "metric"));

    if (!initializeCitiesFromRuntimeConfig()) {
        runConfigPortal("Error: Verify Setup", "Add at least one city");
    }

    const bool useImperial = useImperialUnits();

    uint8_t selectedCityIndex = clampIndex(gRuntimeConfig.defaultCityIndex);
    uint8_t activePageIndex = selectedCityIndex;
    uint8_t roundRobinIndex = 0;
    uint32_t refreshCounter = 0;

    gStateStore.loadRoundRobinIndex(roundRobinIndex);
    gStateStore.loadRefreshCounter(refreshCounter);
    roundRobinIndex = clampIndex(roundRobinIndex);

    for (uint8_t i = 0; i < gCityCount; ++i) {
        CityState loaded;
        if (!gStateStore.loadCityState(i, loaded)) {
            continue;
        }

        const String configuredQuery = gCities[i].query;
        if (!configuredQuery.equalsIgnoreCase(loaded.query)) {
            gCities[i] = CityState{};
            gCities[i].query = configuredQuery;
            continue;
        }

        loaded.query = configuredQuery;
        gCities[i] = loaded;
    }

    gTouch.begin();

    gDisplay.renderStatusMessage("Network", "Connecting Wi-Fi", true);
    if (!connectWifi(gRuntimeConfig.wifiSsid, gRuntimeConfig.wifiPassword)) {
        runConfigPortal("Error: Verify Setup", "Wi-Fi connection failed");
    }

    gConfigServer.beginSta();
    syncTime();

    refreshCity(selectedCityIndex);
    if (gCityCount > 1) {
        uint8_t extraCity = roundRobinIndex;
        if (extraCity == selectedCityIndex) {
            extraCity = clampIndex(static_cast<uint8_t>(extraCity + 1));
        }

        refreshCity(extraCity);
        roundRobinIndex = clampIndex(static_cast<uint8_t>(extraCity + 1));
        gStateStore.saveRoundRobinIndex(roundRobinIndex);
    }

    refreshStaleFlags();
    renderActivePage(activePageIndex, true, useImperial);

    gStateStore.saveRefreshCounter(refreshCounter + 1);
    gStateStore.saveActiveCityIndex(selectedCityIndex);

    const uint32_t refreshIntervalSec =
        (AppConfig::kUpdateIntervalSeconds == 0) ? DEFAULT_UPDATE_INTERVAL_SECONDS
                                                 : AppConfig::kUpdateIntervalSeconds;
    time_t lastRefreshBoundary = currentRefreshBoundary(time(nullptr), refreshIntervalSec);

    uint32_t interactionStart = millis();
    while ((millis() - interactionStart) < AppConfig::kInteractionWindowMs) {
        gConfigServer.handleClient();
        if (gConfigServer.shouldRebootNow(millis())) {
            ESP.restart();
        }

        const time_t now = time(nullptr);
        const time_t boundary = currentRefreshBoundary(now, refreshIntervalSec);
        if (boundary > 0 && boundary > lastRefreshBoundary) {
            lastRefreshBoundary = boundary;
            Serial.println("[refresh] on-hour boundary reached during interaction window");

            const bool canUseWifiNow = WiFi.status() == WL_CONNECTED;
            if (canUseWifiNow) {
                refreshCity(selectedCityIndex);

                if (gCityCount > 1) {
                    uint8_t extraCity = roundRobinIndex;
                    if (extraCity == selectedCityIndex) {
                        extraCity = clampIndex(static_cast<uint8_t>(extraCity + 1));
                    }

                    refreshCity(extraCity);
                    roundRobinIndex = clampIndex(static_cast<uint8_t>(extraCity + 1));
                    gStateStore.saveRoundRobinIndex(roundRobinIndex);
                }
            } else if (selectedCityIndex < gCityCount) {
                gCities[selectedCityIndex].lastError = "Wi-Fi unavailable at hourly refresh";
                gCities[selectedCityIndex].snapshot.stale = true;
            }

            refreshStaleFlags();
            renderActivePage(activePageIndex, true, useImperial);

            ++refreshCounter;
            gStateStore.saveRefreshCounter(refreshCounter);
            gStateStore.saveActiveCityIndex(selectedCityIndex);

            interactionStart = millis();
            continue;
        }

        const TouchAction action = gTouch.pollTouchAction(AppConfig::kTouchDebounceMs);
        if (action == TouchAction::None) {
            delay(AppConfig::kConfigServerPollMs);
            continue;
        }

        if (action == TouchAction::EnterConfigMode) {
            if (activePageIndex == gCityCount) {
                runConfigPortal("Config mode", "Manage Wi-Fi, API key, cities, and units");
            }
            continue;
        }

        const uint8_t pageCount = totalPageCount();
        if (action == TouchAction::PrevCity) {
            activePageIndex = (activePageIndex == 0) ? static_cast<uint8_t>(pageCount - 1)
                                                     : static_cast<uint8_t>(activePageIndex - 1);
        } else if (action == TouchAction::NextCity) {
            activePageIndex = static_cast<uint8_t>((activePageIndex + 1) % pageCount);
        }

        if (activePageIndex < gCityCount) {
            selectedCityIndex = activePageIndex;
            gStateStore.saveActiveCityIndex(selectedCityIndex);
        }

        refreshStaleFlags();

        if (activePageIndex < gCityCount &&
            WiFi.status() == WL_CONNECTED &&
            gCities[selectedCityIndex].snapshot.stale) {
            refreshCity(selectedCityIndex);
            refreshStaleFlags();
        }

        renderActivePage(activePageIndex, true, useImperial);
        interactionStart = millis();
    }

    gConfigServer.stop();
    disconnectWifi();

    if (!AppConfig::kEnableTouchWakeup && AppConfig::kStayAwakeWhenTouchWakeDisabled) {
        Serial.println("[run] touch wake disabled; staying awake for interactive mode");

        const uint32_t refreshIntervalSec =
            (AppConfig::kUpdateIntervalSeconds == 0) ? DEFAULT_UPDATE_INTERVAL_SECONDS
                                                     : AppConfig::kUpdateIntervalSeconds;
        const uint32_t refreshIntervalMs = refreshIntervalSec * 1000UL;
        uint32_t lastRefreshMs = millis();
        time_t lastRefreshBoundaryAwake = currentRefreshBoundary(time(nullptr), refreshIntervalSec);

        while (true) {
            const TouchAction action = gTouch.pollTouchAction(AppConfig::kTouchDebounceMs);
            if (action != TouchAction::None) {
                if (action == TouchAction::EnterConfigMode) {
                    if (activePageIndex == gCityCount) {
                        runConfigPortal("Config mode", "Manage Wi-Fi, API key, cities, and units");
                    }
                } else {
                    const uint8_t pageCount = totalPageCount();
                    if (action == TouchAction::PrevCity) {
                        activePageIndex = (activePageIndex == 0) ? static_cast<uint8_t>(pageCount - 1)
                                                                 : static_cast<uint8_t>(activePageIndex - 1);
                    } else if (action == TouchAction::NextCity) {
                        activePageIndex = static_cast<uint8_t>((activePageIndex + 1) % pageCount);
                    }

                    if (activePageIndex < gCityCount) {
                        selectedCityIndex = activePageIndex;
                        gStateStore.saveActiveCityIndex(selectedCityIndex);
                    }

                    refreshStaleFlags();
                    renderActivePage(activePageIndex, true, useImperial);
                }
            }

            bool periodicRefreshDue = false;
            const time_t now = time(nullptr);
            const time_t boundary = currentRefreshBoundary(now, refreshIntervalSec);
            if (boundary > 0) {
                periodicRefreshDue = boundary > lastRefreshBoundaryAwake;
                if (periodicRefreshDue) {
                    lastRefreshBoundaryAwake = boundary;
                    Serial.printf("[refresh] on-hour boundary reached: %lld\r\n", static_cast<long long>(boundary));
                }
            } else if ((millis() - lastRefreshMs) >= refreshIntervalMs) {
                periodicRefreshDue = true;
                lastRefreshMs = millis();
            }

            if (periodicRefreshDue) {
                gDisplay.renderStatusMessage("Network", "Refreshing weather", true);

                const bool periodicWifiConnected =
                    connectWifi(gRuntimeConfig.wifiSsid, gRuntimeConfig.wifiPassword);
                if (periodicWifiConnected) {
                    syncTime();
                    refreshCity(selectedCityIndex);

                    if (gCityCount > 1) {
                        uint8_t extraCity = roundRobinIndex;
                        if (extraCity == selectedCityIndex) {
                            extraCity = clampIndex(static_cast<uint8_t>(extraCity + 1));
                        }

                        refreshCity(extraCity);
                        roundRobinIndex = clampIndex(static_cast<uint8_t>(extraCity + 1));
                        gStateStore.saveRoundRobinIndex(roundRobinIndex);
                    }
                } else if (selectedCityIndex < gCityCount) {
                    gCities[selectedCityIndex].lastError = "Wi-Fi connection failed";
                    gCities[selectedCityIndex].snapshot.stale = true;
                }

                disconnectWifi();
                refreshStaleFlags();
                renderActivePage(activePageIndex, true, useImperial);

                ++refreshCounter;
                gStateStore.saveRefreshCounter(refreshCounter);
                gStateStore.saveActiveCityIndex(selectedCityIndex);
                lastRefreshMs = millis();

                const time_t nowAfterRefresh = time(nullptr);
                const time_t boundaryAfterRefresh =
                    currentRefreshBoundary(nowAfterRefresh, refreshIntervalSec);
                if (boundaryAfterRefresh > 0) {
                    lastRefreshBoundaryAwake = boundaryAfterRefresh;
                }
            }

            delay(20);
        }
    }

    enterDeepSleep();
}

void loop()
{
    delay(1000);
}
