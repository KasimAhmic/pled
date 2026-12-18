# USB provisioning

The USB CDC port is the authorization boundary. Anyone with local USB access can replace Wi-Fi settings. Open a serial terminal with local echo and session logging disabled. Use UTF-8 and send each command as one line ending in LF or CRLF. The SDK ignores the terminal baud rate. The network service is intended for a trusted local LAN.

On a blank, backed-up test board with an unmounted volume, initialization requires this exact confirmation. It erases the LittleFS partition. Obtain the owner's permission first.

```json
{ "version": 1, "command": "storage.initialize", "confirm": "ERASE LITTLEFS" }
```

A mounted volume rejects initialization. Back up the old 2 MiB partition before installing this firmware. The new filesystem starts at 0x333000. An authorized migration must export files under the old layout and restore validated records under the new layout.

Send a configuration on first boot or whenever deliberate USB re-provisioning is needed.

```json
{
  "version": 1,
  "command": "wifi.configure",
  "auth": "wpa2-psk",
  "ssid": "ExampleNetwork",
  "password": "example-password"
}
```

The protocol accepts exactly the fields shown for each command, in any order. SSIDs are 1–32 UTF-8 bytes with no embedded NUL. WPA2 AES PSK passphrases are 8–63 printable ASCII bytes. JSON escaping preserves quotes, backslashes and spaces. A line holds at most 512 payload bytes. An incomplete line expires five seconds after its first byte. After timeout or overflow, send LF to finish discarding the line. Disconnecting clears a partial line.

Only lines beginning with `@pled ` are protocol replies. Each contains JSON. Example sequence:

```text
@pled {"version":1,"status":"accepted"}
@pled {"version":1,"status":"saved"}
```

`accepted` acknowledges one pending association attempt. `saved` means the station acquired an IP and LittleFS committed the credential record. A second command during association returns `busy`. Failure codes are `invalid_input`, `unsupported_auth`, `timeout`, `connection_failed` and `storage_failed`. Successful initialization returns `initialized`. The connection deadline is 30 seconds. Saved settings are retried after a temporary outage with a five-second retry interval. An unsuccessful replacement returns the device to the previous settings.

To verify, send valid credentials, wait for both replies, power-cycle and check local connectivity. Repeat using an incorrect passphrase and check that the previous network returns. Then replace the settings successfully. Check that a partial line before USB disconnect cannot join onto the next session, and that playback continues during association.

Wi-Fi and LED records have separate final and temporary filenames. Credentials are plaintext on flash. Wear leveling can retain older bytes even after replacement. Protocol replies contain only fixed status tokens.
