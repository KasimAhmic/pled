# pLED

Generic, configurable LED controller firmware for the Raspberry Pi Pico 2 W, supporting multiple LED types, hardware output protocols, animation effects, a locally hosted web interface, and persistent configuration.

## Implementation instructions

- Treat the following acceptance criteria as requirements, not merely suggestions.
- Inspect the existing repository, build configuration, dependencies, and firmware before making changes. Implement directly in the existing project structure and reuse proven implementations where appropriate.
- Implement incrementally in buildable, testable stages. Do not leave placeholders, simulated firmware features, or partially implemented behavior presented as complete.
- Prioritize correctness, memory safety, predictable resource usage, and electrical safety over convenience or premature optimization.
- Make reasonable, conservative implementation decisions where requirements are unambiguous. Document assumptions and unresolved tradeoffs. Normal source refactoring is authorized; obtain approval before destructive operations on physical hardware, erasure of existing persisted data, or material changes in scope. Use Git for source rollback rather than maintaining duplicate implementations.

## Acceptance criteria

### 1. Supported LED hardware

The firmware must support the following independently configurable output types:

| LED type | Control method |
| --- | --- |
| Single-color discrete LED | GPIO on/off or hardware PWM |
| Non-addressable single-color strip | GPIO-controlled switching or hardware PWM |
| Non-addressable RGB LED or strip | Independent GPIO/PWM channels for red, green, and blue |
| Non-addressable RGBW LED or strip | Independent GPIO/PWM channels for red, green, blue, and white |
| Addressable RGB LED or strip | WS2812B-compatible single-wire protocol |
| Addressable RGBW LED or strip | SK6812 RGBW-compatible single-wire protocol |
| Addressable RGB LED or strip | APA102-compatible clocked protocol |

- Support individual LEDs as well as strips containing multiple physical LEDs.
- Support active-high and active-low outputs where appropriate, including common-anode and common-cathode wiring through suitable circuitry.
- Support configurable channel order for addressable devices when required by the chipset.
- Treat a dedicated white channel as distinct from RGB-generated white.
- Do not imply that all LED chipsets support all channel counts or protocols. APA102 support is RGB; its brightness field is not a white channel.
- Additional chipsets should be implementable without redesigning unrelated components.

### 2. GPIO, PWM, protocols, and hardware resource allocation

- Permit the user to assign exposed Pico 2 W GPIO pins dynamically at runtime. Do not hardcode LED pin assignments.
- Use hardware PWM for dimmable non-addressable outputs, PIO for timing-sensitive single-wire protocols, and SPI or PIO for APA102-compatible outputs, as appropriate.
- Implement chipset-specific framing, timing, latch/reset periods, channel ordering, and initialization requirements. Do not rely on CPU timing loops for timing-sensitive signaling.
- Distinguish physical header pin numbers from GPIO identifiers. Use a single, authoritative mapping of GPIO capabilities and reserved pins.
- Validate pin assignments against actual board capabilities, existing peripheral allocations, PWM slice/channel aliasing, shared PWM frequency constraints, available PIO state machines and instruction memory, SPI controllers, DMA channels (if used), and other relevant resources.
- Reject incompatible assignments and resource exhaustion before activating a configuration. Never silently reconfigure a peripheral already owned by another component.
- Support explicitly grouped or mirrored outputs:
  - Non-addressable loads may share a control signal only when they intentionally use identical output behavior and suitable driver circuitry.
  - Multiple addressable strips may mirror the same compatible data stream when physically wired in parallel, with suitable signal distribution. They cannot be independently addressed through that shared signal.
  - A daisy-chained addressable strip uses one logical bus with individually addressable pixel indices or non-overlapping segments.
  - Reject conflicting pin assignments, overlapping segments, and incompatible protocol combinations.
