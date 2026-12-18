# pLED for Pico 2 W

pLED serves a local lighting console over Wi-Fi. Apply activates a validated layout in RAM. Save commits the active layout to LittleFS. The first boot with no usable LED settings leaves the outputs inactive. Add an output, enter a descriptive output name, select its pins and pixel count, then Apply. Save restores that layout on subsequent boots.

## Build and verify

Use the repository submodule revisions, Raspberry Pi Pico SDK 2.3.1, the extension's Arm GNU 15.2 toolchain, CMake, Ninja, Python 3.9+, Node 24 and npm. The host tests require a native C++23 compiler with `std::expected` support. Formatting and cross-target linting were exercised with LLVM 23. Keep firmware and native build trees separate.

```sh
git submodule update --init --recursive
npm ci
cmake -S . -B build/debug -G Ninja -DPICO_BOARD=pico2_w -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug --target check
cmake -S . -B build/release -G Ninja -DPICO_BOARD=pico2_w -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --target verify-firmware
```

The existing VS Code extension supplies SDK and toolchain locations. Outside that environment set `PICO_SDK_PATH` and `PICO_TOOLCHAIN_PATH` and install the matching PIO assembler and picotool. CMake invokes strict tsc, bundles TypeScript with Rolldown, minifies CSS with Lightning CSS, and embeds both identity and gzip assets. The browser uses assets from the Pico. Production and test dependencies are pinned in the npm lockfile. Happy DOM exercises the browser controls in Vitest.

```sh
cmake -S tests -B build/host -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug
cmake --build build/host --config Debug
ctest --test-dir build/host -C Debug --output-on-failure --no-tests=error
cmake -S tests -B build/sanitize -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DPLED_SANITIZERS=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build/sanitize
ctest --test-dir build/sanitize --output-on-failure
```

clangd reads the firmware compilation database from the extension's `build` directory and the test database from `build/host`. The standalone Ninja host configuration above supplies the GoogleTest and fake SDK include paths. Firmware lint checks source files and headers for direct dependencies. The SDK selects the board header through `pico.h`, supplies GPIO and clock selectors through the peripheral headers, and initializes the wireless driver through `pico/cyw43_arch.h`.

For Windows Clang sanitizer builds, add the directory printed by `clang --print-resource-dir` with `/lib/windows` appended to PATH for both build and test discovery. Use `format` to rewrite formatting. The `format-check`, `lint`, `web-typecheck`, `web-test`, `test-native` and `verify-firmware` CMake targets perform their named checks. `check` runs them together. The firmware check compares each ARM-S UF2 page to the linked binary and verifies the actual linker region in the map.

## Installation and recovery

The legacy filesystem began at flash offset 0x200000. The new filesystem starts at 0x333000 and spans 205 sectors. A firmware update alone cannot migrate that layout. Before installing on a used board, export needed records under the old layout, back up and verify the complete 4 MiB flash, and retain the matching legacy firmware. Existing browser planner exports use a different schema. Use them as wiring references when recreating a layout.

With the owner's authorization, hold BOOTSEL while connecting USB, then copy the verified `pled.uf2` to the boot drive. On a blank board, initialize storage over the normal USB serial port with the explicit confirmation in the provisioning guide. A corrupt mount stays unavailable until deliberate recovery. A failed settings load leaves the outputs inactive. An invalid credential record leaves USB provisioning available. Back up data before any recovery that erases flash. [USB provisioning and recovery](USB_PROVISIONING.md)

## Wiring and power

Use GPIO numbers for signals. The header diagram shows the corresponding physical pin and its connection role. Use one signal for a discrete LED or switched strip, three channels for RGB and four for RGBW. A non-addressable output has one logical pixel. Parallel copies share its control signals and animation. Addressable strips can share a stream through suitable distribution, or daisy-chain through data-out to data-in. Only the latter gives successive pixel indices.

Use a resistor or current driver for each bare LED channel. Use suitable external switching circuitry for strips and high-current loads. Set active-low for a driver whose inactive level is high. Select the physical channel order of the installed addressable part. APA102 has RGB color and a fixed full-scale protocol brightness field. Its data and clock pins are independently assignable. Verify 3.3 V logic compatibility, add level conversion where needed and connect signal grounds. Hardware pulls and driver enables must also establish a safe state while the Pico resets.

The calculator includes 38 explicitly estimated profiles. Override voltage, per-channel or per-unit current, power, quantities and path capacities from the actual part ratings. For a profile with combined full-pixel current, use one rated current unit per pixel. A bare RGB profile specifies current per die. Physical copies multiply worst-case demand. Static estimates use configured intensity. Animated estimates use peak configured brightness. Regulator conversion, Pico/Wi-Fi reserve and wiring headroom are included when comparing upstream capacity. The device checks the same supplied power model before Apply.

