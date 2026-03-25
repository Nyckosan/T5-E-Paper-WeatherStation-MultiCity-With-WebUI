#pragma once

#include <Arduino.h>

static const char kConfigUiHtml[] PROGMEM = R"HTML(
<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>T5 Weather Setup</title>
  <style>
    :root{
      --bg:#f4f7fb;
      --bg2:#e9eef8;
      --card:#ffffff;
      --text:#182233;
      --muted:#66738a;
      --line:#d9e0ec;
      --accent:#0b8f6f;
      --accent2:#2f6feb;
      --danger:#c33f5a;
      --warn:#ad6a00;
      --ok:#0f7a47;
      --shadow:0 10px 28px rgba(13,38,76,.08);
      --radius:16px;
    }
    *{box-sizing:border-box}
    html,body{margin:0;padding:0}
    body{
      min-height:100vh;
      font:15px/1.45 "Manrope","Segoe UI Variable Text","Trebuchet MS",sans-serif;
      color:var(--text);
      background:
        radial-gradient(1100px 540px at 10% -10%, #dff1ec 0%, transparent 60%),
        radial-gradient(1100px 540px at 90% -20%, #dfe8fb 0%, transparent 55%),
        linear-gradient(180deg,var(--bg),var(--bg2));
      padding:18px;
    }
    .shell{
      max-width:1020px;
      margin:0 auto;
      display:grid;
      gap:14px;
    }
    .hero{
      background:linear-gradient(120deg,#122841,#1f3f67);
      color:#f7fbff;
      border-radius:var(--radius);
      padding:16px 18px;
      box-shadow:var(--shadow);
    }
    .hero h1{margin:0 0 6px;font-size:1.2rem;letter-spacing:.2px}
    .hero p{margin:0;color:#d8e7f7;font-size:.95rem}
    .status{
      border-radius:12px;
      padding:10px 12px;
      font-weight:600;
      display:none;
      border:1px solid transparent;
      background:#fff;
    }
    .status.show{display:block}
    .status.info{border-color:#b9d4ff;color:#1854ab;background:#edf4ff}
    .status.ok{border-color:#9fddba;color:var(--ok);background:#ecfaf2}
    .status.warn{border-color:#f2d29b;color:var(--warn);background:#fff8ea}
    .status.err{border-color:#f1b0bd;color:var(--danger);background:#fff1f4}
    .grid{
      display:grid;
      grid-template-columns:1fr;
      gap:12px;
    }
    @media (min-width:820px){
      .grid{
        grid-template-columns:1fr 1fr;
      }
      .wide{grid-column:1 / -1}
    }
    .card{
      background:var(--card);
      border:1px solid var(--line);
      border-radius:var(--radius);
      box-shadow:var(--shadow);
      padding:14px;
    }
    .card h2{
      margin:0 0 10px;
      font-size:1rem;
      letter-spacing:.2px;
    }
    label{
      display:block;
      font-weight:700;
      margin:8px 0 6px;
      font-size:.9rem;
    }
    input,select,button{
      font:inherit;
    }
    input,select{
      width:100%;
      min-height:44px;
      border:1px solid #c9d3e4;
      border-radius:10px;
      padding:9px 11px;
      color:var(--text);
      background:#fff;
      outline:none;
    }
    input:focus,select:focus{
      border-color:var(--accent2);
      box-shadow:0 0 0 3px rgba(47,111,235,.15);
    }
    .row{
      display:grid;
      grid-template-columns:1fr auto;
      gap:8px;
      align-items:end;
    }
    .inline{
      display:flex;
      gap:8px;
      align-items:center;
    }
    .btn{
      min-height:44px;
      border:0;
      border-radius:10px;
      padding:0 14px;
      cursor:pointer;
      font-weight:700;
      color:#fff;
      background:var(--accent2);
      transition:filter .15s ease;
    }
    .btn:hover{filter:brightness(.95)}
    .btn:disabled{cursor:not-allowed;filter:grayscale(.3) opacity(.65)}
    .btn.alt{background:#3f5d7d}
    .btn.good{background:var(--accent)}
    .btn.danger{background:var(--danger)}
    .tiny{
      min-height:34px;
      padding:0 9px;
      border-radius:8px;
      font-size:.85rem;
    }
    .helper{
      color:var(--muted);
      font-size:.83rem;
      margin-top:6px;
    }
    .error{
      color:var(--danger);
      font-size:.83rem;
      margin-top:5px;
      min-height:1em;
    }
    .list{
      list-style:none;
      margin:0;
      padding:0;
      display:grid;
      gap:8px;
      max-height:290px;
      overflow:auto;
    }
    .city{
      display:grid;
      grid-template-columns:1fr auto auto auto;
      gap:6px;
      align-items:center;
      border:1px solid var(--line);
      border-radius:10px;
      padding:8px;
      background:#fdfefe;
    }
    .city span{
      overflow:hidden;
      text-overflow:ellipsis;
      white-space:nowrap;
      padding:0 2px;
      font-weight:600;
    }
    .actions{
      position:sticky;
      bottom:8px;
      z-index:5;
      background:rgba(255,255,255,.88);
      backdrop-filter:blur(7px);
      border:1px solid var(--line);
      border-radius:12px;
      box-shadow:var(--shadow);
      padding:10px;
      display:flex;
      gap:8px;
      flex-wrap:wrap;
      justify-content:space-between;
      align-items:center;
    }
    .meta{
      color:var(--muted);
      font-size:.86rem;
    }
  </style>
</head>
<body>
  <main class="shell">
    <section class="hero">
      <h1>Weather Station Setup</h1>
      <p>Edit network, API, weather unit, city list, and default city. Saving will reboot the device.</p>
    </section>

    <div id="status" class="status"></div>

    <section class="grid">
      <article class="card">
        <h2>Network</h2>
        <label for="ssid">Wi-Fi SSID</label>
        <input id="ssid" autocomplete="off" maxlength="32">
        <div id="ssidErr" class="error"></div>

        <label for="wifiPass">Wi-Fi Password</label>
        <div class="row">
          <input id="wifiPass" type="password" maxlength="63">
          <button id="wifiPassToggle" class="btn alt" type="button" aria-label="Toggle Wi-Fi password">Show</button>
        </div>
        <div id="wifiPassErr" class="error"></div>
      </article>

      <article class="card">
        <h2>API</h2>
        <label for="apiKey">OpenWeather API Key</label>
        <div class="row">
          <input id="apiKey" type="password" maxlength="128">
          <button id="apiKeyToggle" class="btn alt" type="button" aria-label="Toggle API key">Show</button>
        </div>
        <div id="apiKeyErr" class="error"></div>

        <label for="units">Weather Unit</label>
        <select id="units">
          <option value="metric">Metric (C)</option>
          <option value="imperial">Imperial (F)</option>
        </select>
        <div id="unitsErr" class="error"></div>
      </article>

      <article class="card wide">
        <h2>Cities</h2>
        <div class="row">
          <div>
            <label for="newCity">Add City</label>
            <input id="newCity" placeholder="City,Country or City,State,Country" maxlength="64">
          </div>
          <button id="addCity" class="btn good" type="button">Add</button>
        </div>
        <div id="citiesErr" class="error"></div>
        <div class="helper">Use 1 to 20 cities. Reorder with arrows. Duplicates are blocked.</div>
        <div class="helper">Geocode examples: Redmond,US; Paris,FR; London,GB; New York,US; Redmond,WA,US.</div>
        <ul id="cityList" class="list"></ul>
      </article>

      <article class="card">
        <h2>Default City</h2>
        <label for="defaultCity">Startup City</label>
        <select id="defaultCity"></select>
        <div id="defaultCityErr" class="error"></div>
      </article>

      <article class="card">
        <h2>Device</h2>
        <div class="meta" id="deviceMeta">Loading device status...</div>
      </article>
    </section>

    <section class="actions">
      <div class="meta">Changes are saved to SD card at <code>/config/weather_config.json</code></div>
      <button id="saveBtn" class="btn" type="button" disabled>Save &amp; Reboot</button>
    </section>
  </main>

  <script>
  (() => {
    "use strict";

    const MAX_CITIES = 20;
    const state = {
      config: {
        version: 1,
        wifi: { ssid: "", password: "" },
        owm: { api_key: "" },
        weather: { units: "metric" },
        cities: [],
        default_city_index: 0
      },
      busy: false
    };

    const $ = (id) => document.getElementById(id);
    const els = {
      status: $("status"),
      meta: $("deviceMeta"),
      ssid: $("ssid"),
      wifiPass: $("wifiPass"),
      apiKey: $("apiKey"),
      units: $("units"),
      newCity: $("newCity"),
      cityList: $("cityList"),
      defaultCity: $("defaultCity"),
      saveBtn: $("saveBtn"),
      addCity: $("addCity"),
      wifiPassToggle: $("wifiPassToggle"),
      apiKeyToggle: $("apiKeyToggle"),
      err: {
        ssid: $("ssidErr"),
        wifiPass: $("wifiPassErr"),
        apiKey: $("apiKeyErr"),
        units: $("unitsErr"),
        cities: $("citiesErr"),
        defaultCity: $("defaultCityErr")
      }
    };

    function setStatus(type, text) {
      els.status.className = "status show " + type;
      els.status.textContent = text;
    }

    function clearStatus() {
      els.status.className = "status";
      els.status.textContent = "";
    }

    function trim(v) {
      return (v || "").toString().trim();
    }

    function normalizeConfig(raw) {
      const cfg = raw && raw.config ? raw.config : (raw || {});
      const cities = Array.isArray(cfg.cities) ? cfg.cities : [];
      const normCities = [];
      const seen = new Set();
      for (const c of cities) {
        const city = trim(c);
        if (!city) continue;
        const key = city.toLowerCase();
        if (seen.has(key)) continue;
        seen.add(key);
        normCities.push(city);
      }
      const units = (cfg.weather && cfg.weather.units) === "imperial" ? "imperial" : "metric";
      let def = Number(cfg.default_city_index);
      if (!Number.isInteger(def)) def = 0;
      if (def < 0) def = 0;
      if (normCities.length === 0) def = 0;
      if (def >= normCities.length) def = normCities.length - 1;
      if (def < 0) def = 0;

      return {
        version: Number(cfg.version) || 1,
        wifi: {
          ssid: trim(cfg.wifi && cfg.wifi.ssid),
          password: trim(cfg.wifi && cfg.wifi.password)
        },
        owm: {
          api_key: trim(cfg.owm && cfg.owm.api_key)
        },
        weather: { units },
        cities: normCities,
        default_city_index: def
      };
    }

    function setFieldErrors(map) {
      const fields = ["ssid", "wifiPass", "apiKey", "units", "cities", "defaultCity"];
      for (const key of fields) {
        els.err[key].textContent = map[key] || "";
      }
    }

    function validate() {
      const errors = {};
      const cfg = state.config;

      if (!trim(cfg.wifi.ssid)) errors.ssid = "SSID is required.";
      if (!trim(cfg.wifi.password)) errors.wifiPass = "Wi-Fi password is required.";
      if (!trim(cfg.owm.api_key)) errors.apiKey = "API key is required.";
      if (cfg.weather.units !== "metric" && cfg.weather.units !== "imperial") {
        errors.units = "Unit must be metric or imperial.";
      }
      if (!Array.isArray(cfg.cities) || cfg.cities.length < 1) {
        errors.cities = "Add at least one city.";
      } else if (cfg.cities.length > MAX_CITIES) {
        errors.cities = "Maximum is " + MAX_CITIES + " cities.";
      } else {
        for (const c of cfg.cities) {
          if (!trim(c)) {
            errors.cities = "City list contains an empty value.";
            break;
          }
        }
      }
      const d = Number(cfg.default_city_index);
      if (!Number.isInteger(d) || d < 0 || d >= cfg.cities.length) {
        errors.defaultCity = "Select a valid default city.";
      }

      setFieldErrors(errors);
      return { ok: Object.keys(errors).length === 0, errors };
    }

    function updateSaveState() {
      const v = validate();
      els.saveBtn.disabled = state.busy || !v.ok;
      return v;
    }

    function syncModelFromFields() {
      state.config.wifi.ssid = trim(els.ssid.value);
      state.config.wifi.password = trim(els.wifiPass.value);
      state.config.owm.api_key = trim(els.apiKey.value);
      state.config.weather.units = els.units.value === "imperial" ? "imperial" : "metric";
      state.config.default_city_index = Number(els.defaultCity.value || 0);
    }

    function rebuildDefaultSelect() {
      const cur = Number(state.config.default_city_index || 0);
      const frag = document.createDocumentFragment();
      state.config.cities.forEach((city, idx) => {
        const opt = document.createElement("option");
        opt.value = String(idx);
        opt.textContent = city;
        if (idx === cur) opt.selected = true;
        frag.appendChild(opt);
      });
      els.defaultCity.innerHTML = "";
      els.defaultCity.appendChild(frag);
      if (state.config.cities.length === 0) {
        state.config.default_city_index = 0;
      } else if (state.config.default_city_index >= state.config.cities.length) {
        state.config.default_city_index = state.config.cities.length - 1;
      }
      els.defaultCity.value = String(state.config.default_city_index);
    }

    function renderCities() {
      els.cityList.innerHTML = "";
      state.config.cities.forEach((city, idx) => {
        const li = document.createElement("li");
        li.className = "city";
        const label = document.createElement("span");
        label.textContent = city;

        const up = document.createElement("button");
        up.className = "btn alt tiny";
        up.type = "button";
        up.textContent = "Up";
        up.disabled = idx === 0 || state.busy;
        up.onclick = () => {
          const tmp = state.config.cities[idx - 1];
          state.config.cities[idx - 1] = state.config.cities[idx];
          state.config.cities[idx] = tmp;
          if (state.config.default_city_index === idx) state.config.default_city_index = idx - 1;
          else if (state.config.default_city_index === idx - 1) state.config.default_city_index = idx;
          renderCities();
          rebuildDefaultSelect();
          updateSaveState();
        };

        const down = document.createElement("button");
        down.className = "btn alt tiny";
        down.type = "button";
        down.textContent = "Down";
        down.disabled = idx === state.config.cities.length - 1 || state.busy;
        down.onclick = () => {
          const tmp = state.config.cities[idx + 1];
          state.config.cities[idx + 1] = state.config.cities[idx];
          state.config.cities[idx] = tmp;
          if (state.config.default_city_index === idx) state.config.default_city_index = idx + 1;
          else if (state.config.default_city_index === idx + 1) state.config.default_city_index = idx;
          renderCities();
          rebuildDefaultSelect();
          updateSaveState();
        };

        const del = document.createElement("button");
        del.className = "btn danger tiny";
        del.type = "button";
        del.textContent = "Delete";
        del.disabled = state.busy;
        del.onclick = () => {
          state.config.cities.splice(idx, 1);
          if (state.config.default_city_index >= state.config.cities.length) {
            state.config.default_city_index = Math.max(0, state.config.cities.length - 1);
          }
          renderCities();
          rebuildDefaultSelect();
          updateSaveState();
        };

        li.appendChild(label);
        li.appendChild(up);
        li.appendChild(down);
        li.appendChild(del);
        els.cityList.appendChild(li);
      });
      rebuildDefaultSelect();
    }

    function renderForm() {
      const cfg = state.config;
      els.ssid.value = cfg.wifi.ssid;
      els.wifiPass.value = cfg.wifi.password;
      els.apiKey.value = cfg.owm.api_key;
      els.units.value = cfg.weather.units;
      renderCities();
      updateSaveState();
    }

    function addCityFromInput() {
      if (state.busy) return;
      const city = trim(els.newCity.value);
      if (!city) return;
      const key = city.toLowerCase();
      const hasDup = state.config.cities.some(c => c.toLowerCase() === key);
      if (hasDup) {
        setStatus("warn", "City already exists in the list.");
        return;
      }
      if (state.config.cities.length >= MAX_CITIES) {
        setStatus("warn", "Maximum of " + MAX_CITIES + " cities reached.");
        return;
      }
      clearStatus();
      state.config.cities.push(city);
      els.newCity.value = "";
      if (state.config.cities.length === 1) state.config.default_city_index = 0;
      renderCities();
      updateSaveState();
    }

    async function loadStatus() {
      try {
        const r = await fetch("/api/status", { cache: "no-store" });
        if (!r.ok) return;
        const d = await r.json();
        const mode = d.mode ? String(d.mode).toUpperCase() : "UNKNOWN";
        const ip = d.ip || "";
        els.meta.textContent = "Mode: " + mode + (ip ? " | IP: " + ip : "");
      } catch (_) {
      }
    }

    async function loadConfig() {
      setStatus("info", "Loading configuration...");
      try {
        const r = await fetch("/api/config", { cache: "no-store" });
        if (!r.ok) throw new Error("HTTP " + r.status);
        const data = await r.json();
        state.config = normalizeConfig(data);
        renderForm();
        clearStatus();
      } catch (err) {
        setStatus("err", "Could not load config: " + (err && err.message ? err.message : "unknown error"));
      }
    }

    async function saveConfig() {
      syncModelFromFields();
      const v = updateSaveState();
      if (!v.ok || state.busy) return;

      state.busy = true;
      updateSaveState();
      setStatus("info", "Saving configuration...");

      const payload = {
        version: state.config.version || 1,
        wifi: {
          ssid: trim(state.config.wifi.ssid),
          password: trim(state.config.wifi.password)
        },
        owm: {
          api_key: trim(state.config.owm.api_key)
        },
        weather: {
          units: state.config.weather.units === "imperial" ? "imperial" : "metric"
        },
        cities: state.config.cities.slice(0, MAX_CITIES).map(trim),
        default_city_index: Number(state.config.default_city_index || 0)
      };

      try {
        const r = await fetch("/api/config", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify(payload)
        });
        const data = await r.json().catch(() => ({}));
        if (!r.ok || data.ok === false) {
          const msg = data.message || ("Save failed (HTTP " + r.status + ")");
          setStatus("err", msg);
          if (Array.isArray(data.errors) && data.errors.length > 0) {
            const eMap = {};
            for (const e of data.errors) {
              const f = String(e.field || "");
              const m = String(e.message || "Invalid value");
              if (f.startsWith("wifi.ssid")) eMap.ssid = m;
              else if (f.startsWith("wifi.password")) eMap.wifiPass = m;
              else if (f.startsWith("owm.api_key")) eMap.apiKey = m;
              else if (f.startsWith("weather.units")) eMap.units = m;
              else if (f.startsWith("cities")) eMap.cities = m;
              else if (f.startsWith("default_city_index")) eMap.defaultCity = m;
            }
            setFieldErrors(eMap);
          }
          return;
        }
        setStatus("ok", data.message || "Configuration saved. Rebooting...");
      } catch (err) {
        setStatus("err", "Save error: " + (err && err.message ? err.message : "unknown error"));
      } finally {
        state.busy = false;
        updateSaveState();
      }
    }

    function bind() {
      const update = () => {
        syncModelFromFields();
        updateSaveState();
      };
      ["input", "change"].forEach(evt => {
        els.ssid.addEventListener(evt, update);
        els.wifiPass.addEventListener(evt, update);
        els.apiKey.addEventListener(evt, update);
        els.units.addEventListener(evt, update);
        els.defaultCity.addEventListener(evt, update);
      });
      els.newCity.addEventListener("keydown", (e) => {
        if (e.key === "Enter") {
          e.preventDefault();
          addCityFromInput();
        }
      });
      els.addCity.addEventListener("click", addCityFromInput);
      els.saveBtn.addEventListener("click", saveConfig);

      const toggle = (input, btn) => {
        if (input.type === "password") {
          input.type = "text";
          btn.textContent = "Hide";
        } else {
          input.type = "password";
          btn.textContent = "Show";
        }
      };
      els.wifiPassToggle.addEventListener("click", () => toggle(els.wifiPass, els.wifiPassToggle));
      els.apiKeyToggle.addEventListener("click", () => toggle(els.apiKey, els.apiKeyToggle));
    }

    bind();
    loadStatus();
    loadConfig();
  })();
  </script>
</body>
</html>
)HTML";