- Initialize outputs to their inactive state, accounting for polarity. When changing or removing outputs, stop their activity and safely release their resources where applicable. For removed addressable outputs, transmit an off frame before releasing the bus where possible.
- Keep LED power sources distinct from GPIO control signals. GPIO is not a general-purpose high-current power output.

### 3. Animation engine

Support at least the following effects:

- Static color.
- Blink/flash.
- Color transition/fade.
- Rainbow/color cycling.
- Moving/chasing effects with configurable trailing brightness.
- Custom user-defined animations using a bounded, declarative sequence of keyframes or effect steps. Arbitrary executable scripts are out of scope.

Each applicable effect must support configurable speed, brightness, color, duration, and repeat behavior.

- Support effect configuration per independent output and per individually addressable pixel, including groups/segments of pixels.
- Non-addressable LEDs sharing a physical control signal must share its effective animation; do not offer independent control that the wiring cannot provide.
- Define the precedence of group-level and pixel-level settings, how global brightness combines with channel intensity, and the behavior when an effect is replaced or reset.
- Use elapsed time rather than loop iteration counts so animation speed is independent of CPU load.
- Use a monotonic time source and correctly handle any relevant counter wraparound. Avoid drift from repeatedly accumulating timing errors.
- Bounds-check indices, interpolation inputs, channel values, brightness, and division/modulo operands. Handle zero-length and single-element configurations explicitly.
- Run effects concurrently without arbitrary delays or busy-waiting in the main application loop. Hardware output scheduling must be bounded and must not interrupt another frame incorrectly or invalidate an in-flight buffer.
- The rendering logic must be deterministic and independently unit-testable using a controllable clock.

### 4. Web interface

Provide a responsive, dark, techno-inspired interface served directly by the Pico over Wi-Fi. Use the existing UI as a visual and functional reference.

#### 4.1 Configuration and control

- Implement the interface using HTML, CSS, and strict TypeScript. Prefer a lightweight, dependency-minimal implementation.
- Allow users to add, edit, duplicate, and remove LED outputs, select their type/protocol, and configure quantities within the device's supported limits.
- Allow configuration of pin assignments, channel order, polarity, color, white intensity (where applicable), brightness, and animation parameters.
- Provide per-pixel color and effect editing for addressable outputs, along with group/segment controls.
- Depict the Pico 2 W header, LED types, connection roles, and physical/logical LED layout. Clearly distinguish GPIO, ground, and power pins; disable unavailable selections and explain conflicts.
- Show a visual preview of configured colors and effects without requiring a connection to the firmware solely for preview rendering.
- Provide separate actions:
  - **Apply:** validate and activate the configuration in volatile memory without writing to flash.
  - **Save:** persist the currently active configuration to LittleFS. Clearly indicate if unapplied edits exist or if saving fails.
- Display clear dirty, applied, saved, disconnected, and error states. A failed request must not be presented as successful.
- Fetch the active configuration and device capabilities from the firmware. Validate the UI against those capabilities rather than assuming unlimited hardware or memory.
- Support JSON import/export with a versioned configuration schema. Validate imported data just as strictly as manually entered settings.
- Keep firmware and UI schema definitions synchronized, and provide compatibility tests.

#### 4.2 Wiring and power calculator

- Preserve and improve the power calculator from the existing UI.
- Distinguish USB-only operation (VBUS, 3V3(OUT), and low-current GPIO-controlled loads), one shared external supply, and a separately powered LED circuit.
- Support user-entered supply voltage/current, LED voltage/current or power consumption, channel counts, quantities, and applicable supply/regulator limitations.
- Provide a catalog of at least 24 commonly encountered LED products or chipset/strip profiles, with cited specifications or explicitly labeled estimates. Allow manual overrides.
- Calculate both estimated configured consumption and conservative maximum consumption, with appropriate margin for the Pico/Wi-Fi load, regulator efficiency, and wiring.
- Account for shared supply budgets rather than counting the same current capacity multiple times. Distinguish rail current from GPIO drive current and check per-pin and aggregate limits.
- Show voltage incompatibilities, need for current-limiting resistors, external switching/driver circuitry, common ground, and logic-level conversion when required. Explain that VBUS availability depends on the chosen power topology and avoid USB backfeeding.
- Base hardware limits on the applicable board/device documentation. Do not treat a PSU's rated current as proof that a Pico header, regulator, USB source, cable, or GPIO can safely deliver it.
- Reject known invalid electrical configurations and clearly flag unknown or estimated limits. The calculator is guidance, not a measurement, fuse, or substitute for suitable circuitry.

