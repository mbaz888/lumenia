#!/usr/bin/env bash
# Regenera el artefacto para grabar desde GitHub Pages con ESP Web Tools.
# Compila el entorno de produccion y copia la imagen combinada (factory) a
# docs/firmware/lumenvia-esp32c3.factory.bin (referenciada por docs/manifest.json).
set -euo pipefail
cd "$(dirname "$0")/.."

PIO="${PIO:-$HOME/.platformio/penv/bin/pio}"
TARGET="docs/firmware/lumenvia-esp32c3.factory.bin"
MAX_SIZE=$((0x140000))  # tamano de la particion OTA de la aplicacion

"$PIO" run -e esp32c3

SRC=".pio/build/esp32c3/firmware.factory.bin"
if [[ ! -f "$SRC" ]]; then
  echo "ERROR: no se genero $SRC" >&2
  exit 1
fi

mkdir -p "$(dirname "$TARGET")"
cp "$SRC" "$TARGET"

SIZE=$(stat -c %s "$TARGET")
echo "Artefacto actualizado: $TARGET ($SIZE bytes)"
if (( SIZE > MAX_SIZE )); then
  echo "ERROR: la imagen ($SIZE B) supera la particion OTA ($MAX_SIZE B)" >&2
  exit 1
fi
# Comprobacion basica de cabecera de imagen ESP (magic 0xE9 en el bootloader).
if [[ "$(xxd -p -l 1 "$TARGET")" != "e9" ]]; then
  echo "ERROR: $TARGET no parece una imagen ESP valida" >&2
  exit 1
fi
echo "Recuerda actualizar 'version' en docs/manifest.json si publicas una version nueva."
