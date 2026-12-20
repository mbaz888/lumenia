# Publicación de la página de grabación web (mantenimiento)

Guía para el propietario del repositorio sobre la página de grabación con
ESP Web Tools alojada en GitHub Pages. Las instrucciones para usuarios finales
están en `README.md` y en la propia página `docs/index.html`.

## URL publicada

`https://mbaz888.github.io/lumenvia/` (rama `main`, carpeta `/docs`).

## Ficheros implicados

- `docs/index.html`: página con el botón `esp-web-install-button`
  (`esp-web-tools@10.5.2` cargado desde `unpkg.com`) e instrucciones.
- `docs/manifest.json`: manifiesto ESP Web Tools (`chipFamily: ESP32-C3`,
  versión, parte `firmware/lumenvia-esp32c3.factory.bin` en `offset: 0`,
  `new_install_prompt_erase: true`).
- `docs/firmware/lumenvia-esp32c3.factory.bin`: imagen combinada de
  producción (bootloader en 0x0, particiones en 0x8000, `boot_app0` en 0xE000,
  aplicación en 0x10000).
- `docs/.nojekyll`: evita el procesado Jekyll de GitHub Pages.
- `tools/build_webflash.sh`: compila `env:esp32c3`, copia el
  `firmware.factory.bin`, comprueba cabecera ESP (0xE9) y que no supere la
  partición OTA (`0x140000` = 1 310 720 B).

## Activación de GitHub Pages (una sola vez)

1. Repositorio en GitHub → **Settings → Pages → Build and deployment**.
2. **Source**: `Deploy from a branch`.
3. **Branch**: `main`, carpeta `/docs` → **Save**.
4. En 1–2 minutos la página queda disponible por HTTPS (obligatorio para
   Web Serial). Si el repositorio es privado, Pages depende del plan de GitHub;
   para uso público el repositorio debe ser público.

## Actualizar el firmware de la página

1. Compilar y regenerar el artefacto:

   ```bash
   ./tools/build_webflash.sh
   ```

   El script falla si la imagen no empieza por 0xE9 o supera el tamaño de la
   partición OTA.
2. Incrementar `"version"` en `docs/manifest.json` (referencia para el
   navegador).
3. `git add docs/firmware docs/manifest.json` y `git commit`.
4. `git push origin main`; GitHub Pages redespliega automáticamente en 1–2 min.

## Notas

- El componente ESP Web Tools se carga desde `unpkg.com`; el navegador necesita
  Internet, pero el firmware y el manifiesto se sirven desde el repositorio.
- La página solo funciona en Chrome/Edge de escritorio por HTTPS.
- Al instalar con borrado previo se pierde la configuración NVS del usuario
  (vuelve a los valores por defecto: modo DCC, LEDs directos).
- Si en el futuro la imagen supera 1280 KB habrá que cambiar la tabla de
  particiones o usar varios `parts` en el manifiesto.
- Comprobar tras cada publicación que responden con 200:
  `/`, `/manifest.json` y `/firmware/lumenvia-esp32c3.factory.bin`.