#### 4.3 Frontend build

- Keep HTML, CSS, and TypeScript in separate, organized source files.
- Type-check with the TypeScript compiler (tsc), using strict mode and appropriate unchecked-index checks. Avoid any and unchecked type assertions unless justified at a validated boundary.
- Transpile TypeScript to browser-compatible JavaScript and minify production assets.
- Compress production assets with gzip at build time and embed them into the firmware. Serve correct Content-Type and Content-Encoding headers; account for client encoding support.
- The UI must operate without Internet access, external CDNs, or runtime package downloads.
- Use reproducible, pinned frontend dependencies and automate asset generation through CMake.

### 5. C++ architecture and language requirements

- Use C++23 and the Raspberry Pi Pico C/C++ SDK.
- Use object-oriented design where it provides a meaningful abstraction. Separate hardware drivers, output allocation, animation rendering, configuration, validation, persistence, networking, and application orchestration.
- Define narrow interfaces for interchangeable LED drivers, effects, storage, time, and other hardware-dependent functionality. Prefer composition over unnecessarily deep inheritance. Use compile-time polymorphism or value types where more appropriate.
- Use dependency injection to provide dependencies explicitly. Avoid mutable global state and singletons except where mandated by the SDK; isolate such exceptions.
- Keep domain logic independent of Pico-specific APIs where practical so it can be tested natively on a development machine.
- Prefer standard library containers and algorithms, strong types, scoped enumerations, constexpr, std::span, std::string_view, std::optional, and std::expected where appropriate and supported by the selected toolchain.
- Use explicit initialization, const-correctness, clear ownership semantics, and [[nodiscard]] for results that must be handled.
- Check all fallible operations. Propagate meaningful errors rather than ignoring return codes. Use noexcept only when the implementation genuinely cannot propagate an exception.
- Do not introduce heavyweight runtime dependencies, an RTOS, or extra abstraction layers without a demonstrated need.

### 6. Memory safety, correctness, and undefined behavior

These are mandatory implementation requirements for all handwritten C++ code, including existing classes retained or refactored during implementation.

#### 6.1 Ownership and lifetime

- Use RAII to manage memory and non-memory resources, including files, PIO state machines, DMA channels, network connections, locks, and other owned resources.
- Prefer values, references, and fixed-capacity containers. Use std::unique_ptr when dynamic ownership is necessary; use std::shared_ptr only when genuinely shared ownership is justified.
- Do not use owning raw pointers or manually pair new/delete or malloc/free in application code.
- Borrowed raw pointers are permitted at SDK/C-library boundaries or where technically necessary. Explicitly establish nullability, lifetime, size, and ownership. Wrap unsafe APIs where practical.
- Ensure callback contexts, std::span, std::string_view, and data passed to DMA/network/PIO operations remain valid for the entire period they may be accessed.
- Prevent accidental copying of resource-owning objects. Implement or delete move/copy operations according to actual ownership semantics.
- Cancel or detach callbacks before releasing the objects they reference.

#### 6.2 Bounds and arithmetic

