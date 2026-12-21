# XIAO ESP32-C6 · LEDs por Bluetooth LE

Firmware para la Seeed XIAO ESP32-C6 con el que se controlan desde el PC, por BLE, tres LEDs (rojo, amarillo y azul). Cada LED tiene on/off, parpadeo y brillo PWM. Incluye medición de batería LiPo (Battery Service estándar), deep sleep en una franja horaria configurable, un pulsador de encendido/apagado por software, aviso de batería baja (LED y notificación push por ntfy.sh) y un monitor web por Wi-Fi.

```
xiao-ble-leds/
├── platformio.ini            Pinned pioarduino platform (Arduino-ESP32 4.0) + NimBLE 2.6
├── include/config.h          Pins, UUIDs, timings: everything tunable lives here
├── src/
│   ├── main.cpp              Wiring of modules, command dispatch, periodic tasks
│   ├── led_controller.*      Non-blocking PWM driver (on/off/blink/brightness)
│   ├── command_parser.*      Text protocol -> Command struct (pure, testable)
│   ├── signal_manager.*      PC signals (mic/cam/dnd) -> LEDs, config in NVS
│   ├── ble_link.*            NimBLE GATT server + FreeRTOS command queue
│   ├── battery_monitor.*     ADC + divider -> mV -> % (LiPo curve)
│   ├── battery_alerts.*      Low battery / charge complete + LED pattern timing
│   ├── charge_monitor.*      Charging detection (USB host + voltage trend), 1 Hz blink
│   ├── notifier.*            ntfy.sh push notifications (HTTPS, queued, retried)
│   ├── web_ui.* / web_page.h Wi-Fi (network editable, NVS) + monitor page
│   ├── power_button.*        Debounced button: short / long press events, wake-up IRQ
│   ├── power_manager.*       DFS + automatic light sleep, loop() waits for work
│   ├── deep_sleep.*          Single deep sleep entry, button + timer wake-up
│   └── sleep_scheduler.*     Clock sync, NVS-persisted window, sleep decision
└── clients/
    ├── python/               bleak library (xiao_leds.py) + CLI (led_cli.py)
    └── web/index.html        Web Bluetooth UI (Chrome / Edge)
```

## 1. Conexionado

| Función | Pin XIAO | GPIO | Montaje |
|---|---|---|---|
| LED rojo | D1 | 1 | GPIO → 150 Ω → LED → GND |
| LED amarillo | D4 | 22 | GPIO → 150 Ω → LED → GND |
| LED azul | D3 | 21 | GPIO → 47–68 Ω → LED → GND (Vf ≈ 3 V, apenas hay margen a 3,3 V) |
| Pulsador | D2 | 2 | D2 → pulsador → GND, sin resistencia (pull-up interno). En un pulsador táctil de 4 patas, usa dos patas en diagonal |
| Batería (ADC) | A0 | 0 | BAT+ → 220 kΩ → **A0** → 220 kΩ → GND, + 100 nF entre A0 y GND |
| Batería | pads BAT+ / BAT− (cara inferior) | — | LiPo 1S de 3,7 V y 900 mAh. **Comprueba la polaridad.** |

- Las resistencias de los LEDs dan unos 5–8 mA por LED. El brillo se regula después por PWM.
- La XIAO C6 no lleva divisor interno para leer la batería, así que hay que añadirlo. Con 2 × 220 kΩ el divisor consume ~10 µA.
- El cargador de la placa carga la LiPo por USB-C. Puedes dejarla conectada durante las pruebas.
- El pulsador tiene que estar en D2: en la ESP32-C6 solo los LP GPIO (GPIO0–7, en la XIAO D0, D1 y D2) pueden despertar la placa del deep sleep. D0 mide la batería y D1 es el LED rojo, por eso el LED amarillo pasa a D4.

## 2. Compilar y flashear (PlatformIO)

```bash
pio run -t upload       # build + flash por USB-C
pio device monitor      # logs a 115200
```

> Si la placa está en deep sleep, el puerto USB desaparece. Para flashear, mantén **BOOT** pulsado mientras conectas el USB-C.

> El light sleep necesita opciones de ESP-IDF que las librerías precompiladas de Arduino no traen (`custom_sdkconfig` en `platformio.ini`). Por eso pioarduino recompila el framework: el primer build, y cualquiera después de borrar `.pio`, tarda varios minutos y descarga ESP-IDF.

## 3. Clientes del PC

No hace falta emparejar la placa en la configuración Bluetooth del sistema: los clientes se conectan directamente. Ambos clientes sincronizan la hora al conectarse, porque la placa no tiene RTC con pila.

**Python** (Windows, Linux o macOS):

