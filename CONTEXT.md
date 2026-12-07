# esp32-tci-server — Project Context

## 1. Project purpose

`esp32-tci-server` is an embedded bridge that connects a supported amateur-radio transceiver through USB CAT/CI-V to a network client through Wi-Fi using the TCI (Transceiver Control Interface) protocol over WebSocket.

The first intended TCI client is a rooted Google Nest thermostat repurposed as a remote VFO and status display. The server must nevertheless remain a generic TCI endpoint, not a Nest-specific implementation.

The initial target board is a LILYGO T-Display-S3 based on the ESP32-S3. Its integrated display is used to show local status such as USB connection state, detected transceiver model, Wi-Fi state, IP address, TCI client state, frequency, mode, RX/TX state and signal level when available.

The device must be compact, battery-powered and quick to start. Network connectivity is Wi-Fi only. The ESP32-S3 acts as USB host for the transceiver. A USB-C OTG/data and power-injection adapter may be used so that USB VBUS can be supplied separately from the ESP32-S3 data connection.

## 2. Initial target transceivers

The architecture must initially support:

1. **UA3REO Wolf**
   - USB virtual serial/CAT interface.
   - Partial Kenwood TS-2000 and/or Yaesu FT-450 CAT emulation depending on firmware and configuration.
   - Prefer the TS-2000-compatible command set for the first implementation.
   - Some Wolf-specific extensions may be added behind optional capabilities.

2. **Icom IC-7300, original/Mk1**
   - USB serial interface through a Silicon Labs CP210x bridge.
   - Binary Icom CI-V protocol.
   - Default CI-V address normally `0x94`, but it must be configurable and ideally detectable.
   - Ignore USB Audio in the first version.

3. **Yaesu FT-991 / FT-991A family**
   - Composite USB device exposing multiple CP210x serial interfaces plus USB Audio.
   - Use the CAT/Enhanced serial interface.
   - ASCII Yaesu CAT commands terminated by `;`.
   - Ignore USB Audio in the first version.

Only one transceiver is expected to be connected at a time.

## 3. Primary functional requirements

### 3.1 USB host

- Run the ESP32-S3 native USB controller in host mode.
- Detect device connection, enumeration, removal and errors.
- Support at least:
  - CDC-ACM or compatible STM32 virtual COM for the Wolf;
  - Silicon Labs CP210x, including composite devices and multiple serial interfaces;
  - interface selection for the CAT port when a radio exposes several interfaces.
- Do not depend solely on VID/PID. Use descriptors and a non-destructive protocol probe when necessary.
- Ignore unsupported USB Audio interfaces in version 1.
- Automatically recover after USB disconnect, reconnect or enumeration failure.

### 3.2 Transceiver detection

Detection must use two stages:

1. **USB identification** using VID, PID, manufacturer, product, serial number, interface descriptors and endpoint layout.
2. **Protocol probing** using safe read-only commands:
   - CI-V read request for the IC-7300;
   - Yaesu identification or state query for the FT-991;
   - Kenwood/TS-2000-compatible identification or state query for the Wolf.

Automatic detection must have a configurable timeout and must never key the transmitter. A manual model selection must be available as a fallback and stored in NVS.

### 3.3 TCI server

- Expose a WebSocket TCI server over Wi-Fi.
- Start with a clearly documented, interoperable subset of TCI focused on transceiver control and telemetry.
- Do not claim support for optional TCI features that are not implemented.
- Version 1 does not transport audio, I/Q, waterfall data, spots or CW macros.
- Support at least one client. Design the session layer so multi-client read-only use can be added later without changing radio drivers.
- Push state changes to the client instead of requiring constant network polling.
- Serialize calls to the physical transceiver because CAT/CI-V is a request/response channel.

