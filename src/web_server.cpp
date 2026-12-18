// ============================================================================
// web_server.cpp - Implementacion del AP y la API web de configuracion.
// ============================================================================

#include "web_server.h"

#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_system.h>
#include <esp_wifi.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "config_manager.h"
#include "dcc_manager.h"
#include "diagnostics.h"
#include "espnow_manager.h"
#include "web_ui.h"

namespace web_server {

namespace {

constexpr uint32_t kRebootDelayMs = 250;

WebServer g_server(80);
lighting::LightingManager* g_lighting = nullptr;
bool g_rebootRequested = false;
uint32_t g_rebootRequestMs = 0;

// --- Utilidades de respuesta -------------------------------------------------

void appendEscapedString(String& out, const char* text) {
  out += '"';
  if (text != nullptr) {
    for (const char* p = text; *p != '\0'; ++p) {
      const unsigned char c = static_cast<unsigned char>(*p);
      if (c == '"' || c == '\\') {
        out += '\\';
        out += static_cast<char>(c);
      } else if (c == '\n') {
        out += "\\n";
      } else if (c == '\r') {
        out += "\\r";
      } else if (c == '\t') {
        out += "\\t";
      } else if (c < 0x20) {
        char buf[8];
        std::snprintf(buf, sizeof(buf), "\\u%04X", c);
        out += buf;
      } else {
        out += static_cast<char>(c);
      }
    }
  }
  out += '"';
}

void appendFormat(String& out, const char* format, ...)
    __attribute__((format(printf, 2, 3)));

void appendFormat(String& out, const char* format, ...) {
  char buf[128];
  va_list args;
  va_start(args, format);
  std::vsnprintf(buf, sizeof(buf), format, args);
  va_end(args);
  out += buf;
}

void sendJsonError(int code, const char* error) {
  String body = F("{\"ok\":false,\"error\":");
  appendEscapedString(body, error);
  body += '}';
  g_server.send(code, "application/json; charset=utf-8", body);
}

String buildStatusJson(uint32_t nowMs) {
  const ilum::ConfigData& cfg = config_manager::data();
  const diagnostics::Stats& st = diagnostics::stats();

  String out;
  out.reserve(2048);

  appendFormat(out,
               "{\"ok\":true,\"mode\":\"CONFIG\",\"uptimeMs\":%lu,"
               "\"heap\":%u,\"minHeap\":%u,\"loopMaxUs\":%lu,"
               "\"loopIterations\":%lu,\"config\":{\"dirty\":%s,"
               "\"linkMode\":%u,\"dccBaseAddress\":%u,"
               "\"firstChannelId\":%u,\"rootMac\":",
               static_cast<unsigned long>(nowMs),
               static_cast<unsigned>(ESP.getFreeHeap()),
               static_cast<unsigned>(ESP.getMinFreeHeap()),
               static_cast<unsigned long>(st.loopMaxUs),
               static_cast<unsigned long>(st.loopIterations),
               config_manager::isDirty() ? "true" : "false", cfg.linkMode,
               static_cast<unsigned>(cfg.dccBaseAddress),
               static_cast<unsigned>(cfg.firstChannelId));

  bool rootMacSet = false;
  for (uint8_t i = 0; i < 6; ++i) {
    if (cfg.rootMac[i] != 0) rootMacSet = true;
  }
  if (rootMacSet) {
    appendFormat(out, "\"%02X:%02X:%02X:%02X:%02X:%02X\"", cfg.rootMac[0],
                 cfg.rootMac[1], cfg.rootMac[2], cfg.rootMac[3], cfg.rootMac[4],
                 cfg.rootMac[5]);
  } else {
    out += "\"\"";
  }

  out += ",\"channels\":[";
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    if (i > 0) out += ',';
    appendFormat(out, "{\"behavior\":%u,\"period\":%u}",
                 static_cast<unsigned>(cfg.channels[i].behavior),
                 static_cast<unsigned>(cfg.channels[i].blinkPeriodMs));
  }

