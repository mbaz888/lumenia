// ============================================================================
// ilum_config.h - Modelo de configuracion persistente (logica pura, sin Arduino)
//
// Version 3: los modos de control DCC y ESP-NOW son EXCLUYENTES.
//   - Modo DCC: se configura solo la direccion DCC base; los 8 canales usan
//     las direcciones base .. base+7.
//   - Modo ESP-NOW: se configura la MAC del nodo root y el ID del primer canal
//     que controla este nodo (IDs globales first .. first+7). Todos los canales
//     del nodo root estan permitidos.
// Ademas se selecciona el modo de control de LEDs (ledMode):
//   - Directo: 8 salidas GPIO (MOSFET) CN_LED1..CN_LED8.
//   - WS2812B: tira de 8 LEDs en GPIO1 (un LED por canal, blanco fijo).
//
// Este modulo no depende del framework Arduino ni de NVS, de modo que puede
// compilarse y probarse en host (entorno PlatformIO "native").
// La persistencia en NVS esta en src/config_manager.*.
// ============================================================================

#pragma once

#include <cstddef>
#include <cstdint>

namespace ilum {

constexpr uint8_t kChannelCount = 8;          // 8 canales (CN_LED1..CN_LED8)

// Canal de radio WiFi/ESP-NOW fijo (2.4 GHz). El nodo root y los nodos deben
// transmitir en este mismo canal.
constexpr uint8_t kRadioChannel = 1;

// Rango de direcciones DCC de accesorio (NMRA S9.2.1).
constexpr uint16_t kMinDccAddress = 1;
constexpr uint16_t kMaxDccAddress = 2044;

// Direccion base en modo DCC: canal i (0..7) = base + i, base+7 <= 2044.
constexpr uint16_t kDefaultDccBaseAddress = 1;
constexpr uint16_t kMinDccBaseAddress = kMinDccAddress;
constexpr uint16_t kMaxDccBaseAddress =
    static_cast<uint16_t>(kMaxDccAddress - (kChannelCount - 1));  // 2037

// ID global del primer canal controlado por este nodo en modo ESP-NOW:
// los canales 1..8 locales usan IDs first .. first+7 (uint16_t).
constexpr uint16_t kDefaultFirstChannelId = 1;
constexpr uint16_t kMinFirstChannelId = 1;
constexpr uint16_t kMaxFirstChannelId =
    static_cast<uint16_t>(65535u - (kChannelCount - 1));  // 65528

// Parametros de parpadeo por canal (periodo completo ON+OFF).
constexpr uint16_t kDefaultBlinkPeriodMs = 1000;
constexpr uint16_t kMinBlinkPeriodMs = 100;
constexpr uint16_t kMaxBlinkPeriodMs = 60000;

constexpr uint32_t kConfigMagic = 0x494C554D;  // "ILUM"
constexpr uint16_t kConfigVersion = 3;

// Modo de control de iluminacion (excluyente).
enum LinkMode : uint8_t {
  kLinkModeDcc = 0,     // Ordenes por DCC (direccion base .. base+7)
  kLinkModeEspNow = 1,  // Ordenes ESP-NOW desde el nodo root
};

// Modo de control de los LEDs de salida.
enum LedControlMode : uint8_t {
  kLedModeDirect = 0,   // 8 salidas GPIO directas (MOSFET, CN_LED1..8)
  kLedModeWs2812 = 1,   // Tira WS2812B de 8 LEDs en GPIO1 (blanco fijo)
};

// Comportamiento configurado de un canal cuando esta encendido.
enum ChannelBehavior : uint8_t {
  kBehaviorSteady = 0,  // Encendido fijo
  kBehaviorBlink = 1,   // Parpadeo
};

struct ChannelConfig {
  uint16_t blinkPeriodMs;   // periodo completo de parpadeo
  uint8_t behavior;         // ChannelBehavior
  uint8_t reserved;         // reservado (debe ser 0)
};

// Estructura serializada tal cual en NVS. El campo crc32 cubre todos los
// bytes anteriores (offsetof(ConfigData, crc32)).
struct ConfigData {
  uint32_t magic;           // kConfigMagic
  uint16_t version;         // kConfigVersion
  uint16_t size;            // sizeof(ConfigData)
  uint8_t linkMode;         // LinkMode (DCC / ESP-NOW)
  uint8_t ledMode;          // LedControlMode (directo / WS2812B)
  uint16_t dccBaseAddress;  // modo DCC: direccion del canal 1 (base..base+7)
  uint16_t firstChannelId;  // modo ESP-NOW: ID global del canal 1 (first..+7)
  uint8_t rootMac[6];       // modo ESP-NOW: MAC del nodo root
  ChannelConfig channels[kChannelCount];
  uint32_t crc32;           // CRC-32 de todos los bytes anteriores
};

static_assert(sizeof(ChannelConfig) == 4, "ChannelConfig inesperado");
static_assert(sizeof(ConfigData) == 56, "ConfigData inesperado");
static_assert(offsetof(ConfigData, crc32) == sizeof(ConfigData) - sizeof(uint32_t),
              "crc32 debe ser el ultimo campo");

enum class ValidationError : uint8_t {
  kNone = 0,
  kMagic,
  kVersion,
  kSize,
  kCrc,
  kLinkMode,
  kLedMode,
  kDccBase,
  kRootMac,
  kFirstChannel,
  kChannelField,
};

// CRC-32 estandar (polinomio 0xEDB88320, igual que zlib/PNG).
uint32_t crc32(const void* data, size_t length);

// Recalcula cfg.crc32 sobre todos los campos anteriores.
void updateCrc(ConfigData& cfg);

// Rellena cfg con los valores de fabrica (incluido el CRC):
// modo DCC, LEDs directos, base 1, parpadeo 1000 ms, comportamiento fijo.
void makeDefaults(ConfigData& cfg);

// Valida integridad (magic/version/size/CRC) y rangos de los campos activos
// segun el modo de enlace.
bool validate(const ConfigData& cfg, ValidationError* error = nullptr);

// Nombre legible de un ValidationError (para diagnosticos).
const char* validationErrorName(ValidationError error);

// Devuelve true si la MAC es unicast (no todo ceros ni multicast/broadcast).
bool macIsValidUnicast(const uint8_t mac[6]);

}  // namespace ilum
