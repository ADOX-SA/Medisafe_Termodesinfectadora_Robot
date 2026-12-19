# Medisafe Termodesinfectadora Robot — paquete de carga

**Versión formal: firmware 1.41 OTA** (primera entrega al hospital, 30/11/2026, commit 253fee6).

Archivos para la actualización por la Node OTA:

- `node_ota.bin`: firmware de la Node ESP8266.
- `medisafe_c8t6.bin`: STM32F103C8T6, versión 1.41 OTA.
- `medisafe_cbt6.bin`: STM32F103CBT6, versión 1.41 OTA.
- `medisafe_nextion_entrega_2026-11-30.hmi`: proyecto fuente de la pantalla Nextion entregado junto con la 1.41 (copia de `Nextion/Medisafe_Termodesinfectadora_NX8048P050_011.HMI` en ese commit). El equipo instalado muestra "Versión pantalla: 2.9".

Los dos `.bin` del STM32 son el mismo archivo: el código es idéntico y los linker scripts solo difieren en el tamaño de flash (64K / 128K). Se verificó que recompilar el commit 253fee6 da exactamente este binario.

Las versiones 1.42 TEST y 1.43 TEST de la rama `fix/filtro-sensores-nivel-bacha` son **de prueba** y no van en este paquete.

Para actualizar la pantalla por Wi-Fi se debe compilar el HMI con Nextion Editor y copiar el `.tft` resultante en esta misma carpeta. La Node transfiere el `.tft`, no el `.hmi`.

La conexión OTA es igual a la lavadora de lúmenes: Node a USART1 del STM32 (PA9/PA10, 115200), y la pantalla permanece en USART3.