  out += "]},\"lighting\":[";
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    if (i > 0) out += ',';
    const bool on = (g_lighting != nullptr) && g_lighting->outputOn(i);
    const lighting::Command cmd =
        (g_lighting != nullptr) ? g_lighting->command(i) : lighting::Command::kOff;
    const lighting::Source src =
        (g_lighting != nullptr) ? g_lighting->source(i) : lighting::Source::kNone;
    appendFormat(out, "{\"on\":%s,\"cmd\":\"%s\",\"src\":\"%s\"}",
                 on ? "true" : "false", lighting::commandName(cmd),
                 lighting::sourceName(src));
  }

  out += "],\"dcc\":{";
  appendFormat(out, "\"enabled\":%s,\"signal\":%s,\"packets\":%lu,\"errors\":%lu},",
               dcc_manager::isEnabled() ? "true" : "false",
               dcc_manager::isSignalPresent() ? "true" : "false",
               static_cast<unsigned long>(st.dccPackets),
               static_cast<unsigned long>(st.dccErrors));

  out += "\"espnow\":{";
  appendFormat(out,
               "\"enabled\":%s,\"activity\":%s,\"received\":%lu,"
               "\"rejected\":%lu,\"unauthorized\":%lu,\"announces\":%lu,"
               "\"heartbeats\":%lu},",
               espnow_manager::isEnabled() ? "true" : "false",
               espnow_manager::isActivityPresent() ? "true" : "false",
               static_cast<unsigned long>(st.espnowReceived),
               static_cast<unsigned long>(st.espnowRejected),
               static_cast<unsigned long>(st.espnowUnauthorized),
               static_cast<unsigned long>(st.espnowAnnounces),
               static_cast<unsigned long>(st.espnowHeartbeats));

  appendFormat(out,
               "\"stats\":{\"configLoadErrors\":%lu,\"configSaves\":%lu},"
               "\"events\":[",
               static_cast<unsigned long>(st.configLoadErrors),
               static_cast<unsigned long>(st.configSaves));

  const size_t eventCount = diagnostics::storedEvents();
  for (size_t i = 0; i < eventCount; ++i) {
    const diagnostics::Event* e = diagnostics::eventAt(i);
    if (e == nullptr) continue;
    if (i > 0) out += ',';
    appendFormat(out, "{\"t\":%lu,\"l\":\"%c\",\"m\":",
                 static_cast<unsigned long>(e->timeMs),
                 diagnostics::levelLetter(e->level));
    appendEscapedString(out, e->message);
    out += '}';
  }
  out += "]}";
  return out;
}

void sendStatus() {
  const String body = buildStatusJson(millis());
  g_server.send(200, "application/json; charset=utf-8", body);
}

// --- Validacion de parametros ------------------------------------------------

bool parseLongStrict(const String& text, long minValue, long maxValue,
                     long& out) {
  if (text.length() == 0) return false;
  const char* begin = text.c_str();
  char* end = nullptr;
  const long value = std::strtol(begin, &end, 10);
  if (end == begin || *end != '\0') return false;
  if (value < minValue || value > maxValue) return false;
  out = value;
  return true;
}

int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Acepta "AA:BB:CC:DD:EE:FF" o con guiones.
bool parseMacAddress(const String& text, uint8_t out[6]) {
  if (text.length() != 17) return false;
  const char* p = text.c_str();
  for (uint8_t i = 0; i < 6; ++i) {
    if (i > 0) {
      if (p[0] != ':' && p[0] != '-') return false;
      ++p;
    }
    const int hi = hexDigit(p[0]);
    const int lo = hexDigit(p[1]);
    if (hi < 0 || lo < 0) return false;
    out[i] = static_cast<uint8_t>((hi << 4) | lo);
    p += 2;
  }
  return true;
}

// --- Aplicacion en caliente de la configuracion ------------------------------

void applyConfigToModules() {
  const ilum::ConfigData& cfg = config_manager::data();
  dcc_manager::applyConfig(cfg);
  espnow_manager::applyConfig(cfg);
  if (g_lighting != nullptr) g_lighting->applyConfig(cfg);
}

