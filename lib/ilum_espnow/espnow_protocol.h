// ============================================================================
// espnow_protocol.h - Protocolo ESP-NOW malla en estrella: root <-> nodo hijo
//
// Version 2. Trama binaria de 12 bytes, little-endian (ESP32):
//
//   offset  tam  campo
//   0       2    magic = 0x49, 0x4C ("IL")
//   2       1    version = 2
//   3       1    type:
//                  0x01 SET_CHANNEL (root -> hijos): controlar un canal global
//                  0x02 ANNOUNCE    (hijo -> root): registro en la malla y
//                                   numeracion del nodo hijo (al arrancar, al
//                                   cambiar configuracion y tras GET_INFO)
//                  0x03 GET_INFO    (root -> hijos): pedir ANNOUNCE inmediato
//                  0x04 HEARTBEAT   (hijo -> root): latido periodico de estado
//                                   vivo (incluye la numeracion del nodo)
//                  0x05 SET_BRIGHTNESS (root -> hijos): brillo 0..100 de un
//                                   canal global
//                  0x06 SEQ_CONTROL (root -> hijos): control de la secuencia
//                                   (parar / iniciar / saltar a paso)
//   4       2    sequence (contador del emisor, solo diagnostico)
//   6       4    data[4] (segun type):
//                  SET_CHANNEL: data[0..1] = ID global del canal (u16 LE)
//                               data[2]    = accion 0=OFF, 1=ON, 2=BLINK
//                               data[3]    = override de fader (codigo)
//                  SET_BRIGHTNESS: data[0..1] = ID global del canal (u16 LE)
//                               data[2]    = brillo 0..100 (%)
//                               data[3]    = override de fader (codigo)
//                  SEQ_CONTROL: data[0]    = op 0=STOP, 1=START, 2=JUMP
//                               data[1]    = paso 0..9 (para JUMP)
//                               data[2..3] = 0
//                  ANNOUNCE:    data[0..1] = firstChannelId (u16 LE)
//                  HEARTBEAT:   data[2]    = channelCount (8)
//                               data[3]    = reservado (0)
//                  GET_INFO:    data[0..3] = 0
//   10      2    crc16 (CRC-16/CCITT-FALSE sobre los 10 bytes anteriores)
//
// Codigo de override de fader (data[3] en SET_CHANNEL / SET_BRIGHTNESS):
//   0 = usar fader configurado del canal; 1..254 = code*100 ms;
//   255 = instantaneo (0 ms).
//
// Malla en estrella: el root distribuye los comandos a todos los nodos hijos.
// Cada nodo hijo conoce la MAC del root (rootMac), se registra al arrancar y
// mantiene su estado vivo con HEARTBEAT. Controla 8 canales con IDs globales
// firstChannelId .. firstChannelId+7; los SET_CHANNEL de otros IDs se ignoran.
// El hijo solo acepta tramas cuya MAC origen sea la del root configurado.
// Canal de radio fijo: ilum::kRadioChannel (1).
// ============================================================================

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#include <ilum_config.h>

namespace espnow_proto {

constexpr uint8_t kMagic0 = 0x49;  // 'I'
constexpr uint8_t kMagic1 = 0x4C;  // 'L'
constexpr uint8_t kVersion = 2;

constexpr uint8_t kTypeSetChannel = 0x01;   // root -> hijos
constexpr uint8_t kTypeAnnounce = 0x02;     // hijo -> root (registro/numeracion)
constexpr uint8_t kTypeGetInfo = 0x03;      // root -> hijos
constexpr uint8_t kTypeHeartbeat = 0x04;    // hijo -> root (estado vivo)
constexpr uint8_t kTypeSetBrightness = 0x05;  // root -> hijos (brillo 0..100)
constexpr uint8_t kTypeSeqControl = 0x06;   // root -> hijos (secuencia)

enum SeqOp : uint8_t {
  kSeqOpStop = 0,
  kSeqOpStart = 1,
  kSeqOpJump = 2,
};

// Acciones del protocolo; sus valores coinciden con lighting::Command.
enum Action : uint8_t {
  kActionOff = 0,
  kActionOn = 1,
  kActionBlink = 2,
};

constexpr uint8_t kDataLength = 4;

struct __attribute__((packed)) Message {
  uint8_t magic0;
  uint8_t magic1;
  uint8_t version;
  uint8_t type;
  uint16_t sequence;
  uint8_t data[kDataLength];
  uint16_t crc16;
};

static_assert(sizeof(Message) == 12, "Tamano de trama ESP-NOW inesperado");

enum class DecodeStatus : uint8_t {
  kOk = 0,
  kBadSize,
  kBadMagic,
  kBadVersion,
  kBadType,
  kBadPayload,
  kBadCrc,
};

// CRC-16/CCITT-FALSE: polinomio 0x1021, valor inicial 0xFFFF, sin reflexion.
inline uint16_t crc16Ccitt(const uint8_t* data, size_t length) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < length; ++i) {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (uint8_t bit = 0; bit < 8; ++bit) {
      if ((crc & 0x8000u) != 0) {
        crc = static_cast<uint16_t>((crc << 1) ^ 0x1021u);
      } else {
        crc = static_cast<uint16_t>(crc << 1);
      }
    }
  }
  return crc;
}