- Never access a buffer, array, string, or container outside its valid range. Validate offsets and lengths before pointer arithmetic, indexing, copying, parsing, or allocation.
- Validate and perform checked arithmetic for externally influenced sizes, offsets, counts, multiplication, addition, rounding, and conversions before narrowing or use.
- Explicitly prevent signed integer overflow, invalid shifts, division by zero, and unintended unsigned underflow/wraparound. Intentional modular arithmetic must be documented.
- Do not read uninitialized values, dereference null/dangling pointers, violate alignment or object lifetime rules, or depend on invalid type-punning, strict-aliasing violations, or unspecified evaluation order.
- Do not rely on assertions for validation of external input; correctness must hold in Release builds.
- Treat all compiler diagnostics involving potential undefined behavior as defects until investigated and resolved.

#### 6.3 Allocation and resource budgets

- Avoid dynamic allocation in animation rendering, interrupt callbacks, and other frequently executed or timing-critical paths.
- Prefer fixed-size buffers or preallocated, bounded storage. Permit controlled dynamic allocation for variable-size configuration and initialization where justified.
- Do not place large buffers on the stack simply to avoid the heap. Establish and document stack, static memory, heap, network buffer, configuration, and LED frame budgets.
- Publish enforceable maximums for outputs, logical LEDs/pixels, keyframes, strings, request sizes, and simultaneous clients based on measured or conservatively calculated resource usage.
- Reject operations that exceed those limits before allocating, modifying active state, or reserving hardware resources. Account for transient peak usage during configuration replacement.
- Demonstrate that repeated edits, connection/disconnection cycles, and failed requests do not leak resources or permit unbounded memory growth.

#### 6.4 Concurrency

- Define ownership of shared mutable state and the execution context of every callback (main loop, interrupt, core, or lwIP background context).
- Use appropriate SDK synchronization, atomics, or bounded queues as necessary. Volatile is not a synchronization mechanism.
- Avoid data races, deadlocks, inconsistent configuration snapshots, and blocking or flash operations in inappropriate callback/interrupt contexts.
- Respect lwIP and CYW43 thread-safety requirements. Do not call their APIs from unsupported contexts.
- Validate and stage a complete configuration before publishing it. Apply changes atomically from the application's perspective, or explicitly roll back and report an error if activation fails. Invalid requests must not change the active configuration, hardware, or persisted state.

### 7. HTTP API and input validation

- Expose a documented, versioned HTTP API supporting capability discovery, configuration retrieval, application, and persistence. The API must be authoritative; frontend validation is only a convenience.
- Treat data from HTTP, configuration imports, and LittleFS as untrusted.
- Enforce strict, fail-fast validation in a clear sequence:
  1. Check permitted method, route, content type, framing, and size limits.
  2. Parse a complete request using a bounded, well-tested parser; handle fragmented TCP/request bodies correctly.
  3. Validate schema version, required fields, exact types, supported enumerations, and unknown or ambiguous fields, including duplicate keys.
  4. Validate numeric ranges, finite floating-point values, lengths, indices, counts, and checked arithmetic.
  5. Validate cross-field constraints, hardware availability, electrical rules that can be determined from the supplied data, and total resource budgets.
  6. Only then prepare and commit the operation.
- Abort at the first invalid condition without continuing to process untrusted input. Each validation stage must have bounded time and memory usage; avoid pathological nested parsing or quadratic work where practical.
- Reject invalid data rather than silently truncating, coercing, or correcting it, unless the schema explicitly documents normalization.
- Escape untrusted text for its destination context; do not use blanket string sanitization as a substitute for schema validation or safe DOM APIs.
- Return appropriate HTTP status codes and structured errors with a stable error code, relevant field/path, and actionable message. Do not expose secrets, raw memory, or internal diagnostics to clients.
- Limit headers, request bodies, JSON nesting, open connections, queued work, and request lifetime. Handle malformed, incomplete, oversized, and slow requests safely.
- Protect state-changing operations against unintended cross-origin requests. Keep mutation endpoints off GET, require the intended content type, implement a deliberate same-origin/CSRF policy, and do not enable unrestricted CORS.
- Assume HTTP is local-network-only unless authentication and transport security are explicitly implemented. Document this trust model; do not expose the service directly to the Internet.
- Keep credentials out of committed source, generated public assets, configuration exports, and logs. Wi-Fi credentials must be provisioned through the USB serial interface described below; do not expose an HTTP endpoint for reading or changing Wi-Fi passwords.