// --- Manejadores HTTP --------------------------------------------------------

void handleRoot() {
  g_server.send_P(200, "text/html; charset=utf-8", kWebUiHtml);
}

void handleStatus() { sendStatus(); }

void handleTest() {
  long channel = 0;
  if (!parseLongStrict(g_server.arg("ch"), 1, ilum::kChannelCount, channel)) {
    sendJsonError(400, "canal invalido");
    return;
  }
  const String state = g_server.arg("state");
  lighting::Command command = lighting::Command::kOff;
  if (state == "on") {
    command = lighting::Command::kOn;
  } else if (state == "off") {
    command = lighting::Command::kOff;
  } else if (state == "blink") {
    command = lighting::Command::kBlink;
  } else {
    sendJsonError(400, "estado invalido");
    return;
  }
  if (g_lighting == nullptr) {
    sendJsonError(500, "iluminacion no disponible");
    return;
  }
  g_lighting->setCommand(static_cast<uint8_t>(channel - 1), command,
                         lighting::Source::kWeb, millis());
  g_server.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
}

void handleSaveConfig() {
  ilum::ConfigData candidate = config_manager::mutableData();
  long value = 0;

  // Modo de enlace excluyente: 0 = DCC, 1 = ESP-NOW (nodo root).
  if (!parseLongStrict(g_server.arg("mode"), 0, 1, value)) {
    sendJsonError(400, "modo de enlace invalido");
    return;
  }
  candidate.linkMode = static_cast<uint8_t>(value);

  // Direccion DCC base (obligatoria en modo DCC; opcional/validada si se envia).
  {
    const String baseText = g_server.arg("base");
    const bool required = candidate.linkMode == ilum::kLinkModeDcc;
    if (required || baseText.length() > 0) {
      if (!parseLongStrict(baseText, ilum::kMinDccBaseAddress,
                           ilum::kMaxDccBaseAddress, value)) {
        sendJsonError(400, "direccion DCC base invalida (1..2037)");
        return;
      }
      candidate.dccBaseAddress = static_cast<uint16_t>(value);
    }
  }

  // ID del primer canal (obligatorio en modo ESP-NOW).
  {
    const String firstText = g_server.arg("firstchan");
    const bool required = candidate.linkMode == ilum::kLinkModeEspNow;
    if (required || firstText.length() > 0) {
      if (!parseLongStrict(firstText, ilum::kMinFirstChannelId,
                           ilum::kMaxFirstChannelId, value)) {
        sendJsonError(400, "ID de primer canal invalido");
        return;
      }
      candidate.firstChannelId = static_cast<uint16_t>(value);
    }
  }

  // MAC del nodo root (obligatoria en modo ESP-NOW).
  {
    const String macText = g_server.arg("rootmac");
    if (macText.length() == 0) {
      if (candidate.linkMode == ilum::kLinkModeEspNow) {
        sendJsonError(400, "MAC del nodo root obligatoria en modo ESP-NOW");
        return;
      }
      std::memset(candidate.rootMac, 0, sizeof(candidate.rootMac));
    } else {
      uint8_t parsedMac[6];
      if (!parseMacAddress(macText, parsedMac)) {
        sendJsonError(400, "MAC del nodo root invalida");
        return;
      }
      std::memcpy(candidate.rootMac, parsedMac, 6);
    }
  }

  // Behavior y periodo de parpadeo por canal (independientes del modo).
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    char name[12];
    std::snprintf(name, sizeof(name), "beh%u", i);
    if (!parseLongStrict(g_server.arg(name), 0, 1, value)) {
      sendJsonError(400, "comportamiento invalido");
      return;
    }
    candidate.channels[i].behavior = static_cast<uint8_t>(value);

    std::snprintf(name, sizeof(name), "per%u", i);
    if (!parseLongStrict(g_server.arg(name), ilum::kMinBlinkPeriodMs,
                         ilum::kMaxBlinkPeriodMs, value)) {
      sendJsonError(400, "periodo de parpadeo invalido");
      return;
    }
    candidate.channels[i].blinkPeriodMs = static_cast<uint16_t>(value);
  }

  ilum::updateCrc(candidate);
  ilum::ValidationError error = ilum::ValidationError::kNone;
  if (!ilum::validate(candidate, &error)) {
    sendJsonError(400, ilum::validationErrorName(error));
    return;
  }

  config_manager::mutableData() = candidate;
  const bool changed = config_manager::isDirty();
  if (!config_manager::save()) {
    sendJsonError(500, "no se pudo guardar en NVS");
    return;
  }
  if (changed) diagnostics::stats().configSaves++;
  applyConfigToModules();
  diagnostics::logf(diagnostics::Level::kInfo,
                    "[WEB] Config guardada (modo=%s)",
                    (candidate.linkMode == ilum::kLinkModeDcc) ? "DCC"
                                                               : "ESP-NOW");
  sendStatus();
}