USB mode permits VBUS and 3V3 loads within the entered path budget. Shared mode counts the external LED branch and the Pico branch against one source. Dedicated mode budgets independent LED supplies separately from USB. With multiple independent supplies, assign each load to its actual supply. Never count one PSU twice. The USB planning cap is 500 mA before headroom. Direct GPIO planning caps are 4 mA per signal and 32 mA combined. These are conservative software limits. Verify the real source, regulator, connector, cable, switch, thermal limits and LED idle current. For simultaneous USB and external power, use the board's documented isolation arrangements to prevent backfeeding. [Pico 2 W datasheet, sections 2.1 and 3.5](https://datasheets.raspberrypi.com/picow/pico-2-w-datasheet.pdf)

## Network time

On boot, the first usable Wi-Fi connection starts an asynchronous SNTP request to `pool.ntp.org` over UDP port 123. After each successful response lwIP schedules the next request in five minutes and handles retries after failures. `NtpClient::instance().unix_time_us()` returns an empty optional until the first sample, then returns UTC microseconds since the Unix epoch. Between samples it advances from the Pico’s monotonic timer, including during Wi-Fi outages. A reboot requires a fresh sample.

## LED power schedules

Under **Global power schedule**, select the timezone where the LEDs are installed. Choose **Use output schedules** to give each output its own policy, or choose **Always on**, **Always off**, or **Daily window** to override all outputs. Apply activates the edits. Save keeps them across reboots.

For example, select `America/New_York` and enter 20:00 to 00:00. The LEDs turn on at 8 PM local time in both summer and winter and turn off at midnight. Windows include their starting minute and exclude their ending minute. During a forward clock change, skipped local minutes never occur. During a backward change, repeated minutes follow the schedule both times. A scheduled output stays dark until the first UTC sample after boot. The browser preview uses the computer’s clock.

The Pico and editor use the same bundled timezone rules. Schedules run with the editor closed and continue across leap days and clock changes. A future government rule change requires a firmware update containing revised timezone data. [Dataset maintenance and physical tests](LED_SCHEDULING_PLAN.md)

A complete configuration for an active-low LED scheduled from 8 PM to midnight is included in the shared test fixtures. [Scheduled output example](tests/fixtures/scheduled.json)

## LAN API

Use the board's numeric IPv4 address from USB diagnostics or the router's DHCP table. HTTP/1.1 with one request per connection is supported. This service trusts clients on the local LAN. It has no login or transport encryption. Keep it off public networks. State changes require POST, an explicit Content-Length, `Content-Type: application/json` and `X-PLED: 1`. Host must match the local address. When present, Origin must match the local HTTP origin. The server omits CORS grants and rejects transfer encoding and ambiguous framing.

| Method | Path                 | Input and result                                                                                                                                                          |
| ------ | -------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| GET    | /api/v1/capabilities | Limits, available bus count, GPIO/PWM reservation masks, physical pin mapping and saved state                                                                             |
| GET    | /api/v1/config       | Active version-one LED document                                                                                                                                           |
| POST   | /api/v1/apply        | Complete candidate LED document. Returns 200 with `{"status":"applied"}` after activation succeeds                                                                        |
| POST   | /api/v1/save         | Exact active document bytes from GET or the last successful Apply. Returns `{"status":"saved"}` after checked write, sync, close and rename. A stale snapshot returns 409 |

Errors contain a stable `code`, a `path` and a `message`. A conflicting GPIO, overlapping region or invalid schema returns 422. A malformed request returns 400, rejected origin or host 403, unsupported method 405, oversized body 413, unacceptable content type 415 and oversized headers 431. A busy Apply returns 409. Storage or activation failure returns 503. Fetch the active state after an interrupted response before retrying. No HTTP route exposes Wi-Fi settings.

## Configuration schema

The top-level fields are `version` (1), `brightness` (0–255), `outputs`, `regions` and optional `power`, `timeZone` (default `UTC`) and `globalSchedule` (default `{"mode":"device"}`). Unknown or duplicate fields are rejected. Numbers use unsigned integer literals. A complete importable example is shared with the firmware and UI tests. [Previous-version import example](tests/fixtures/legacy.json)

| Output field     | Accepted values                                                                                   |
| ---------------- | ------------------------------------------------------------------------------------------------- |
| name             | Optional UTF-8 string up to 48 bytes                                                              |
| protocol         | single, strip, rgb, rgbw, ws2812, sk6812 or apa102                                                |
| drive, activeLow | pwm or digital, plus a boolean polarity. Addressable protocols require digital and false          |
| pins             | GPIO numbers in intensity, RGB, RGBW, data or data/clock order according to protocol              |
| order            | Empty string for ordinary channels. A permutation of RGB for WS2812B/APA102 or RGBW for SK6812    |
| count, copies    | Logical pixels on this bus and physically parallel copies (1–255). Ordinary channels have count 1 |
| schedule         | Optional power policy. Defaults to `{"mode":"on"}`                                                |
| effect           | Animation object described below                                                                  |

For a daily policy, supply distinct local minutes from 0 through 1439, for example `{"mode":"daily","onMinute":1200,"offMinute":0}`. Manual policies use only `mode`. Both levels accept `on`, `off` and `daily`. Only the global level accepts `device`. The capabilities field `scheduling` indicates support.

