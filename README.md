# HeatGuard

A wireless pulse and climate monitor for people who work or train in the heat.
Built for the course 521168S Wireless Measurements Project, University of Oulu,
topic "Create your own Medical Internet of Things (MIoT) device".

**Research prototype, not a medical device.**

## What it does

- Measures pulse, air temperature and humidity once per second.
- Turns on a warning LED when the pulse stays above 100 bpm for 10 seconds.
- Encrypts every measurement on the board and sends it through a cloud broker.
- Stores the data in MongoDB Atlas.
- Keeps up to 5 minutes of data while the network is down and sends it later.

## Architecture

```mermaid
flowchart LR
  S[MAX30102 and DHT11] --> B[WeMos D1 mini]
  B --> L[Warning LED]
  B -- encrypted MQTT over Wi-Fi --> H[HiveMQ public broker]
  H --> N[Node-RED on a laptop]
  N --> M[(MongoDB Atlas)]
  N -- encrypted confirmation --> H
  H --> B
```

| Layer | Where | Work done there |
|---|---|---|
| Mist | WeMos D1 mini | pulse calculation, warning, encryption, buffer |
| Edge | Node-RED | decryption, validation, storage, confirmation |
| Cloud | HiveMQ, MongoDB Atlas | message transport, database |

## Hardware

| Part | Purpose | Wiring to the D1 mini |
|---|---|---|
| MAX30102 | pulse | VIN-3V3, GND-G, SDA-D2, SCL-D1 |
| DHT11 | temperature and humidity | VCC-3V3, GND-G, DATA-D5 |
| LED and 220-330 ohm resistor | heartbeat and warning | D7-resistor-LED-G |

Short LED flashes show heartbeats. A steady light is the warning.
Change the wiring only while USB is unplugged.

## How it works

**Pulse.** The MAX30102 gives 100 samples per second. The board compares the
last 8 seconds of signal with a shifted copy of itself (autocorrelation). The
shift that matches best is the time between two heartbeats. Parts of the signal
disturbed by finger movement are skipped.

**Warning.** The board uses the median of the last 5 pulse readings, so one or
two wrong values do not start or stop the warning. It works without a network.

**Reliable delivery.** Every record has a number. The board deletes a record
only after Node-RED confirms that it is stored in the database. Repeated records
are stored once.

**Security.** The broker is public, so each message is encrypted on the board
with ChaCha20-Poly1305. Changed or forged messages are rejected. The topic name
is derived from the secret key. The broker can still see when messages are sent
and how large they are.

## Setup

### Board

1. Install VS Code and the PlatformIO IDE extension, then open this folder.
2. Copy `firmware/src/secrets.example.h` to `firmware/src/secrets.h` and fill in
   the Wi-Fi name, password and a new secret key.
3. Connect the board by USB and run **PlatformIO: Upload**.

### Database

1. Create a MongoDB Atlas project with a free cluster.
2. Add a database user with read and write access.
3. Add the IP address of the laptop to the access list.

### Node-RED

1. Install Node-RED and the palette `node-red-contrib-mongodb4`.
2. Import `node-red/flow.json`.
3. Double-click the HeatGuard tab and set `SECRET_KEY` to the key from `secrets.h`.
4. Open the **Store measurement** node and enter the Atlas host, user and password.
5. Press **Deploy**.

## Project structure

| Path | Content |
|---|---|
| `firmware/src` | main program, network code, settings |
| `firmware/lib/PulseDetector` | pulse calculation |
| `firmware/lib/SendQueue` | buffer for unconfirmed records |
| `firmware/lib/SecureBox` | encryption |
| `firmware/lib/Mlx90614` | decoding for the GY-906 sensor, not used now |
| `firmware/test` | logic tests for the PC: `pio test -e native` (needs gcc) |
| `node-red/flow.json` | flow from the broker to the database |
| `docs/worklog.md` | work log |

## Known limits

- The finger must stay still. Movement interrupts the pulse reading.
- Pulse accuracy has not yet been compared with a reference device.
- The GY-906 skin temperature sensor did not answer on I2C, so skin temperature
  is not measured.
- The free public broker gives no availability guarantee.

## Future work

- Predict the start of sweating with a machine learning model on the board.
- Add skin temperature.
- Build a wearable case with a battery.