void handleReset() {
  config_manager::restoreDefaults();
  const bool changed = config_manager::isDirty();
  if (!config_manager::save()) {
    sendJsonError(500, "no se pudo guardar en NVS");
    return;
  }
  if (changed) diagnostics::stats().configSaves++;
  applyConfigToModules();
  diagnostics::log(diagnostics::Level::kInfo,
                   "[WEB] Valores predeterminados restaurados");
  sendStatus();
}

void handleReboot() {
  g_rebootRequested = true;
  g_rebootRequestMs = millis();
  g_server.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
}

void handleNotFound() { sendJsonError(404, "no encontrado"); }

void configureRoutes() {
  g_server.on("/", HTTP_GET, handleRoot);
  g_server.on("/api/status", HTTP_GET, handleStatus);
  g_server.on("/api/test", HTTP_POST, handleTest);
  g_server.on("/api/config", HTTP_POST, handleSaveConfig);
  g_server.on("/api/reset", HTTP_POST, handleReset);
  g_server.on("/api/reboot", HTTP_POST, handleReboot);
  g_server.onNotFound(handleNotFound);
}

}  // namespace

void begin(const ilum::ConfigData& cfg, lighting::LightingManager& lighting,
           uint32_t nowMs) {
  (void)cfg;
  (void)nowMs;
  g_lighting = &lighting;
  g_rebootRequested = false;
  g_rebootRequestMs = 0;

  const uint64_t mac = ESP.getEfuseMac();
  char ssid[20];
  std::snprintf(ssid, sizeof(ssid), "%s%04X", kApSsidPrefix,
                static_cast<unsigned>(mac & 0xFFFF));

  // AP_STA: AP para la web y STA para coexistir con ESP-NOW en el mismo canal.
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP_STA);
  const IPAddress ip(192, 168, 4, 1);
  WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0));
  const bool apOk = WiFi.softAP(ssid, kApPassword, ilum::kRadioChannel);
  esp_wifi_set_channel(ilum::kRadioChannel, WIFI_SECOND_CHAN_NONE);

  if (apOk) {
    diagnostics::logf(diagnostics::Level::kInfo,
                      "[WEB] AP %s canal %u IP 192.168.4.1", ssid,
                      static_cast<unsigned>(ilum::kRadioChannel));
  } else {
    diagnostics::log(diagnostics::Level::kError,
                     "[WEB] No se pudo iniciar el punto de acceso WiFi");
  }

  configureRoutes();
  g_server.begin();
  diagnostics::log(diagnostics::Level::kInfo,
                   "[WEB] Servidor web iniciado (modo configuracion)");
}

void update(uint32_t nowMs) {
  g_server.handleClient();
  if (g_rebootRequested && (nowMs - g_rebootRequestMs) >= kRebootDelayMs) {
    diagnostics::log(diagnostics::Level::kInfo,
                     "[WEB] Reinicio solicitado desde la web");
    ESP.restart();
  }
}

}  // namespace web_server