Reference specification: `spec/TCI Protocol 2.1.pdf` (Expert Electronics, from
https://github.com/ExpertSDR3/TCI, MIT license in `spec/TCI-LICENSE`). Use it as the
source of truth for TCI command names, arguments and behavior. Key points:

- commands are ASCII `name:arg1,arg2;`, case-insensitive, reserved characters `:` `,` `;`;
- empty arguments are discarded; a set request whose argument cannot be parsed becomes a read request;
- unknown or malformed commands are ignored without reply;
- frequencies and levels are sent as integers;
- on connection the server sends initialization commands (`PROTOCOL`, `DEVICE`, `RECEIVE_ONLY`,
  `TRX_COUNT`, `CHANNELS_COUNT`, `MODULATIONS_LIST`, ...) then `READY;`, then current state;
- S-meter: client sends `RX_SENSORS_ENABLE:true[,30-1000 ms];`, server pushes
  `RX_SENSORS:trx,dBm;` and `RX_CHANNEL_SENSORS:trx,channel,dBm;`;
- `RX_SMETER`, `TX_POWER`, `TX_SWR` are TCI 1.x meters, listed as replaced/reserved in 2.1.

Initial TCI capabilities should cover, where supported by the connected radio:

- server/device identification;
- protocol and readiness information;
- VFO frequency read and write;
- modulation mode read and write;
- RX/TX state and PTT control;
- active VFO;
- split state;
- S-meter/signal strength;
- TX power and SWR telemetry when available;
- capability reporting so the Nest client can disable unsupported controls.

TCI parsing and formatting must be independent from radio-specific CAT/CI-V code.

### 3.4 Local display

The T-Display-S3 screen must show at least:

- firmware/project name and version;
- battery information if available;
- USB state:
  - no device;
  - enumerating;
  - USB connected;
  - CAT interface found;
  - detecting radio;
  - radio connected;
  - unsupported device;
  - USB error;
- detected transceiver model;
- Wi-Fi connection state, SSID and IP address;
- TCI server state and number of connected clients;
- current frequency and mode;
- RX/TX state;
- signal level when supported;
- concise error message when a layer fails.

The display must consume snapshots/events from the central state model. It must not communicate directly with USB or radio drivers.

### 3.5 Wi-Fi and configuration

- Wi-Fi client mode is the normal operating mode.
- Store credentials and settings in ESP32 NVS.
- If no valid configuration exists or connection repeatedly fails, provide a temporary configuration access point and a small local Web page.
- Include mDNS, using a default hostname such as `esp32-tci-server.local`.
- Allow configuration of:
  - Wi-Fi credentials;
  - hostname;
  - TCI listening port;
  - automatic or forced transceiver model;
  - serial speed where relevant;
  - CI-V address;
  - display brightness;
  - telemetry polling rates;
  - PTT safety timeout.
- Avoid logging Wi-Fi credentials or other secrets.

## 4. Safety requirements

PTT is safety-critical.

- Default to RX at boot, reconnect, driver change and error recovery.
- If the active TCI client disconnects while TX is active, immediately request RX.
- Implement a configurable maximum network-controlled TX duration, with a conservative default such as 180 seconds.
- Use a heartbeat/session timeout for remotely initiated TX.
- A parser error, USB error, Wi-Fi loss, watchdog event or task failure must fail safe to RX.
- Never transmit as part of model detection, startup tests or capability discovery.
- Rate-limit CAT commands and reject malformed or out-of-range frequency values.

## 5. Architectural principles

The architecture must be modular so a new transceiver can be added without modifying the TCI server, display, Wi-Fi or USB state machine.

Use dependency inversion and explicit interfaces. Do not scatter radio-specific `if`/`switch` statements throughout the application.

Recommended high-level modules:

```text
src/
  app/
    AppController
    EventBus or typed queues
    SystemState / RigStateStore

  usb/
    UsbHostManager
    UsbDeviceDescriptor
    UsbSerialTransport interface
    CdcAcmTransport
    Cp210xTransport

  rig/
    IRigDriver
    RigCapabilities
    RigState
    RigCommand
    RigDetector
    RigDriverRegistry
    drivers/
      WolfDriver
      Icom7300Driver
      YaesuFt991Driver

  tci/
    TciServer
    TciSession
    TciParser
    TciFormatter
    TciCapabilitiesMapper

  network/
    WifiManager
    MdnsManager
    ConfigurationPortal

  display/
    DisplayController
    DisplayModel
    screens/

  config/
    AppConfig
    NvsConfigStore

  safety/
    PttSafetyManager
    CommandRateLimiter

  diagnostics/
    Logger
    Metrics
```

Exact filenames may be adapted to the chosen framework, but responsibilities and boundaries must remain clear.

## 6. Core interfaces

The implementation should define stable interfaces similar to the following. Exact signatures may evolve, but TCI and display code must depend on abstractions, not concrete radio drivers.

```cpp
enum class RigModel {
    Unknown,
    WolfUa3reo,
    IcomIc7300,
    YaesuFt991
};

enum class RigMode {
    Unknown,
    LSB,
    USB,
    CW,
    CW_R,
    AM,
    FM,
    DATA_L,
    DATA_U,
    RTTY,
    RTTY_R
};

struct RigCapabilities {
    bool canSetFrequency;
    bool canSetMode;
    bool canControlPtt;
    bool hasSplit;
    bool hasSignalStrength;
    bool hasTxPower;
    bool hasSWR;
    bool hasVfoA;
    bool hasVfoB;
};

struct RigState {
    RigModel model;
    bool connected;
    uint64_t frequencyHz;
    RigMode mode;
    bool transmitting;
    bool split;
    std::optional<float> signalDbm;
    std::optional<float> signalRaw;
    std::optional<float> txPowerWatts;
    std::optional<float> swr;
};

class IUsbSerialTransport {
public:
    virtual ~IUsbSerialTransport() = default;
    virtual bool open() = 0;
    virtual void close() = 0;
    virtual size_t write(const uint8_t* data, size_t length) = 0;
    virtual int read(uint8_t* data, size_t maximum, uint32_t timeoutMs) = 0;
    virtual bool configure(uint32_t baud, uint8_t dataBits,
                           uint8_t stopBits, uint8_t parity) = 0;
};

class IRigDriver {
public:
    virtual ~IRigDriver() = default;
    virtual RigModel model() const = 0;
    virtual bool probe() = 0;
    virtual RigCapabilities capabilities() const = 0;
    virtual bool refreshState(RigState& state) = 0;
    virtual bool setFrequency(uint64_t hz) = 0;
    virtual bool setMode(RigMode mode) = 0;
    virtual bool setPtt(bool enabled) = 0;
};
```

Drivers may expose additional optional operations, but the common interface should remain small. Prefer capability objects or optional feature interfaces over a very large base class.

## 7. Concurrency and data flow

Use FreeRTOS tasks, queues and synchronization deliberately.

Recommended logical tasks:

- USB host/event task;
- serialized rig command worker;
- Wi-Fi/network task;
- TCI WebSocket server task;
- display task;
- supervision/PTT safety task.

Data flow:

```text
USB events -> UsbHostManager -> RigDetector -> selected IRigDriver
                                              |
TCI command -> validated RigCommand queue -> rig worker -> driver -> USB
                                              |
                                  central RigStateStore
                                      |              |
                               TCI notifications   display
```

Rules:

- Only the rig worker may perform request/response transactions with the radio.
- State updates must be atomic or protected by an appropriate lock/snapshot mechanism.
- The display must never block USB or TCI processing.
- Avoid dynamic allocation in high-frequency paths where practical.
- Explicitly handle partial serial frames, delayed replies, unsolicited messages, timeouts and reconnects.

## 8. Polling strategy

Use event/unsolicited updates where supported, otherwise configurable polling.

Reasonable initial targets:

- frequency, mode and RX/TX: 2 to 5 Hz if polling is necessary;
- S-meter: 5 to 10 Hz;
- TX power and SWR: about 5 Hz only while transmitting;
- slow telemetry such as voltage or temperature: about 1 Hz.

The scheduler must account for serial speed and avoid starving interactive commands from the TCI client. User commands have higher priority than background telemetry polling.

## 9. Development approach

Use PlatformIO unless an ESP-IDF-only feature makes that impractical. ESP-IDF APIs may be used from a PlatformIO ESP-IDF project. Prefer ESP-IDF for USB Host, FreeRTOS, Wi-Fi and NVS rather than hiding critical behavior behind opaque Arduino wrappers.

The repository should include:

- `CONTEXT.md` — this document;
- `README.md` — build, flash, wiring and usage instructions;
- `platformio.ini` or the selected ESP-IDF project files;
- modular source and include directories;
- host-side unit tests for protocol parsers and formatters where possible;
- sample or recorded CAT/CI-V frames for tests;
- a concise architecture document or ADRs for important decisions;
- license information for all third-party dependencies.

## 10. Testing expectations

At minimum, test:

- TCI command parsing and generation;
- fragmented and concatenated WebSocket text commands;
- CI-V framing, BCD frequency conversion and address validation;
- Yaesu CAT framing and response parsing;
- Wolf/TS-2000 response parsing;
- USB disconnect/reconnect state transitions;
- radio detection timeouts and fallback selection;
- capability mapping;
- PTT watchdog and fail-safe RX behavior;
- invalid frequency/mode requests;
- telemetry conversion without inventing precision or units.

Use mocks/fakes for `IUsbSerialTransport` and `IRigDriver` so most logic can be tested without physical hardware.

## 11. Version 1 scope

Version 1 should remain deliberately small:

1. Boot the T-Display-S3 and show status on the screen.
2. Connect to configured Wi-Fi and expose an mDNS hostname.
3. Start a WebSocket server with a minimal TCI handshake.
4. Initialize USB Host and display USB events.
5. Support one transceiver first, preferably the IC-7300 because CI-V responses identify the protocol unambiguously.
6. Expose frequency, mode, RX/TX and S-meter through TCI.
7. Implement safe PTT behavior.
8. Add Wolf and FT-991 as separate drivers without changing the TCI layer.

Do not implement audio or I/Q in version 1.

## 12. Definition of done for the first milestone

The first milestone is complete when:

- the firmware builds and flashes on the LILYGO T-Display-S3;
- the display shows boot, USB, Wi-Fi and TCI states;
- the IC-7300 can be detected through USB Host;
- frequency and mode changes made on the radio are reflected to a connected TCI client;
- a valid TCI command can change frequency and mode on the radio;
- S-meter telemetry is published when available;
- USB removal and reinsertion recover without rebooting;
- loss of the TCI client while transmitting forces RX;
- adding a stub fourth radio requires only a new driver registration and no changes to TCI, display or Wi-Fi modules.

## 13. Guidance for GitHub Copilot

When generating or modifying code:

- Read this file before proposing an implementation.
- Preserve the module boundaries described here.
- Do not invent hardware pin assignments, USB VID/PID values, TCI syntax or CAT commands. Mark unknown values clearly and request verification from official documentation or existing source files.
- Do not claim complete TCI compatibility. Track the supported subset explicitly.
- Prefer small, reviewable commits and compilable increments.
- Include robust error handling and meaningful logs without leaking credentials.
- Keep transceiver-specific behavior inside its driver.
- Add tests when adding parsers, protocol mappings or safety behavior.
- Never implement PTT without timeout and disconnect fail-safe handling.
