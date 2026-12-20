// ============================================================================
// hardware.h - Abstraccion de GPIO, pulsador y entrada DCC
//
// Mapeo derivado de HW/Schematic_DCC_decoder_LEDs_ESP32.png:
//  - Salidas LED: N-MOS low-side (GPIO HIGH = MOSFET conduce = LED ON),
//    con el cruce de pares del esquematico compensado en kChannelPins.
//  - LED indicador rojo en GPIO0, activo a nivel bajo (sink).
//  - Pulsador SW1 en GPIO3, activo a nivel bajo (a GND), pull-up interno.
//  - DCC_IN en GPIO4 (salida del optoacoplador TLP2361, alimentado a 3,3 V).
//  - GPIO20/21 son UART0; se usan como salidas LED -> consola por USB CDC.
// ============================================================================

#pragma once

#include <cstdint>

namespace hardware {

constexpr uint8_t kChannelCount = 8;

// Indice 0 = CN_LED1 ... indice 7 = CN_LED8 (canal logico = conector).
// El esquematico cruza cada par: red LED(par) -> QT(impar) -> CN_LED(impar);
// por eso CN_LED1 = GPIO6, CN_LED2 = GPIO5, etc.
constexpr uint8_t kChannelPins[kChannelCount] = {
    6,   // CN_LED1 (red LED2 -> QT1)
    5,   // CN_LED2 (red LED1 -> QT2)
    8,   // CN_LED3 (red LED4 -> QT3)
    7,   // CN_LED4 (red LED3 -> QT4)
    10,  // CN_LED5 (red LED6 -> QT5)
    9,   // CN_LED6 (red LED5 -> QT6)
    21,  // CN_LED7 (red LED8 -> QT7)
    20,  // CN_LED8 (red LED7 -> QT8)
};

// Nivel de GPIO que enciende el LED (MOSFET low-side activo a nivel alto).
constexpr bool kLedActiveHigh = true;

// Modo WS2812B: tira de 8 LEDs (uno por canal) en GPIO1. GPIO1 esta libre y
// no es un pin de strapping. En modo directo no se configura ni se usa.
constexpr uint8_t kWs2812Pin = 1;
constexpr uint8_t kWs2812LedCount = kChannelCount;

// LED indicador rojo: +5V -> LED -> R4 2k2 -> GPIO0 (se enciende con LOW).
constexpr uint8_t kStatusLedPin = 0;
constexpr bool kStatusLedActiveLow = true;

// Pulsador SW1: GPIO3 -> SW1 -> GND (pulsado = LOW).
constexpr uint8_t kSwitchPin = 3;

// Entrada DCC procedente del optoacoplador U2 (TLP2361).
constexpr uint8_t kDccInputPin = 4;

// Tiempo minimo que debe permanecer pulsado el boton al arrancar.
constexpr uint32_t kConfigButtonDebounceMs = 50;

// Configura todos los GPIO en estado seguro (salidas LED apagadas).
void begin();

// Activa/desactiva una salida de canal (0..7 = CN_LED1..CN_LED8).
void setChannel(uint8_t channel, bool on);

// Activa/desactiva los ocho canales a la vez.
void setAllChannels(bool on);

// Controla el LED indicador rojo (activo a nivel bajo).
void setStatusLed(bool on);

// true si el pulsador de configuracion esta pulsado en este instante.
bool isConfigButtonPressed();

// Muestreo con antirrebote para detectar pulsacion mantenida al arrancar.
// Solo debe usarse durante la inicializacion (bloquea como maximo 50 ms).
bool detectConfigButtonAtBoot();

// Lee el nivel logico de la entrada DCC (1 = reposo/alta, 0 = opto conduciendo).
bool readDccInput();

}  // namespace hardware
