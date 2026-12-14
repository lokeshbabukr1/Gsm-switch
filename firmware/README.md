# GSM Switch Rev D.6 — board firmware

Firmware for the CH32V003F4P6 MCU + SIMCom A7670C modem on the Rev D.6 board.
It follows the App ↔ Device ICD v1.0 (`docs/GSM_Switch_RevD6_App_Device_ICD.pdf`):
4G data through MQTT over TLS, with SMS as the fallback.

**Status:** version D6-1.0. It passes 77 checks on a PC simulation of the board and modem, but it has **not yet run on real hardware**. Use the bring-up checklist below for the first board.

| Resource | Used | Available |
|---|---|---|
| Flash (with the EMQX CA certificate) | ≈ 13.1 KB | 15 KB (the last 1 KB stores settings) |
| RAM | 1.5 KB | 2 KB (556 B stack, worst case ≈ 300 B) |

## How it works

```
 main loop (no interrupts) ──► at_poll ──► modem_task ──► app_poll ──► LED
                                  │            │              │
   UART RX: circular DMA ─────────┘            │              └─ flash save, max once per 10 s
                                               ├─ power / init / network watchdog
                                               ├─ SMS:  +CMTI → read → act → reply → delete
                                               └─ MQTT: connect (TLS+SNI), subscribe, publish state
```

| File | Job |
|---|---|
| `src/main.c` | Main loop and status LED |
| `src/hal_ch32v003.c` | Clocks, GPIO, UART + DMA, SysTick, watchdog, flash (register level) |
| `src/at.c` | AT line reader. Commands wait with a timeout; URCs only set flags |
| `src/modem.c` | Modem state machine: power → init → network → ready, plus MQTT and SMS |
| `src/app.c` | PIN check, lockout, duplicate `rid` filter, outputs, settings |
| `src/proto.c` | ICD message formats: JSON command/state, SMS text/reply |
| `src/store.c` | 64-byte settings record rotated over 16 flash pages for wear levelling |
| `test/` | PC simulator (fake A7670C + broker + SMS network) and acceptance tests |

**Pins:**

| Function | Pin | Notes |
|---|---|---|
| CH1–CH4 | PC3–PC6 | high = ON |
| LED | PC1 | |
| UART to modem | PD5 / PD6 | 115200 baud |
| Modem power EN | PA1 | low = VBAT cut |
| PWRKEY | PD4 | high = pressed |
| Programming | PD1 (SWIO) | |

### Behaviour

- **Power-up:** all loads stay OFF (pull-downs, then outputs driven low). The board restores the last saved state one channel at a time, 0.3 s apart, to limit inrush. Send `<PIN> RESTORE OFF` to keep everything off after a power cut.
- **Modem:**
  - Boot with PWRKEY, then switch to LTE-only (`AT+CNMP=38`); the 5 V supply cannot handle GSM bursts.
  - Switch SMS to text mode, then delete any SMS that arrived while off, so a stale "ON" is never executed hours later.
  - If there is no network registration for 10 min, cut the modem's power (PA1) for 5 s and restart it.
- **MQTT:**
  - Connects as client `dev_<id>` over TLS 1.2 on port 8883, with SNI (EMQX needs it) and the server checked against the CA certificate.
  - Keep-alive is 120 s, with a Last Will. It subscribes to `gsmsw/<id>/cmd` and publishes retained state on `gsmsw/<id>/state` after connecting, after every change and every 15 min.
  - If the connection drops, it retries after 5 s, 10 s, 20 s, then every 60 s.
- **SMS:**
  - Accepts the ICD commands `ON n`, `OFF n`, `ALL ON`, `ALL OFF`, `STATUS`, `PIN <new>` and `OWNER`.
  - The reply goes to the sender only.
  - Every SMS is deleted after processing.
  - SMS from operators, short codes and alphanumeric senders get no reply.
  - Incoming calls are rejected.