### 8. Configuration persistence and flash safety

- Use the existing LittleFS integration as a starting point for non-volatile storage.
- Reserve approximately the first 80% of the Pico 2 W's 4 MiB QSPI flash for firmware (including embedded UI assets) and the remaining 20% for LittleFS. This is flash, not immutable boot ROM.
- Sector-align the boundary; derive the geometry from a consistent board-specific definition shared by the linker configuration and block-device implementation. For 4 MiB and 4 KiB erase sectors, one suitable boundary is offset 0x333000 (819 firmware sectors, 205 filesystem sectors).
- Enforce the firmware boundary at link time. Also verify at runtime that filesystem accesses cannot overlap the firmware, exceed the device's physical flash capacity, or violate erase/program alignment.
- Update the existing linker configuration and LittleFS geometry in place. The current filesystem offset differs from the proposed 80/20 boundary; do not imply that existing data can be preserved across a changed partition layout. Document backup, migration, and first-install behavior. Git can restore source code, but cannot restore data overwritten on physical flash. Do not flash an existing Pico or erase persisted data without explicit authorization.
- Use the SDK's safe flash execution facilities and applicable multicore/interrupt coordination. Ensure memory needed during flash programming is accessible safely; serialize LittleFS access and keep flash operations out of inappropriate network/interrupt callbacks.
- Version the persisted schema. On startup, validate saved data before activating it and use safe defaults if no usable configuration exists.
- Save updates using a power-loss-tolerant approach appropriate for LittleFS, including checked write, sync/close, and atomic replacement behavior. Preserve the previous valid configuration if interrupted or if a save fails.
- Do not unconditionally format on mount failure or corruption. Distinguish explicitly confirmed initialization/recovery from ordinary errors and document how a blank filesystem is provisioned.
- Do not write settings repeatedly during rendering or while the user adjusts controls. Only persist on an explicit Save or other documented maintenance operation.
- Verify saved configurations across reboot and demonstrate recovery from invalid, obsolete, and interrupted writes.

### 9. USB serial Wi-Fi provisioning

Implement firmware-side Wi-Fi provisioning over the Pico's USB CDC serial interface during normal firmware operation, without requiring BOOTSEL mode, an existing network connection, a firmware rebuild, or hardcoded credentials.

- Enable provisioning when the device has no valid saved Wi-Fi credentials, and support deliberate USB-only re-provisioning of an already configured device. Document the activation and authorization policy; treat local USB access as the provisioning trust boundary, and do not expose the provisioning channel through the network.
- Define and document a small, versioned, machine-readable serial protocol that a future host application can implement. Use bounded, newline-delimited UTF-8 JSON messages with an explicit command, protocol version, SSID, and password. Support the Wi-Fi authentication mode(s) documented by the firmware and allow valid credential characters without silent truncation or alteration. Document the exact framing, schema, supported authentication modes, and limits.
- Example request (illustrative wire format; finalize and document the exact schema):

  ```json
  {"version":1,"command":"wifi.configure","ssid":"ExampleNetwork","password":"example-password"}
  ```