An effect requires `kind` and `color`. Colors are four bytes in R,G,B,W order. Single-channel hardware uses R. Each effect can set `brightness` (default 255). Animated effects loop continuously over `period` milliseconds (1–60000, default 1000). A fade interpolates to `target` and back. Blink uses half-period on/off. Rainbow cycles through six hues. Chase uses `trail` (0–255) as the brightness factor for successive trailing pixels, up to 16 positions. Sequence interpolates cyclically through 1–8 equally spaced RGBW colors in `steps`. The editor shows one numbered card for each color. For sequences, Color 1 is the first rendered keyframe. Older `legacy` effects load as a dim red chase. Older duration and repeat fields are accepted and ignored.

Choose **Whole output** to edit the default effect. **Add segment** selects the first available pixel. Change First pixel and Segment length to set its range. Select a segment to edit it again, or select a preview pixel to give that pixel its own effect.

Regions contain an `output` index, zero-based `first` index, positive `count`, boolean `individual` and an `effect`. Individual overrides always have count 1. Pixel overrides take priority over segments, which take priority over the output effect. Same-level ranges cannot overlap. Moving effects use indices local to the selected region. Brightness scales each channel first by effect brightness, then global brightness, with rounding to the nearest byte at each step. A successful Apply starts a new monotonic epoch for all effects. A Wi-Fi reconnect retains that epoch.

The optional power object has `mode` (usb/shared/dedicated), `inputMv`, `inputMa`, `pathMa`, `externalMv`, `externalMa`, `externalPathMa`, `regulatorMa`, `reserveMa`, `efficiency` and `margin` (integer percentages), plus a `loads` array aligned with outputs. Each load has `rail` (vbus/3v3/external), `mv`, `unitMa`, `unitsMilli` (thousandths of a unit, per copy), `channels`, `bare` and `direct`. For dedicated circuits, optional `additional` holds up to three separate supplies with `mv`, `ma` and `pathMa`. A load's optional `supply` selects zero for the primary or 1–3 for an additional supply. Omitting power means the firmware has no installation-specific electrical data to assess.

## Ownership and operating limits

The main loop owns the application, LED driver, configuration transaction, flash volume, Wi-Fi state machine, serial framer and HTTP connection slots. The SDK polling architecture delivers lwIP callbacks on the main core. Receive callbacks only validate framing, copy bounded bytes and acknowledge/free the pbuf. Parsing configuration, changing GPIO, associating Wi-Fi and committing flash run outside these callbacks. Core 1 is unused. Flash erase/program uses SDK safe execution and a RAM page for programming. A Save or provisioning commit can pause rendering during flash operations. [Pico SDK flash execution](https://www.raspberrypi.com/documentation/pico-sdk/high_level.html#group_pico_flash)

| Resource                | Budget                                                                                                                                                                                                                 |
| ----------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Outputs and animation   | 8 outputs, 128 total logical pixels, 32 regions, 8 keyframes per sequence                                                                                                                                              |
| Protocol resources      | Up to 4 permanently reserved PIO2 state-machine/DMA pairs, reduced to actual availability. Three PIO programs use 10 instructions. PWM shares a fixed 1 kHz frequency, with alias checks and exclusive slice ownership |
| Frames                  | 132 words per reserved bus. DMA owns the source until completion. The scheduler waits for FIFO drain and another 400 µs before reuse or release                                                                        |
| Network                 | Three connection slots, 2 KiB header limit, 32 headers, 16 KiB maximum body and ten-second lifetime per client. lwIP has a separate 24 KiB heap plus fixed pools                                                       |
| Parsing and replacement | 1,024 nodes, nesting depth 8, 8 KiB decoded string pool, 64 bytes per value string, 24 per key. Two raw configuration snapshots and separate parsed active, pending and staging layouts bound replacement peaks        |
| USB                     | 512 bytes per line, one candidate, 64 received bytes per loop; five-second framing and 30-second association deadlines                                                                                                 |
| Flash and stack         | Firmware limit 0x333000; 205 LittleFS sectors. Linker reserves 16 KiB for core 0's stack separately from the main heap                                                                                                 |
| Frame rate              | 50 Hz target, measured from elapsed microseconds. The longest single-wire transfer is about 5.12 ms for 128 RGBW pixels at 800 kbit/s before reset                                                                     |

To add a driver, extend the protocol geometry, validation, frame encoding and Pico adapter, then add its UI capabilities and golden frames. To add an effect, extend the portable elapsed-time renderer, bounds validation, editor/preview and time-boundary tests. The application publishes a candidate only after validating it, blanking the previous buses, waiting for transfers to drain and activating the new outputs. On activation failure it attempts to restore the previous hardware mapping. If restoration fails, it reports failure and publishes an inactive layout.

See the implementation report for measured binary sizes, tests and physical checks. [Implementation and verification](IMPLEMENTATION.md)