inline uint16_t computeCrc(const Message& msg) {
  return crc16Ccitt(reinterpret_cast<const uint8_t*>(&msg),
                    offsetof(Message, crc16));
}

inline void finalize(Message& msg) { msg.crc16 = computeCrc(msg); }

inline void initMessage(Message& msg, uint8_t type, uint16_t sequence) {
  msg.magic0 = kMagic0;
  msg.magic1 = kMagic1;
  msg.version = kVersion;
  msg.type = type;
  msg.sequence = sequence;
  std::memset(msg.data, 0, sizeof(msg.data));
}

inline void buildSetChannel(Message& msg, uint16_t channelId, Action action,
                            uint16_t sequence, uint8_t fadeCode = 0) {
  initMessage(msg, kTypeSetChannel, sequence);
  msg.data[0] = static_cast<uint8_t>(channelId & 0xFF);
  msg.data[1] = static_cast<uint8_t>((channelId >> 8) & 0xFF);
  msg.data[2] = static_cast<uint8_t>(action);
  msg.data[3] = fadeCode;
  finalize(msg);
}

inline void buildSetBrightness(Message& msg, uint16_t channelId,
                               uint8_t brightnessPercent, uint8_t fadeCode,
                               uint16_t sequence) {
  initMessage(msg, kTypeSetBrightness, sequence);
  msg.data[0] = static_cast<uint8_t>(channelId & 0xFF);
  msg.data[1] = static_cast<uint8_t>((channelId >> 8) & 0xFF);
  msg.data[2] = brightnessPercent;
  msg.data[3] = fadeCode;
  finalize(msg);
}

inline void buildSequenceControl(Message& msg, uint8_t op, uint8_t step,
                                 uint16_t sequence) {
  initMessage(msg, kTypeSeqControl, sequence);
  msg.data[0] = op;
  msg.data[1] = step;
  finalize(msg);
}

inline void buildAnnounce(Message& msg, uint16_t firstChannelId,
                          uint8_t channelCount, uint16_t sequence) {
  initMessage(msg, kTypeAnnounce, sequence);
  msg.data[0] = static_cast<uint8_t>(firstChannelId & 0xFF);
  msg.data[1] = static_cast<uint8_t>((firstChannelId >> 8) & 0xFF);
  msg.data[2] = channelCount;
  finalize(msg);
}

inline void buildGetInfo(Message& msg, uint16_t sequence) {
  initMessage(msg, kTypeGetInfo, sequence);
  finalize(msg);
}

inline void buildHeartbeat(Message& msg, uint16_t firstChannelId,
                           uint8_t channelCount, uint16_t sequence) {
  initMessage(msg, kTypeHeartbeat, sequence);
  msg.data[0] = static_cast<uint8_t>(firstChannelId & 0xFF);
  msg.data[1] = static_cast<uint8_t>((firstChannelId >> 8) & 0xFF);
  msg.data[2] = channelCount;
  finalize(msg);
}

// --- Acceso al payload (valido tras decode() con kOk) -----------------------

