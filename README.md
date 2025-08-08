# ESP32 Nodos Core (Wi-Fi + MQTT + OLED + Portal)

Base reutilizable para nodos ESP32 con:
- Portal Wi-Fi (escaneo + guardado en EEPROM)
- MQTT (telemetry/cmd/status) con reconexión y LWT
- Pantalla OLED SSD1306 128×64 (I2C) con header común (IP + estado MQTT)
- Callbacks por nodo para comandos y dibujo

## Librerías
- U8g2 by olikraus
- ArduinoJson

## Cableado OLED
- SDA → GPIO 21
- SCL → GPIO 22
- VCC 3.3V, GND

## Flujo
1. Intenta Wi-Fi guardado. Si falla: AP `SETUP-<Nodo>-XXXX`, IP `192.168.4.1`.
2. Elegís red, guardás, reinicia.
3. Conectado, muestra `IP ... MQTT:OK/--` y contenido del nodo.

## MQTT
- Telemetry: `agua/<Nodo>/telemetry`
- Cmd:       `agua/<Nodo>/cmd`
- Status:    `agua/<Nodo>/status`

## Ejemplo
`examples/Agua_Sanitaria/Agua_Sanitaria.ino` controla:
- R1 (llenado) con histéresis H sobre (low/high)
- R2 (presión) con protección/reactivación

## Herramientas
- `examples/tools/ResetWiFi.ino` borra credenciales Wi-Fi de EEPROM.
- `examples/tools/OLED_I2C_Scan.ino` detecta dispositivos I2C.

## Tips
- Ajustá `ADC_MIN/ADC_MAX` a tu sonda real.
- Si el relé es NO active-low, cambia `setR()` o tu módulo.
- Si el OLED no responde, revisá SDA/SCL (21/22) y dirección (0x3C típico).