```bash
cd clients/python
pip install -r requirements.txt
python led_cli.py                          # shell interactivo
python led_cli.py "red on" "blue blink 300" "yellow bright 20"
```

`xiao_leds.py` se puede importar desde tus propios scripts:

```python
async with XiaoLedClient() as dev:
    await dev.send("all blink 500")
```

**Web**: abre `clients/web/index.html` en Chrome o Edge. Si el navegador bloquea Web Bluetooth al abrirlo como archivo, sírvelo en local con `python -m http.server` dentro de `clients/web` y abre `http://localhost:8000`.

## 4. Protocolo (texto, característica CMD)

| Comando | Efecto |
|---|---|
| `<led> on` / `<led> off` | `led` = `red`, `yellow`, `blue` o `all` |
| `<led> blink [ms]` | Parpadeo, periodo completo 50–10000 ms (por defecto 1000) |
| `<led> bright <0-100>` | Brillo en %, con corrección gamma. Se conserva entre on/off |
| `sleep <ini> <fin>` | Franja de deep sleep en hora local, p. ej. `sleep 23 7` (cruza medianoche) |
| `sleep off` | Desactiva la franja |
| `time <epoch> [offset_min]` | Ajusta el reloj (lo hacen los clientes automáticamente) |
| `status` | Informe completo |
| `mic on` / `mic off` | Señal del PC: micrófono en uso / libre. También `cam` (cámara) y `dnd` (no molestar) |
| `cfg <señal> <led\|none> <on\|blink> [ms] [brillo] [dur_s]` | Qué muestra la placa con esa señal, p. ej. `cfg mic red blink 500 80 0`. Se guarda en NVS |
| `cfg timeout <s>` | Apaga una señal si el PC no la refresca en `s` segundos (0 = nunca, por defecto 120) |

Las respuestas llegan por notificación en la característica STATUS: `LED red blink 80% 500ms`, `SIG mic on -> red blink 500ms 80% 0s`, `SIG timeout 120s`, `BAT 3950mV 72%`, `SCHED 23-07 on, time 2026-11-29 15:04`, `SLEEP until 07:00`, `OFF` (apagado con el pulsador) y `ERR <motivo>`. Tras `SLEEP` u `OFF` la placa corta la conexión, y los clientes lo muestran como una desconexión esperada. El nivel de batería también se publica en el servicio estándar 0x180F.

### Señales del PC

El PC (`../pc-control`) no manda colores: solo avisa de qué está en uso (`mic`, `cam`, `dnd`) y de cuándo deja de estarlo. La placa decide qué hacer con cada señal según su configuración, que se edita en la tarjeta **Señales del PC** de la web (o con `cfg`) y se guarda en flash:

- **LED**: rojo, amarillo, azul o ninguno. Por defecto, `mic` → rojo, `cam` → azul, `dnd` → amarillo, los tres fijos al 100 %.
- **Modo**: fijo o parpadeo, con su **periodo** (50–10000 ms) y su **brillo** (0–100 %).
- **Duración** (solo con `cfg`, ya no aparece en la web): `0` = mientras siga en uso; si no, el LED se apaga pasados esos segundos aunque la señal siga activa. La web conserva el valor guardado al editar lo demás.
- Cuando llega `<señal> off`, la placa apaga el LED de esa señal (o pasa a mostrar otra señal activa que use el mismo LED).
- Si dos señales comparten LED, manda la primera en el orden `mic` > `cam` > `dnd`.
- El PC reenvía `on` cada 30 s. Si la placa no recibe nada durante el **timeout** (120 s por defecto), trata la señal como apagada, por si el PC se ha colgado o se ha dormido.
- Los LEDs que no use ninguna señal se pueden seguir controlando a mano (`yellow on`…).

## 5. Funcionamiento del deep sleep

- La franja y el offset UTC se guardan en flash (NVS): sobreviven a reinicios.
- La hora sobrevive al deep sleep, pero **no** a quitar la alimentación. Mientras la hora no se haya sincronizado, la placa **nunca** duerme, por seguridad.
- La franja se comprueba cada 30 s. Al entrar en ella, la placa avisa con `SLEEP until HH:00`, apaga los LEDs y duerme hasta la hora de fin. Mientras duerme no es visible por BLE.
- El oscilador RTC interno deriva algo en sueños largos. Si la placa despierta antes de tiempo por el temporizador, vuelve a dormir sin arrancar el BLE, y cada conexión del PC corrige el reloj.
- El pulsador despierta la placa en cualquier momento (ver sección 6).

## 6. Pulsador de encendido/apagado

