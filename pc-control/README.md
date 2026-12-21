# pc-control

Avisa a la placa `led_indicator` (XIAO ESP32-C6, ver `../xiao-ble-leds`) de si el micrófono, la webcam o el modo "no molestar" del PC están en uso. El monitor no decide colores: solo dice **qué** está en uso. Lo que hace la placa con cada aviso (LED, fijo o parpadeo, brillo, duración) se configura en la web de la placa, tarjeta **Señales del PC**.

| Estado del PC | Comando enviado |
|---|---|
| Micrófono en uso / libre | `mic on` / `mic off` |
| Webcam en uso / libre | `cam on` / `cam off` |
| No molestar | `dnd on` / `dnd off` (**desactivado, sin implementar**) |

- El estado se comprueba cada 2 s.
- Al pasar de libre a en uso se envía `on` en el momento, y se reenvía cada 30 s mientras siga en uso. Si la placa deja de recibirlo (120 s por defecto), apaga la señal ella sola.
- Al pasar de en uso a libre se envía `off` en el momento, y la placa apaga el LED.
- Si la placa no está disponible (apagada, fuera de alcance o en deep sleep), se reintenta la conexión cada 30 s. Al reconectar se reenvía el estado de todas las señales.
- Al parar con Ctrl+C, `kill` o `kill -INT`, se envía `off` de todas las señales.

Qué señales están activas y los intervalos se configuran en `config.py`.

## Uso

```bash
python3 -m venv venv
venv/bin/pip install -r requirements.txt
venv/bin/python monitor.py                 # escanea y se conecta a 'led_indicator'
venv/bin/python monitor.py --address <id>  # sin escaneo
venv/bin/python monitor.py --dry-run       # solo detección, sin BLE
venv/bin/python monitor.py -v              # muestra también las respuestas de la placa
```

En macOS, la primera vez el sistema pedirá permiso de Bluetooth para la terminal o el IDE desde el que lo ejecutes.

## Detección

- **macOS** (`detectors/macos.py`): usa la propiedad `DeviceIsRunningSomewhere` de CoreAudio (entradas de audio) y CoreMediaIO (cámaras), vía `ctypes`. Es la misma señal que enciende los puntos naranja y verde de la barra de menús. No abre los dispositivos y no necesita permisos de micrófono ni de cámara.
- **Windows** (`detectors/windows.py`): lee `HKCU\...\CapabilityAccessManager\ConsentStore\{microphone,webcam}`. Una app tiene el dispositivo en uso cuando su `LastUsedTimeStop` vale 0. *Sin probar en Windows.*

## Estructura

```
pc-control/
├── monitor.py        Bucle principal: detección, avisos on/off, reenvío periódico y reconexión BLE
├── config.py         Señales que se envían (mic/cam/dnd), intervalos
├── detectors/        Detección por plataforma (macOS, Windows) + stub de "no molestar"
└── xiao_leds.py      Cliente BLE validado, copiado sin cambios de xiao-ble-leds/clients/python
```

Si cambias `xiao_leds.py` en `xiao-ble-leds`, vuelve a copiarlo aquí.