- Read the serial stream incrementally using bounded buffers. Correctly handle partial or fragmented messages, multiple messages in a read, accepted line endings, disconnects, incomplete-message timeouts, malformed JSON, duplicate fields, unsupported commands or versions, and oversized messages. Discard invalid input safely and resynchronize at the next message boundary.
- Apply the same strict validation principles, checked arithmetic, bounded allocation, and memory-safety requirements used for HTTP input. Validate credential byte lengths and contents for the supported Wi-Fi authentication mode and SDK interface. Never pass an unterminated string or invalid buffer to the SDK.
- Never echo received credential data. Keep machine-readable provisioning responses unambiguous and separable from diagnostic logging, using an appropriate framing convention or separate CDC interface.
- On a valid provisioning request, stage the candidate credentials in volatile memory. Attempt Wi-Fi association and obtain usable network configuration with a bounded timeout. Do not require Internet connectivity.
- Only after successful network connection, persist the candidate credentials in a dedicated, versioned LittleFS configuration file using the checked, power-loss-tolerant storage mechanism described above. Report success only after persistence has completed. Preserve the previous valid credentials until the replacement has been validated and successfully persisted.
- Invalid input, failed association, timeout, or failed persistence must not overwrite existing credentials. Restore the previous connection configuration and attempt reconnection where applicable. If no prior valid credentials exist, remain available for provisioning. Report failure without revealing the supplied password.
- Return documented machine-readable status and result messages, including stable error codes for invalid input, unsupported authentication, busy, timeout/connection failure, and persistence failure. Distinguish receipt of a valid request from completion of provisioning. Allow only bounded concurrent provisioning work.
- On subsequent boots, load and validate the saved Wi-Fi settings from LittleFS and attempt connection automatically. Temporary network unavailability must not delete the saved settings or require re-provisioning.
- Wi-Fi credentials must be stored separately from LED configurations and excluded from LED configuration import/export, HTTP responses, diagnostic logs, and ordinary LED Apply/Save operations.
- Minimize credential copies; release or securely clear temporary credential buffers where practical. Document that USB provisioning does not provide encryption at rest and that deletion from wear-leveled flash is not a guaranteed secure erasure mechanism.
- Provisioning must not indefinitely block the main loop, animation playback, or normal application startup. Perform Wi-Fi connections and filesystem operations in appropriate execution contexts, following the existing concurrency and flash-safety requirements.
- Keep the implementation limited to the firmware and its protocol documentation, tests, and minimal manual verification instructions. A desktop/CLI provisioning application, USB mass-storage provisioning, and temporary Wi-Fi access-point provisioning are explicitly out of scope for this implementation.

### 10. Responsiveness and reliability

- Use non-blocking or bounded state-machine-based operations for animations, networking, Wi-Fi connection/reconnection, and background work.
- Do not block indefinitely waiting for a network client, Wi-Fi connection, peripheral, or hardware resource.
- Keep the last active LED configuration running when Wi-Fi temporarily disconnects. Reconnection must not reset animation state unnecessarily.
- Startup with invalid configuration, unavailable Wi-Fi, or failed storage must not result in unsafe output states or uncontrolled reboot loops. Report errors locally and through the UI where possible.
- Document the target frame rate, maximum supported simultaneous outputs and pixels, timing/resource tradeoffs, and any briefly unavoidable latency caused by flash operations.
- Measure firmware size and representative RAM consumption. Test responsiveness under concurrent animation playback and HTTP traffic; report any hardware measurements that have not been performed.

### 11. Formatting, readability, and code quality

A clean, readable source tree is an explicit deliverable, not an optional aesthetic preference.

- Use clang-format with a checked-in configuration consistent with the existing project's C++ style. Use a reasonable column limit (prefer the existing limit; approximately 100–120 columns if none exists).
- Use blank lines liberally but intentionally:
  - Separate includes into logical groups.
  - Separate function and method definitions with a blank line.
  - Separate logically distinct phases of a function, such as validation, preparation, execution, and result handling.
  - Break up long argument lists, complex conditions, initializer lists, aggregate initializers, and chained expressions when they become difficult to read.
  - Keep related declarations and operations together rather than interspersing arbitrary blank lines.
