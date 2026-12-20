// ============================================================================
// ilum_config.cpp - Implementacion de valores por defecto, CRC y validacion.
// ============================================================================

#include "ilum_config.h"

#include <cstring>

namespace ilum {

uint32_t crc32(const void* data, size_t length) {
  const uint8_t* bytes = static_cast<const uint8_t*>(data);
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < length; ++i) {
    crc ^= bytes[i];
    for (uint8_t bit = 0; bit < 8; ++bit) {
      const uint32_t mask = static_cast<uint32_t>(-static_cast<int32_t>(crc & 1u));
      crc = (crc >> 1) ^ (0xEDB88320u & mask);
    }
  }
  return ~crc;
}

void updateCrc(ConfigData& cfg) {
  cfg.crc32 = crc32(&cfg, offsetof(ConfigData, crc32));
}

void makeDefaults(ConfigData& cfg) {
  std::memset(&cfg, 0, sizeof(cfg));
  cfg.magic = kConfigMagic;
  cfg.version = kConfigVersion;
  cfg.size = static_cast<uint16_t>(sizeof(ConfigData));
  cfg.linkMode = kLinkModeDcc;
  cfg.ledMode = kLedModeDirect;
  cfg.dccBaseAddress = kDefaultDccBaseAddress;
  cfg.firstChannelId = kDefaultFirstChannelId;
  // rootMac queda a ceros (sin configurar hasta pasar a modo ESP-NOW).

  cfg.sequenceStepCount = 0;
  for (uint8_t i = 0; i < kChannelCount; ++i) {
    cfg.channels[i].blinkPeriodMs = kDefaultBlinkPeriodMs;
    cfg.channels[i].fadeMs = kDefaultFadeMs;
    cfg.channels[i].behavior = kBehaviorSteady;
  }
  // sequenceSteps queda a ceros (acciones OFF) por el memset inicial.
  updateCrc(cfg);
}

bool validate(const ConfigData& cfg, ValidationError* error) {
  ValidationError localError = ValidationError::kNone;

  if (cfg.magic != kConfigMagic) {
    localError = ValidationError::kMagic;
  } else if (cfg.version != kConfigVersion) {
    localError = ValidationError::kVersion;
  } else if (cfg.size != sizeof(ConfigData)) {
    localError = ValidationError::kSize;
  } else if (cfg.crc32 != crc32(&cfg, offsetof(ConfigData, crc32))) {
    localError = ValidationError::kCrc;
  } else if (cfg.linkMode != kLinkModeDcc && cfg.linkMode != kLinkModeEspNow) {
    localError = ValidationError::kLinkMode;
  } else if (cfg.ledMode != kLedModeDirect && cfg.ledMode != kLedModeWs2812) {
    localError = ValidationError::kLedMode;
  }

  if (localError == ValidationError::kNone) {
    for (uint8_t i = 0; i < kChannelCount; ++i) {
      const ChannelConfig& ch = cfg.channels[i];
      const bool blinkOk =
          ch.blinkPeriodMs >= kMinBlinkPeriodMs &&
          ch.blinkPeriodMs <= kMaxBlinkPeriodMs;
      const bool fadeOk = ch.fadeMs <= kMaxFadeMs;
      const bool behaviorOk =
          ch.behavior == kBehaviorSteady || ch.behavior == kBehaviorBlink;
      if (!blinkOk || !fadeOk || !behaviorOk) {
        localError = ValidationError::kChannelField;
        break;
      }
    }
  }

  if (localError == ValidationError::kNone) {
    if (cfg.sequenceStepCount > kMaxSequenceSteps) {
      localError = ValidationError::kSequenceField;
    } else {
      for (uint8_t step = 0; step < cfg.sequenceStepCount; ++step) {
        for (uint8_t ch = 0; ch < kChannelCount; ++ch) {
          const uint8_t action = cfg.sequenceSteps[step].actions[ch];
          if (action > kSeqActionFlashTube) {
            localError = ValidationError::kSequenceField;
            break;
          }
        }
        if (localError != ValidationError::kNone) break;
      }
    }
  }

  if (localError == ValidationError::kNone) {
    if (cfg.linkMode == kLinkModeDcc) {
      if (cfg.dccBaseAddress < kMinDccBaseAddress ||
          cfg.dccBaseAddress > kMaxDccBaseAddress) {
        localError = ValidationError::kDccBase;
      }
    } else {
      // Modo ESP-NOW.
      if (!macIsValidUnicast(cfg.rootMac)) {
        localError = ValidationError::kRootMac;
      } else if (cfg.firstChannelId < kMinFirstChannelId ||
                 cfg.firstChannelId > kMaxFirstChannelId) {
        localError = ValidationError::kFirstChannel;
      }
    }
  }

  if (error != nullptr) *error = localError;
  return localError == ValidationError::kNone;
}

const char* validationErrorName(ValidationError error) {
  switch (error) {
    case ValidationError::kNone:         return "sin error";
    case ValidationError::kMagic:        return "magic incorrecto";
    case ValidationError::kVersion:      return "version no soportada";
    case ValidationError::kSize:         return "tamano incorrecto";
    case ValidationError::kCrc:          return "CRC incorrecto";
    case ValidationError::kLinkMode:     return "modo de enlace invalido";
    case ValidationError::kLedMode:      return "modo de control de LEDs invalido";
    case ValidationError::kDccBase:      return "direccion DCC base fuera de rango";
    case ValidationError::kRootMac:      return "MAC del nodo root invalida";
    case ValidationError::kFirstChannel: return "ID de primer canal fuera de rango";
    case ValidationError::kChannelField: return "parametro de canal fuera de rango";
    case ValidationError::kSequenceField: return "secuencia invalida";
  }
  return "desconocido";
}

bool macIsValidUnicast(const uint8_t mac[6]) {
  bool allZero = true;
  for (uint8_t i = 0; i < 6; ++i) {
    if (mac[i] != 0) allZero = false;
  }
  if (allZero) return false;
  // Bit 0 del primer octeto = 1 => multicast/broadcast.
  if ((mac[0] & 0x01) != 0) return false;
  return true;
}

}  // namespace ilum
