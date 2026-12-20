// ============================================================================
// hardware.h - Abstraccion de GPIO, pulsador y entrada DCC
//
// Asignacion disenada para evitar los pines de strapping (GPIO2, GPIO8, GPIO9)
// en las salidas de los 8 canales (compatibles con MOSFET low-side o ULN2803):
//  - Canales CN_LED1..8 en GPIO0,1,5,6,7,10,20,21 (ninguno es strapping;
//    GPIO HIGH = LED ON en MOSFET low-side y en ULN2803 open-collector).
//  - LED indicador rojo en GPIO8, activo a nivel bajo. GPIO8 es strapping:
//    requiere pull-up externo 10k a 3V3 (el propio LED a +5V tambien tira alto)
//    para garantizar GPIO8=1 en reset.
//  - Tira WS2812B en GPIO2. GPIO2 es strapping: requiere pull-up externo 10k
//    a 3V3 (en modo directo el pin queda sin configurar y el pull-up lo
//    mantiene alto).
//  - Pulsador SW1 en GPIO3, activo a nivel bajo (a GND), pull-up interno.
//  - DCC_IN en GPIO4 (salida del optoacoplador TLP2361, alimentado a 3,3 V).
//  - GPIO9 reservado para el boton BOOT de la placa (no se usa en firmware).
//  - GPIO20/21 son UART0; se usan como salidas LED -> consola por USB CDC
//    (el log del ROM por GPIO21 puede dar un parpadeo breve en CN_LED8).
//  - GPIO10 solo es strapping de seleccion JTAG si se graba
//    EFUSE_STRAP_JTAG_SEL; con la configuracion por defecto es GPIO normal.
// ============================================================================

#pragma once

#include <cstdint>

namespace hardware {

constexpr uint8_t kChannelCount = 8;

// Indice 0 = CN_LED1 ... indice 7 = CN_LED8 (canal logico = conector).
// Todos los pines son no-strapping.
constexpr uint8_t kChannelPins[kChannelCount] = {
    0,   // CN_LED1
    1,   // CN_LED2
    5,   // CN_LED3
    6,   // CN_LED4
    7,   // CN_LED5
    10,  // CN_LED6
    20,  // CN_LED7 (UART0 RX; no se usa UART0)
    21,  // CN_LED8 (UART0 TX; no se usa UART0)
};

// Nivel de GPIO que enciende el LED (MOSFET low-side / ULN2803: activo alto).
constexpr bool kLedActiveHigh = true;

// Modo WS2812B: tira de 8 LEDs (uno por canal) en GPIO2 (strapping, con
// pull-up externo 10k a 3V3). En modo directo no se configura ni se usa.
constexpr uint8_t kWs2812Pin = 2;
constexpr uint8_t kWs2812LedCount = kChannelCount;

// LED indicador rojo: +5V -> LED -> R4 2k2 -> GPIO8 (se enciende con LOW).
// GPIO8 es strapping: anadir pull-up 10k a 3V3 para garantizar nivel alto
// en reset (necesario para el arranque y el modo descarga).
constexpr uint8_t kStatusLedPin = 8;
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
