# Medisafe Termodesinfectadora Robot — paquete de carga

**Versión formal: firmware 1.41 OTA** (primera entrega al hospital, 30/11/2026, commit 253fee6).

Archivos para la actualización por la Node OTA:

- `node_ota.bin`: firmware de la Node ESP8266.
- `Node_Unificada_PRUEBA.bin`: Node unificada **en prueba**, del repositorio Carga_OTA_NodeToSTM32. No reemplaza a `node_ota.bin` hasta completar las pruebas físicas.
- `medisafe_c8t6.bin`: STM32F103C8T6, versión 1.41 OTA.
- `medisafe_cbt6.bin`: STM32F103CBT6, versión 1.41 OTA.
- `medisafe_nextion_v2.9.tft`: pantalla Nextion NX8048P050_011, versión 2.9, compilada. Es el archivo que se carga desde la Node.
- `medisafe_nextion_v2.9.hmi`: proyecto fuente de la pantalla Nextion, versión 2.9, entregado el 30/11/2026 junto con la 1.41 (copia de `Nextion/Medisafe_Termodesinfectadora_NX8048P050_011.HMI` en ese commit). El equipo instalado muestra "Versión pantalla: 2.9".

## C8T6 o CBT6: sirve el mismo binario

El firmware funciona igual en **STM32F103C8T6 y STM32F103CBT6**. Se puede grabar cualquiera de los dos `.bin` en cualquiera de los dos micros: son el mismo archivo.

- Los dos micros son iguales (núcleo, 72 MHz, 20 KB de RAM, periféricos y pines LQFP48); solo cambia la flash: 64 KB el C8T6 y 128 KB el CBT6.
- Los linker scripts solo difieren en ese tamaño de flash. Se verificó que recompilar el commit 253fee6 para cada micro da exactamente este binario.
- El firmware no escribe en la flash (no usa EEPROM emulada ni datos en direcciones fijas), así que el tamaño de flash no afecta su funcionamiento. Probado en una placa con CBT6.
- La 1.41 ocupa ~51 KB. Mientras el binario no pase de **64 KB** sirve para ambos; si alguna versión futura lo supera, solo podrá usarse en el CBT6.

Las versiones 1.42 TEST y 1.43 TEST de la rama `fix/filtro-sensores-nivel-bacha` son **de prueba** y no van en este paquete.

Para actualizar la pantalla por Wi-Fi, cargar `medisafe_nextion_v2.9.tft` desde la página Nextion de la Node: la Node transfiere el `.tft`, no el `.hmi`. Si se modifica el HMI, hay que volver a compilarlo con Nextion Editor y reemplazar los dos archivos.

La conexión OTA es igual a la lavadora de lúmenes: Node a USART1 del STM32 (PA9/PA10, 115200), y la pantalla permanece en USART3.
