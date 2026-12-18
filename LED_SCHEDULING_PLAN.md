# LED power scheduling

pLED stores one IANA timezone for the installation. Each output has its own power policy. The global policy defaults to using those policies and can override every output with always on, always off, or one daily window. Apply activates edits in RAM. Save persists the original zone name, wall-clock minutes and policies through the existing LED record transaction.

## Implementation and verification

| Stage | Implementation | Verification |
| --- | --- | --- |
| Time conversion | The firmware and browser read the same IANA dataset. The firmware resolves a zone name during configuration parsing, then uses read-only flash tables without allocating on the render path. | Timezone tests cover leap day, fractional offsets, skipped and repeated minutes, a date-line change and a future recurrence. Dataset regeneration compares historical boundaries and a complete 400-year Gregorian cycle of recurring rules against Python ZoneInfo. |
| Policy and persistence | `timeZone` and `globalSchedule` are optional at the root. Each output accepts an optional `schedule`. The parsers reject unknown zones, invalid modes and ambiguous windows. Existing version-one records retain their behavior. | Parser rejection cases, a saved-record reboot test and an application test with two independent outputs. |
| Render gating | UTC from NTP determines an enable mask each frame. Animation phase still uses elapsed monotonic time. Disabled channels receive their inactive level and addressable buses transmit black. | The fake output driver observes independent masks at startup, exact boundaries and global override. Target protocol tests remain necessary. |
| Editor | Both editors support daily windows and manual modes. The installation timezone can be selected on a browser anywhere. The preview uses the browser clock. | DOM test edits a fractional-offset zone and daily output, applies a global override and verifies the sent and reloaded snapshot. |

## Timezone data maintenance

The vendored `external/tzdb/zones.json` comes from the `tzdata==2026.6` wheel (IANA 2026f, 598 names including aliases). Wheel SHA-256 is `0a10eec6e13ef16b627fabed9a5f2ba61a62b1c67f327305f4e7e412a70b4aec`. Normal builds use the checked-in dataset and Python's standard library. To update it, download the chosen tzdata wheel, verify its published hash, and run `python tools/timezones.py --wheel PATH_TO_WHEEL` with CPython 3.13. Review the new rules, version and licenses, run the checks, then distribute the rebuilt firmware.

The dataset contains explicit UTC changes since 1970 and the recurring rule from each zone's TZif footer. Each annual rule has 14 possible calendar layouts, one for each weekday on January 1 in common and leap years. The schedule has no renewal deadline. Future civil-time decisions by governments require updated data. NTP supplies UTC separately and the installed lwIP clock hook accepts 32-bit Unix seconds.

## Physical verification pending

- Apply opposite windows to an active-low PWM LED and an addressable strip. Verify on and off boundaries and that overriding both then restoring device control retains their individual settings.
- Save, reboot without Wi-Fi, verify scheduled outputs stay dark until the first NTP sample, then check the current local window.
- Disconnect Wi-Fi after synchronization and observe a boundary. Reconnect, verify clock correction and compare the next boundary with the installation clock.
- Switch the viewing computer to a different timezone and reconnect. Confirm that the saved installation zone and observed hardware timing stay the same.