| Acción | Placa despierta | Placa dormida (apagada o en la franja) |
|---|---|---|
| Pulsación larga (≥ 2 s) | Se apaga | — |
| Pulsación corta | Sin acción por ahora (solo queda en el log) | Despierta y arranca con normalidad |

- **Apagado**: al cumplirse los 2 s, todos los LEDs se encienden ~300 ms como confirmación y el cliente BLE recibe `OFF`. La placa espera a que sueltes el pulsador y entra en deep sleep sin temporizador: solo la despierta el pulsador.
- La pulsación que despierta la placa se ignora: soltarla no cuenta como pulsación corta y mantenerla no vuelve a apagarla. Para apagarla otra vez, suelta y haz una nueva pulsación larga.
- El pulsador también despierta la placa durante el sueño programado. Si la despiertas dentro de la franja, se queda despierta hasta que la franja termine. Esa excepción se anula al salir de la franja, así que la noche siguiente duerme con normalidad.
- Antirrebote por software (30 ms). Los tiempos y el pin se configuran en `include/config.h` (`BUTTON_*`, `POWER_OFF_FLASH_MS`).
- Durante el deep sleep el pin usa el pull-up del dominio LP, que se mantiene alimentado para que no quede flotando. Este dominio añade unos pocos µA al consumo en sueño.

## 7. Monitor web (Wi-Fi)

> **Solo con el PC conectado por USB-C** (`WEB_UI_MODE = WebUiMode::WhenUsb` en `include/config.h`). El Wi-Fi se enciende al detectar el PC y se apaga 5 s después de desconectarlo, porque con batería gasta más que todo lo demás junto. Con un cargador de pared no hay web: no tiene datos USB que detectar. Las notificaciones push de la sección 8 solo salen mientras hay Wi-Fi; si no, quedan en cola (hasta 4). Otros modos: `Off` (nunca) y `Always` (siempre, también con batería).
>
> Mientras el Wi-Fi está encendido, el BLE anuncia cada 100–150 ms en vez de cada 500–750 ms: con la radio compartida, el anuncio lento tardaba 20–30 s en descubrirse.

La placa sirve una página de monitorización en `http://led-indicator.local/` (o en su IP). Si no consigue unirse a ninguna red, crea la suya: `led_indicator`, contraseña `ledindicator`, en `http://192.168.4.1/`.

- **Estado**: versión del firmware y su fecha (`FW_VERSION` y `FW_DATE` en `include/config.h`; súbelos en cada versión), uptime, hora, batería (marca `BAJA` y los avisos pendientes de envío), temperatura del chip, cliente BLE y pulsador.
- **Red**: datos de la conexión actual y un formulario para cambiar la red Wi-Fi. Se guarda en flash (NVS) y tiene prioridad sobre `include/wifi_secrets.h`, que solo se usa mientras no se haya guardado ninguna. Al guardarla la placa se reconecta. Si no lo consigue en 12 s, levanta su propia red para que puedas corregirla. La contraseña viaja sin cifrar por HTTP dentro de tu red local, y la página nunca la muestra.
- **Franja de sueño**: hora de inicio y fin, o desactivarla. Al abrir la página y al guardar la franja se sincroniza la hora con la del navegador, porque la placa no duerme mientras no tenga la hora puesta.
- **Señales del PC**, **Enviar comando** (por HTTP) y **Eventos en vivo**.

## 8. Batería baja y avisos

- **Batería baja** por debajo del 20 %. Se desactiva al volver al 25 %, para que no oscile.
- Mientras está baja, el LED asignado a la señal `dnd` (amarillo si `dnd` no tiene LED) hace **3 parpadeos de 1 s, separados por 1 s, cada 30 s**. Entre ráfagas el LED vuelve a su estado normal, así que la señal `dnd` se sigue viendo.
- **Nivel de carga**: con la batería llena la placa lee **4040 mV** (el ADC, con un divisor de tanta impedancia, lee por debajo de la tensión real). Esa lectura es el 100 %: la curva LiPo, escrita para 4,20 V, se escala por `BATTERY_FULL_MV / 4200`. Si cambias de batería o de divisor, vuelve a medir la lectura con la batería llena y ajusta `BATTERY_FULL_MV`.
- **Cargando**: el LED de `dnd` (amarillo si `dnd` no tiene LED) parpadea a **1 Hz** mientras carga, hasta que la batería lee el 100 %. Después vuelve a su estado normal hasta la próxima carga. Mientras carga, este parpadeo sustituye al patrón de batería baja.
  - La placa no puede leer el cargador, así que lo deduce de dos formas: **un PC conectado al USB-C** se detecta al momento; **un cargador de pared** se detecta por la tensión: un salto de +20 mV entre dos medidas o una subida de +8 mV en 15 min. Deja de considerarse cargando cuando la lectura cae 15 mV por debajo de la máxima reciente.
  - Con cargador de pared la detección tarda de 1 a 15 min y puede no verse en la zona plana de la curva (~3,8–3,9 V), donde la tensión apenas sube. Al desenchufarlo, el parpadeo puede seguir algún minuto.
  - **Fin de la carga**: durante la carga la placa lee más que en reposo (unos 4150 mV al final, frente a 4040 mV en reposo). En la última fase el cargador mantiene la tensión constante mientras baja la corriente, y eso la placa no lo ve. Por eso la carga se da por completada cuando la lectura lleva **30 min seguidos en 4130 mV o más** (`CHARGE_FULL_MV` − `CHARGE_FULL_TOL_MV`). Es una aproximación; el LED de carga de la propia placa es la referencia exacta.
  - Si conectas la placa con la batería ya llena, el LED parpadea esos 30 min antes de pararse.
  - Ajustes en `include/config.h` (`CHARGE_*`).
