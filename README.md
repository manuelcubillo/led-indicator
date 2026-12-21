# LED status indicator

Indicador de estado con tres LEDs (rojo, amarillo y azul) para colgar en la puerta. Lo controla una Seeed XIAO ESP32-C6 con batería LiPo, y el PC le avisa por Bluetooth LE de si el micrófono o la webcam están en uso, para que se sepa desde fuera si estás en una llamada.

![Carcasa, vista frontal](docs/images/enclosure-front.png)

## Componentes del proyecto

| Carpeta | Qué contiene |
|---|---|
| [`xiao-ble-leds/`](xiao-ble-leds/README.md) | Firmware (PlatformIO, Arduino-ESP32 + NimBLE): LEDs PWM, protocolo BLE, batería, deep sleep, pulsador, monitor web y avisos push. Incluye clientes en Python y Web Bluetooth |
| [`pc-control/`](pc-control/README.md) | Monitor para el PC (macOS / Windows) que detecta micrófono y webcam en uso y lo envía a la placa |
| [`stls/`](stls/) | Carcasa imprimible en 3D (`.3mf`). La versión final está en la raíz de la carpeta. `v0/` guarda la primera versión y el script paramétrico de Fusion 360 |
| [`docs/`](docs/) | Capturas del conexionado y de la carcasa |
| `led-indicator-diagram.drawio` | Diagrama del sistema (draw.io) |

## Funcionamiento

```
 PC (pc-control)                         Placa (xiao-ble-leds)
 ┌──────────────────────┐   BLE           ┌──────────────────────────┐
 │ detecta mic / webcam │ ──────────────▶ │ señal -> LED configurado │
 │ "mic on", "cam off"  │  cada 30 s      │ (color, fijo/parpadeo,   │
 └──────────────────────┘                 │  brillo), guardado en NVS│
                                          └──────────────────────────┘
```

El PC solo dice **qué** está en uso. Qué LED se enciende y cómo lo decide la placa, según la configuración guardada en su flash (se edita desde su web o con el comando `cfg`). Por defecto: micrófono → rojo, webcam → azul, no molestar → amarillo.

## Conexionado

![Conexionado](docs/images/wiring.png)

Tabla de pines y notas en [xiao-ble-leds/README.md](xiao-ble-leds/README.md#1-conexionado). El esquema en vectorial está en [`docs/images/wiring.svg`](docs/images/wiring.svg).

## Carcasa

Diseño final (`stls/`):

| Pieza | Archivo | Medidas | Vista |
|---|---|---|---|
| Carcasa (frontal + paredes) | `Shell_v3.3mf` / `Shell_bambu_v3.3mf` (proyecto de Bambu Studio con el cambio de filamento) | 68 × 61 × 17 mm | ![Carcasa por dentro](docs/images/enclosure-inside.png) |
| Separador batería / electrónica | `Separator_v3_1.3mf` | 63 × 43 mm | ![Separador](docs/images/separator.png) |
| Base para la puerta | `DoorBase.3mf` | 72 × 65 × 4,5 mm | ![Base de la puerta](docs/images/door-base.png) |

- La carcasa se imprime boca abajo, en dos colores con un solo extrusor: las primeras capas en blanco y el resto en negro. Así los iconos de los LEDs y el texto grabado se ven a través de la piel blanca. `Shell_bambu_v3.3mf` ya trae la pausa para cambiar el filamento (`M400 U1` en la capa de 0,8 mm).
- Por dentro lleva las chimeneas de los tres LEDs, la cuna de la XIAO con la salida USB-C, el hueco del pulsador y los postes del separador.
- `ButtonTestBase.3mf` y `ButtonTestFront.3mf` son piezas de prueba para ajustar el pulsador antes de imprimir la carcasa entera.

> Las imágenes de `docs/images/` son renders de los modelos 3D, no fotos de la pieza impresa.

## Puesta en marcha

1. **Credenciales Wi-Fi** (solo si usas el monitor web o las notificaciones push):
   ```bash
   cp xiao-ble-leds/include/wifi_secrets.example.h xiao-ble-leds/include/wifi_secrets.h
   ```
   Edita `wifi_secrets.h` con tu red. El archivo está en `.gitignore`. Aunque no uses Wi-Fi hace falta que exista para compilar, y con el SSID vacío la placa crea su propia red.
2. **Firmware**: `cd xiao-ble-leds && pio run -t upload`. Detalles en [su README](xiao-ble-leds/README.md#2-compilar-y-flashear-platformio).
3. **PC**:
   ```bash
   cd pc-control
   python3 -m venv venv
   venv/bin/pip install -r requirements.txt
   venv/bin/python monitor.py
   ```
