# Configuration and persistent state

## Operator configuration

The Settings and Network pages provide runtime configuration for:

- Wi-Fi credentials
- Up to four named Moonraker printer profiles
- Active printer
- OTA firmware URL
- Display brightness and sleep timeout
- Timezone
- Theme, accent and density
- Large text, high contrast, reduced transparency and reduced motion

## Defaults

| Setting | Default |
| --- | --- |
| Moonraker profile count | One configured profile |
| Moonraker profile name | `Printer 1` |
| Moonraker port | `7125` |
| Theme | STUDIO Dark (saved selections retain their existing IDs) |
| Accent | Theme default |
| Density | Comfortable |
| Accessibility options | Off |
| Brightness | 100% |
| Display sleep | Disabled |
| Timezone | Central Time (US/Canada) |

Tracked source does not contain Wi-Fi passwords or Moonraker API keys.
Credentials are provisioned on the device. See `SECURITY.md` for storage and
network assumptions.

## NVS schema

| Namespace | Keys | Owner |
| --- | --- | --- |
| `netcfg` | `ssid`, `pass` | Wi-Fi configuration |
| `netcfg` | `mp_schema`, `mp_active`, `pN_used`, `pN_name`, `pN_host`, `pN_port` | Multi-printer profiles |
| `display` | `brightness`, `sleep_min` | Display settings |
| `ui_theme` | `active`, `custom_id`, `accent`, `density`, `large_text`, `contrast`, `solid_glass`, `reduce_motion` | Appearance manager |
| `time_cfg` | `zone_id` | Timezone configuration |
| `ota` | `url` | OTA manager |
| `hmi` | `last_file` | Legacy file selection; current firmware ignores this key |
| `netcfg` | `pN_key`, `pN_cam`, `pN_tls` | Profile API key, primary camera URL, secure mode |
| `moon_tls` | `ca_pem_N` | Per-profile CA trust store |
| `netcfg` | `pN_cM`, `pN_nM`, `pN_vM`, `pN_cdef` | Additional camera URL/name, view transform, default camera |
| `notifications` | `level` (legacy `confirm`) | Appliance-wide notification preference |

`N` and `M` denote zero-based profile and camera slots. These are internal keys,
not an invitation to edit NVS manually. Custom `.phmitheme` packages are
discovered from `/sdcard/PrinterHMI/themes/`; see
[Custom themes](CUSTOM_THEMES.md) for validation and fallback behavior.

Legacy `netcfg/moon_host` and `netcfg/moon_port` values are migrated into
profile zero when the multi-printer schema is first loaded.

## Time synchronization

The timezone is applied before SNTP starts. After Wi-Fi obtains an address,
the device polls `pool.ntp.org` and `time.google.com`. The shell renders local
time using the selected POSIX timezone rule.

Supported timezone presets are UTC, Atlantic, Eastern, Central, Mountain,
Arizona, Pacific, Alaska, Hawaii, United Kingdom, Central Europe, India, China,
Japan, Australia Eastern and New Zealand.

## Moonraker connectivity

The active profile supplies host and port to HTTP and WebSocket transports.
The normal Moonraker port is 7125. Profile selection increments a generation
counter so queued results from the previous endpoint can be rejected.

Moonraker discovery is part of Manage Printers. Open Add or Edit, select
`DISCOVER`, then choose an endpoint to populate host and port. Discovery does
not save automatically; select `SAVE` after reviewing the profile.

Discovery verifies a candidate before showing it, displays the reported Moonraker host name when available, and can pre-fill a fresh profile name. It never saves or switches automatically; select `SAVE` after reviewing the profile.
Current API paths include server information, file listing, file metadata,
thumbnail download, object subscription, G-code script execution and print
start. Standard profiles use local-network HTTP and `ws://`. A profile can
instead select verified HTTPS/WSS with its own SD-card-root CA PEM; that choice
defaults to port 443 for an ordinary endpoint and supports explicit TLS proxy
ports for multiple instances; it never silently falls back to HTTP. See
[Secure Moonraker setup](SECURE_MOONRAKER_SETUP.md).

Use a DHCP reservation for the HMI. If Moonraker `trusted_clients` is required,
prefer the HMI's single address as a `/32` entry instead of trusting the entire
LAN. Keep the print cell behind a firewall and use a printer or IoT VLAN where
practical. See `SECURITY.md` for the complete network assumptions.

Active-print layers normally come from `print_stats.info`. When slicer layer
statistics are absent, PrinterHMI estimates layers from file `object_height`,
`layer_height` and print progress metadata.

## Camera configuration

Each printer profile owns its camera streams. **Camera → Configure → FIND CAMERAS**
queries the active profile's Moonraker `/server/webcams/list` endpoint using its
configured HTTPS and API-key policy, then imports enabled MJPEG/HTTP streams.
One manually entered stream remains supported. The Camera page displays the
selected stream and clears the view when the active printer has none configured.

Camera catalog storage is scoped to the existing `netcfg` profile keys. Camera
configuration is local to PrinterHMI: it never modifies Moonraker or webcam
configuration on the printer host.

## Bed Mesh profiles and detected macros

Bed Mesh profiles are owned by Klipper, not PrinterHMI NVS. The Bed Mesh page
reads the active profile list, can request calibration, and uses Klipper
`SAVE_CONFIG` semantics when a profile change must persist.

The Macros page is generated from Moonraker `printer.objects.list`. Public
`gcode_macro` objects are displayed alphabetically; names beginning with an
underscore are treated as internal helpers and hidden. Macro discovery and
history are runtime state and are not persisted in NVS.

## Factory reset

Factory reset erases NVS and reboots. This removes saved Wi-Fi, Moonraker,
appearance, display, timezone, OTA and last-file settings. It does not erase
SD-card caches or files.

## Changing persistent schemas

Any NVS schema change must include:

1. A schema version or compatible fallback.
2. Migration behavior for existing devices.
3. A fresh-device test.
4. An upgrade test from the preceding known-good release.
5. Updated factory-reset and recovery documentation.

## Encrypted configuration backups

Use **Settings → Configuration Backup → ENCRYPT** when a portable backup must
also retain Moonraker API keys. The encrypted file requires a passphrase of at
least 12 and at most 96 UTF-8 bytes for verification and restore. The regular **BACK UP**
file continues to omit API keys by design.