- Prefer descriptive identifiers, early returns, explicit control flow, and small cohesive functions. Avoid dense one-liners, multiple statements on one line, nested ternaries, unnecessarily clever template metaprogramming, and excessive nesting.
- Use comments to explain constraints, invariants, hardware behavior, and non-obvious decisions rather than restating each statement.
- Do not rely on automatic formatting alone: review logical whitespace and readability manually.
- Run clang-tidy on handwritten C++ with a compilation database generated by the actual Pico cross-compilation build. Configure the target and toolchain headers correctly.
- Follow include-what-you-use where possible. Respect Pico SDK header ordering and transitive declarations where required. Any necessary diagnostic suppression must be narrowly scoped, documented, and justified.
- Use Prettier for HTML, CSS, TypeScript, JSON, YAML, Markdown, and other supported project files. Use oxlint for TypeScript/JavaScript static analysis, in addition to strict tsc type checking.
- Provide explicit CMake/package-script targets for formatting, format checking, linting, type checking, and tests. Quality checks must fail on new actionable errors and must be repeatable in CI. Check targets must not unexpectedly rewrite source files.
- Apply the project's formatting and linting requirements to its handwritten code, including retained and refactored implementations. Exclude vendored dependencies, generated files, SDK code, and build artifacts from project-authored code checks.
- Do not silence diagnostics globally or weaken warning settings to achieve a clean build. Distinguish project defects from third-party/toolchain-specific diagnostics.

### 12. Project layout and build organization

- Implement directly within the existing project. Refactor, replace, move, or remove superseded source files as necessary to achieve the acceptance criteria. Do not create a version-specific source directory, separate version-specific firmware target, or duplicate implementation for rollback. Git is the source of truth for version history and rollback.
- Preserve the existing organizational boundaries and extend them with cohesive modules as needed:
  - `src/`: application entry point and application orchestration (including `main.cpp`, `application.cpp`, `application.hpp`, and `lwipopts.h`).
  - `src/core/`: platform-independent domain logic, including color representation, animations, configuration, validation, and portable hardware interfaces.
  - `src/platform/pico/`: Pico SDK-specific drivers and adapters, including board constants, LittleFS integration, Wi-Fi, the HTTP server, and PIO programs.
  - `tests/`: standalone native-host C++ test project and test sources, with test doubles for platform interfaces where appropriate.
  - `web/`: HTML, CSS, TypeScript source, and other authored frontend assets.
  - `external/`: existing vendored dependencies, including GoogleTest, nlohmann/json, and LittleFS.
  - `linker/`: board-specific flash partition and linker configuration.
- Retain the root `CMakeLists.txt` as the firmware build entry point and continue building the existing `pled` executable and its UF2 artifact. Update the current build configuration rather than creating a parallel firmware project.
- Maintain `pled_core` in `src/core/CMakeLists.txt` as the shared, hardware-independent library. When it contains compiled implementation files, use a static library with one authoritative source list. Both firmware and native-host tests must consume the same implementation through this target, without duplicating its source list.
- Maintain `tests/CMakeLists.txt` as an independent native-host build entry point. Do not import the Pico SDK or cross-compile GoogleTest for the host test project. Use separate build directories for the firmware and host tests because they require different compiler toolchains.
- Review the existing FileSystem, HttpServer, and WiFi implementations. Reuse working code in place, correcting defects and refactoring as necessary to satisfy all acceptance criteria. Do not retain obsolete implementations merely for source rollback.
- Retain and extend existing tool configuration, including the Pico VS Code extension integration, .clang-format, .clang-tidy, .prettierrc, package.json, package-lock.json, and vitest.config.ts. Use the existing frontend test infrastructure and add missing quality checks as needed.
- Keep SDK version, toolchain requirements, and vendored dependency versions compatible with the existing project. Prefer established dependencies and pin any additional dependencies; justify their inclusion.
- Support reproducible CMake builds on the existing development environment, with portable paths and instructions for other supported platforms.
- Generate compiled frontend assets and intermediate files in the build tree, not beside handwritten source. Ensure changes to frontend sources trigger regeneration before firmware linking.
- Keep changes focused on the project requirements. Preserve unrelated user modifications and Git history; do not perform destructive Git operations.