- **Carga completada**: se avisa en el mismo momento en que se para el parpadeo de carga (ver el punto anterior), una vez por cada carga.
- **Notificaciones push** por [ntfy.sh](https://ntfy.sh), equivalentes a `curl -d "<texto>" ntfy.sh/led-indicator-lowBatteryWarning`:
  - `Led indicator low battery: 18%`
  - `Led indicator battery charge completed: 100%`

  Para recibirlas, suscríbete al tema `led-indicator-lowBatteryWarning` en la app ntfy. Ojo: en ntfy.sh los temas son públicos, así que cualquiera que conozca el nombre puede leerlos.
- Las notificaciones necesitan que la placa esté conectada a una red con internet (no sirve su propia red `led_indicator`). Si no hay conexión se guardan, hasta 4, y se reintentan cada 60 s.
- Umbrales, tiempos y URL se configuran en `include/config.h` (`BATTERY_*`, `LOW_BAT_*`, `NTFY_URL`).

## 9. Consumo y light sleep

Con la batería, el chip pasa en **light sleep automático** todo el tiempo en que no tiene nada que hacer. Conserva la RAM, la conexión BLE y la salida de los LEDs, y despierta en menos de 1 ms.

- `loop()` no da vueltas: tras cada pasada se bloquea hasta lo siguiente que toque, y mientras tanto el chip duerme. Le despiertan:
  - un comando BLE, al momento;
  - el pulsador, por interrupción de GPIO, al momento. Mientras se mantiene pulsado se lee cada 10 ms;
  - el siguiente cambio de un parpadeo o del patrón de batería baja, justo en su instante;
  - como mucho cada `IDLE_TICK_MS` (1 s), para timeouts de señales, batería y franja de sueño.
- **LED fijo**: el PWM (LEDC) funciona con el reloj RC_FAST en modo `KEEP_ALIVE`, así que sigue encendido con el chip dormido y no causa ningún despertar.
- **LED parpadeando**: el chip despierta solo en cada flanco (2 veces por periodo) y vuelve a dormir. Un parpadeo de 1000 ms son 2 despertares por segundo.
- La CPU va a 80 MHz cuando trabaja y baja a 40 MHz (cristal) cuando espera.
- **Con el USB conectado no hay light sleep** (`CONFIG_USJ_NO_AUTO_LS_ON_CONNECTION`), para que los logs y el flasheo sigan funcionando. Por eso el consumo real solo se puede medir con la batería y el USB desconectado, con un multímetro en serie con BAT+.
- Con el Wi-Fi conectado a un router también duerme entre beacons, pero el servidor web se revisa cada 20 ms y el Wi-Fi gasta mucho más. En modo AP (red propia) no duerme nunca.
- Se configura en `include/config.h` (`LIGHT_SLEEP_ENABLED`, `CPU_*`, `IDLE_TICK_MS`, `*_POLL_MS`). Al arrancar, el log indica si el light sleep quedó activo (`power: ...`).

| Estado | Consumo aprox. (estimado, sin medir) |
|---|---|
| Deep sleep (placa + divisor) | decenas de µA |
| Light sleep, BLE conectado, LEDs apagados | ~1–3 mA |
| Sin light sleep (USB conectado), BLE | ~20–30 mA |
| Cada LED encendido al 100 % | +5–8 mA (en parpadeo, la mitad) |
| Wi-Fi conectado al router | +35–50 mA |
| Wi-Fi en modo AP | +70–80 mA |

Con 900 mAh, sin Wi-Fi y con los LEDs casi siempre apagados, deberían salir del orden de semanas en lugar de ~1,5 días. La franja de sueño la alarga más. Con un LED fijo encendido todo el tiempo, lo que más gasta es el propio LED.