- **Security:**
  - 5 wrong PINs within 60 min, over MQTT and SMS together, lock the board for 15 min.
  - The owner number is never locked out.
  - A single number gets at most 5 error replies per hour, so no paid replies to spam.
  - A repeated MQTT `rid` (one of the last 8) gets its reply again without switching anything twice.
- **Status LED:**
  - Fast blink = no network.
  - 1 s blink = SMS only (no 4G broker link).
  - On with a short dip every 3 s = online over 4G.

### Additions and deviations from ICD v1.0

| Item | What the firmware does | Why |
|---|---|---|
| `<PIN> ID 919876543210` (new SMS) | Sets the device ID (board SIM number) when the SIM does not report it (`AT+CNUM` is often empty on Indian SIMs) | MQTT topics need the ID |
| `<PIN> RESTORE ON/OFF` (new SMS) | Selects "restore after power failure" or "all OFF" | ICD 6.3 option, now settable in the field |
| SMS not starting with a 4–6 digit PIN | Ignored silently: no reply, no lockout count | Stops stray texts and adverts from locking the board |
| Last Will | Sent, but **not retained** | The A7670C has no will-retain option. The app's first `get` times out and reports the board offline |
| Command payload | Max 160 bytes; longer gets `err OP` | Real commands are under 80 bytes; saves RAM |

## Build

**On GitHub (no tools needed):**

- Every push that touches `firmware/` runs **Actions → Build board firmware**: tests, certificate, build.
- Download **GSM_Switch_firmware** (`gsm_switch_d6.hex`) from the run's Artifacts.
- Required repository secret: `BOARD_PASS` (the EMQX password of `gsmsw_board`). `BROKER_HOST` is shared with the app.
- Optional secrets: `BOARD_USER` (default `gsmsw_board`), `BOARD_APN` (blank = network default) and `DEFAULT_PIN` (default `1234`).
- The broker CA is downloaded from EMQX at build time, unless you commit `firmware/certs/ca.pem`.

**On a PC (Linux, or WSL on Windows):**

```
sudo apt install clang lld llvm make git
cd firmware
cp src/secrets.example.h src/secrets.h      # fill in host, password
make test                                    # simulator tests
make                                         # build/gsm_switch_d6.hex
```

## Flashing

See `FLASHING.txt`. In short: use a WCH-LinkE and WCH-LinkUtility, **with mains disconnected**.

## First power-up on real hardware (bring-up checklist)

1. **Mains off.** Flash the firmware. The LED does nothing yet: the 3.3 V from the LinkE powers only the MCU.
2. Fit the SIM (data + SMS plan) and the antenna. **Close the enclosure, then connect mains.**
3. The LED blinks fast while the modem searches for the network (normally 10–40 s), then slowly (1 s) once SMS works.
4. From your phone, send to the board's number:
   - `1234 STATUS`, which should reply `SW1:OFF SW2:OFF SW3:OFF SW4:OFF RSSI:-xx`
   - `1234 OWNER`, which makes your phone the owner
   - `1234 PIN 4821` (your own PIN)
5. If the LED stays at the 1 s blink, the SIM did not report its own number. Send `<PIN> ID 91XXXXXXXXXX` (the board's number). The LED should change to "on with a short dip" within about a minute.
6. In the app, enter the board's number and PIN. It should say "Connected over 4G data".
7. Run ICD tests T1–T14 on the real board. Note the results for T7 (offline detection) and T13 (antenna removed for 15 min).

## Open items to check on the first board

- **SMS on your operator in LTE-only mode.** Airtel supports it. On Jio, SMS needs IMS, so test it before choosing Jio SIMs.
- **PWRKEY timing.** The firmware presses for 0.5 s and waits up to 20 s for `AT`. Check the boot time of your A7670C firmware version.
- **TLS.** If `+CMQTTCONNECT: 0,x` is not 0, check that the `gsmsw_board` password matches EMQX → Access Control → Authentication.
- **No debug port.** Only the LED shows state. A debug print over the SWIO pin (WCH-LinkE terminal) can be added if bring-up needs it.