### 13. Tests and definition of done

The implementation is not complete merely because it compiles.

#### Automated verification

Provide deterministic native-host tests for hardware-independent logic and tests using suitable mocks/fakes for hardware boundaries. Cover:

- LED types, RGB/RGBW channel mapping, protocol frame encoding, pixel indexing, brightness scaling, looping, interpolation, and animation timing.
- Zero/one/maximum quantities, overflow-prone inputs, boundary values, invalid enum values, malformed and fragmented requests, duplicate fields, excessive nesting, invalid persisted data, and resource exhaustion.
- Conflicting GPIO/PWM/PIO allocations, mirrored outputs and daisy-chain segments, failed activation, correct rollback, and resource release.
- Persistence behavior, LittleFS bounds, save failure, interrupted-write simulation, and restoration of prior valid configuration.
- Wi-Fi reconnect behavior and repeated initialization/shutdown where applicable.
- USB serial provisioning, including fragmented and concatenated input, message size and timeout limits, credential validation, redacted responses, first provisioning, successful replacement, failed connection or persistence, recovery of previously saved settings, and automatic reconnection after restart. Assert that LED configuration export and logging never disclose passwords.
- Web UI import/export, pin selection, editing, per-pixel configuration, power calculations, Apply/Save semantics, and request failure handling.

Run native C++ tests under AddressSanitizer and UndefinedBehaviorSanitizer where supported by the host toolchain. Use additional race detection for concurrent host logic where practical. Include malformed-input corpus or fuzz testing for the configuration parser and validation boundary. Sanitizers supplement rather than replace code review and target-specific tests.

#### Target verification

- Successfully compile and link the existing firmware target in Debug and Release configurations using the Pico SDK for pico2_w. Verify the linker-enforced partition limit and generated UF2.
- Successfully configure, build, and run the native-host C++ test project independently of the Pico cross-compilation toolchain. Run the frontend test suite as part of verification.
- Pass all applicable formatting, linting, type-checking, and automated test targets.
- Provide a hardware smoke-test checklist for each supported LED protocol, mixed outputs, Wi-Fi behavior, USB serial provisioning on first boot and re-provisioning, HTTP responsiveness, safe startup, persistence after power cycling, and recovery from errors.
- Never claim hardware verification has occurred without actually performing it. Clearly distinguish host tests, cross-compilation, and tests still requiring a physical Pico or LED hardware.

#### Handoff

Deliver:

- Complete source and build tooling.
- Documentation for building, flashing, wiring, power requirements, configuration schema, API usage, supported limits, and recovery. Include the USB serial provisioning protocol, example requests and responses, and a manual procedure for testing it without a dedicated host application.
- A concise architecture overview explaining ownership, allocation strategy, execution contexts, and how to add new LED drivers and effects.
- A final implementation report mapping every acceptance-criteria section to its implementation and test evidence, including known limitations, unresolved issues, and work requiring physical hardware.
- No knowingly unresolved memory-safety defects, undefined behavior, silent validation failures, or unsupported features presented as implemented.

## Hardware reference material

- Raspberry Pi Pico 2 product specifications: https://www.raspberrypi.com/products/raspberry-pi-pico-2/
- Pico 2 W datasheet and power/pinout information: https://datasheets.raspberrypi.com/picow/pico-2-w-datasheet.pdf
- Pico SDK flash-safe execution documentation: https://www.raspberrypi.com/documentation/pico-sdk/high_level.html
- Official Pico SDK examples, including WS2812 and APA102 PIO drivers: https://github.com/raspberrypi/pico-examples
- SK6812 RGBW specification: https://www.ledyilighting.com/wp-content/uploads/2022/02/SK6812-RGBW-LED-specification.pdf