inline uint16_t channelIdFromData(const Message& msg) {
  return static_cast<uint16_t>(msg.data[0]) |
         static_cast<uint16_t>(static_cast<uint16_t>(msg.data[1]) << 8);
}

inline uint8_t actionFromData(const Message& msg) { return msg.data[2]; }

inline uint8_t countFromData(const Message& msg) { return msg.data[2]; }

inline uint8_t brightnessFromData(const Message& msg) { return msg.data[2]; }

inline uint8_t fadeCodeFromData(const Message& msg) { return msg.data[3]; }

inline uint8_t seqOpFromData(const Message& msg) { return msg.data[0]; }

inline uint8_t seqStepFromData(const Message& msg) { return msg.data[1]; }

// Decodifica y valida cabecera, CRC y payload segun el tipo.
inline DecodeStatus decode(const uint8_t* data, size_t length, Message& out) {
  if (data == nullptr || length != sizeof(Message)) {
    return DecodeStatus::kBadSize;
  }
  std::memcpy(&out, data, sizeof(Message));
  if (out.magic0 != kMagic0 || out.magic1 != kMagic1) {
    return DecodeStatus::kBadMagic;
  }
  if (out.version != kVersion) return DecodeStatus::kBadVersion;
  if (out.type != kTypeSetChannel && out.type != kTypeAnnounce &&
      out.type != kTypeGetInfo && out.type != kTypeHeartbeat &&
      out.type != kTypeSetBrightness && out.type != kTypeSeqControl) {
    return DecodeStatus::kBadType;
  }
  if (out.crc16 != computeCrc(out)) return DecodeStatus::kBadCrc;

  if (out.type == kTypeSetChannel) {
    // Un ID de canal puede llegar hasta 65535 (firstChannelId max + 7).
    if (channelIdFromData(out) < ilum::kMinFirstChannelId) {
      return DecodeStatus::kBadPayload;
    }
    if (actionFromData(out) > kActionBlink) {
      return DecodeStatus::kBadPayload;
    }
  } else if (out.type == kTypeSetBrightness) {
    if (channelIdFromData(out) < ilum::kMinFirstChannelId) {
      return DecodeStatus::kBadPayload;
    }
    if (brightnessFromData(out) > 100) {
      return DecodeStatus::kBadPayload;
    }
  } else if (out.type == kTypeSeqControl) {
    const uint8_t op = seqOpFromData(out);
    if (op > kSeqOpJump) return DecodeStatus::kBadPayload;
    if (op == kSeqOpJump && seqStepFromData(out) >= ilum::kMaxSequenceSteps) {
      return DecodeStatus::kBadPayload;
    }
  } else if (out.type == kTypeAnnounce || out.type == kTypeHeartbeat) {
    if (channelIdFromData(out) < ilum::kMinFirstChannelId ||
        channelIdFromData(out) > ilum::kMaxFirstChannelId) {
      return DecodeStatus::kBadPayload;
    }
    const uint8_t count = countFromData(out);
    if (count == 0 || count > ilum::kChannelCount) {
      return DecodeStatus::kBadPayload;
    }
  }
  return DecodeStatus::kOk;
}

inline const char* decodeStatusName(DecodeStatus status) {
  switch (status) {
    case DecodeStatus::kOk:         return "ok";
    case DecodeStatus::kBadSize:    return "tamano incorrecto";
    case DecodeStatus::kBadMagic:   return "magic incorrecto";
    case DecodeStatus::kBadVersion: return "version no soportada";
    case DecodeStatus::kBadType:    return "tipo desconocido";
    case DecodeStatus::kBadPayload: return "payload invalido";
    case DecodeStatus::kBadCrc:     return "CRC incorrecto";
  }
  return "desconocido";
}

// true si la MAC es la del nodo root configurado en modo ESP-NOW.
// (El nodo hijo solo obedece al root; el root es el unico emisor autorizado.)
inline bool isAuthorizedRoot(const ilum::ConfigData& cfg,
                             const uint8_t mac[6]) {
  if (cfg.linkMode != ilum::kLinkModeEspNow || mac == nullptr) return false;
  return std::memcmp(cfg.rootMac, mac, 6) == 0;
}

}  // namespace espnow_proto
