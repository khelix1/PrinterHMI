# Project file catalog

This catalog reflects the v7.3.199-dev source list in `main/CMakeLists.txt`. Update it
when ownership or build membership changes.

## Application coordinator

| Module | Ownership |
| --- | --- |
| `main.c` | Startup, application state, shell routing and cross-module bridges |

## Theme and shared UI

| Modules | Ownership |
| --- | --- |
| `ui_theme`, `ui_theme_a`, `ui_theme_b`, `ui_theme_c` | Runtime theme contract and three implementations |
| `theme_manager` | Persistent theme, accent, density and accessibility state |
| `custom_theme` | SD-card custom-theme discovery, validation, overrides and removal |
| `ui_theme_preview`, `ui_appearance_popups` | Theme selection, custom-package management and operator previews |
| `ui_widgets`, `ui_button`, `ui_cards`, `ui_popup` | Shared controls and modal popup system |
| `ui_page_title`, `ui_page_state`, `ui_toast` | Shared page and transient-state components |

## Shell and splash

| Modules | Ownership |
| --- | --- |
| `ui_shell` | Persistent top bar, ten-destination navigation, clock and active printer; pointer state is permanently PSRAM-backed |
| `ui_console` | Console page, command entry, type/text filters and bounded history presentation |
| `ui_macros` | Public-macro search, parameter entry and command review |
| `ui_splash` | Startup splash state and progress |
| `ui_logo_assets` | Compiled PrinterHMI logo assets |

## Dashboard

| Modules | Ownership |
| --- | --- |
| `ui_dashboard`, `ui_dashboard_page` | Dashboard page orchestration and layout |
| `ui_status_banner` | Print state and status presentation |
| `ui_active_print`, `ui_machine_status` | Active-print and machine cards |
| `ui_command_bar` | Dashboard operator actions |

## Printer

| Modules | Ownership |
| --- | --- |
| `ui_printer`, `ui_printer_layout` | Printer page orchestration and geometry |
| `ui_printer_toolhead`, `ui_printer_live_status` | Toolhead popup and live status |
| `ui_printer_info_cards`, `ui_printer_actions`, `ui_printer_banner` | Printer presentation components |
| `ui_printer_popups` | Temperature, fan, cancel and exclude-object interactions |
| `printer_controller`, `printer_ui_controller` | Printer policy and UI command routing |
| `printer_file_controller`, `printer_files` | Selected-file policy and file metadata parsing |
| `file_print_start` | Single background print-start request with printer/job checks and display-thread completion |
| `print_estimate_metadata`, `printer_layer_resolver` | Active-job metadata cache and pure layer calculations |

## Calibration, Bed Mesh, Devices, Macros and Console

| Modules | Ownership |
| --- | --- |
| `ui_calibration` | Calibration page composition and workflow routing |
| `ui_calibration_motion` | Input Shaper, resonance/sensor actions and Motion utilities routing |
| `ui_probe_accuracy` | Repeated-sample probe checks and final statistics |
| `ui_motion_diagnostics`, `motion_diagnostics_controller` | Runtime motion limits, geometry calculator and TMC status snapshots |
| `ui_endstop_status`, `endstop_status_controller` | Idle-only live endstop requests, response ownership and timeout handling |
| `printer_command_limits.h` | Shared macro/action capacity and escaped HTTP/WebSocket request envelope bounds |
| `macro_parameter_utils` | Bounded parameter detection, search matching and validated command construction |
| `ui_calibration_pressure_advance` | Pressure Advance workflow |
| `ui_calibration_manual_probe` | Shared guided Probe/Z and Axis Twist TESTZ controls, including 0.005 mm fine steps |
| `calibration_capability_controller`, `calibration_session_controller` | Calibration availability, progress and command policy |
| `ui_bed_mesh` | Bed Mesh page composition and calibration entry |
| `ui_bed_mesh_gestures`, `ui_bed_mesh_view` | Orbit, pan, pinch and shared view transform |
| `ui_bed_mesh_renderer` | RGB565 height surface, grids, axes and origin rendering |
| `ui_bed_mesh_profiles` | Profile list, Load, Save As, Remove and SAVE_CONFIG confirmations |
| `bed_mesh_controller` | Active mesh and profile snapshots |
| `ui_devices` | Devices page composition and Telemetry bridge |
| `ui_devices_catalog_view` | Filters, cards, pagination and refresh timer |
| `ui_devices_live_values` | Visible Moonraker device-value translation |
| `device_catalog_controller` | Object discovery, classification and bounded catalog state |
| `macro_controller` | Bounded public Klipper macro discovery, sorting and detected parameters |
| `console_filter` | Presentation-only type/text matching and routine temperature-report detection |
| `console_controller` | Bounded command/response history and response classification |

## Camera

| Modules | Ownership |
| --- | --- |
| `ui_camera` | Active-profile live camera view, fullscreen, selected-camera identity and stale-frame clearing |
| `camera_stream_controller`, `camera_jpeg_decoder` | PSRAM-first continuous MJPEG capture, bounded handoff and ESP32-P4 JPEG decode |
| `camera_discovery_controller`, `camera_catalog_controller` | Secure Moonraker webcam discovery/import and persistent per-profile camera catalog |

## Files and thumbnails

| Modules | Ownership |
| --- | --- |
| `ui_files`, `files_page_controller` | Files page and behavior routing |
| `files_row_preview`, `file_detail_loader` | Bounded PSRAM row previews and file metadata, with display-thread result timers |
| `files_row_rgb_cache` | Bounded revision-aware decoded Files row storage on SD |
| `thumbnail_manager`, `thumbnail_cache_io`, `thumbnail_render` | Thumbnail download/cache state, serialized SD I/O with scoped retention, and RGB565 rendering |
| `thumbnail_session`, `thumbnail_preview_coordinator`, `printer_preview_identity.h` | Selected-file state, live preview coordination and G-code path matching |
| `ui_thumbnail`, `ui_preview_lightbox` | Shared thumbnail UI and fullscreen-owned fallback/hires image lifetime |

## Network and Moonraker

| Modules | Ownership |
| --- | --- |
| `ui_network`, `ui_network_tools` | Network page and Wi-Fi tools |
| `ui_printer_profiles`, `ui_printer_chooser` | Profile Add/Edit with discovery and startup chooser |
| `printer_profile_health` | Per-profile reachability state |
| `printer_preview_cache`, `printer_profile_preview_worker`, `printer_preview_store` | Per-profile preview lifecycle; the low-priority worker owns inactive-profile HTTP(S) health and preview requests |
| `network_status_controller`, `network_wifi_scan` | Network state policy and scan service; `wifi_scan_results.h` shares bounded SSID and result formatting |
| `moonraker` | HTTP requests, response parsing and synchronized printer state |
| `moonraker_config_controller` | Persistent multi-printer configuration |
| `moonraker_transport_security_controller`, `moonraker_tls_trust_store` | Per-profile HTTPS/WSS policy, no-downgrade endpoint resolution, and PSRAM-first CA trust storage |
| `moonraker_discovery`, `moonraker_probe` | Endpoint discovery and testing |
| `moonraker_poll`, `moonraker_live_transport` | Scheduled live-state polling |
| `moonraker_live_websocket` | WebSocket identification, subscription and event merge |

## Drybox

| Modules | Ownership |
| --- | --- |
| `ui_drybox`, `ui_drybox_page` | Drybox page routing, layout and controls |

## Telemetry

| Modules | Ownership |
| --- | --- |
| `ui_value_update.h` | Change-aware live text/local-color writes and deferred shift-chart appends |
| `telemetry_history` | Time-series sample storage |
| `ui_telemetry_components`, `ui_telemetry_charts`, `ui_telemetry` | Telemetry controls, charts and page orchestration |

## Settings and OTA

| Modules | Ownership |
| --- | --- |
| `ui_settings`, `ui_settings_components` | Settings page and reusable settings rows |
| `settings_system_info` | Runtime firmware, memory, network and storage information |
| `timezone_config` | Persistent timezone presets and POSIX rule application |
| `ui_settings_popups`, `ui_about_popup`, `ui_ota_popup` | Settings confirmations, product/about information and cancellable OTA UI |
| `ota_manager` | Persistent OTA URL, cancellable download task and reboot |

## Build and platform files

| Path | Ownership |
| --- | --- |
| `CMakeLists.txt` | Project identity, version and local component search path |
| `main/CMakeLists.txt` | Application component source membership and requirements |
| `main/idf_component.yml` | Direct managed component constraints |
| `dependencies.lock` | Resolved component versions |
| `sdkconfig.defaults` | Reproducible target defaults |
| `sdkconfig` | Known-good resolved configuration |
| `partitions.csv` | NVS, dual-OTA and storage layout |
| `components/espressif__esp32_p4_function_ev_board/` | Local board/display/touch support |
| `common_components/bsp_extra/` | Project-specific BSP extensions |
| `tools/audit/tools_action_safety_test.py`, `tools/audit/tools_features_test.py` | Host checks for dispatch policy, session handling, macro parameters, endstops and motion diagnostics |
| `tools/release_stable.sh` | Versioned P4+C6 build, checksums, atomic main/tag push and stable release publication |
| `tools/audit/public_tree_audit.sh` | Public-tree safety validation |
| `tools/audit/v5_feature_architecture_audit.sh` | v5 module ownership and build-membership validation |
| `tools/end_of_night_checkpoint.sh` | Build, push and nightly publication |

Files ending in `.bak_*`, generated build output and managed-component copies
are not architecture modules and must not be tracked as production source.


### Preview, camera and responsive-layout follow-ups

| Files | Ownership |
| --- | --- |
| `thumbnail_render`, `printer_preview_cache`, `files_row_preview`, `ui_thumbnail` | Packed aspect-preserving RGB565 dimensions and descriptor rebinding within existing preview buffer budgets |
| `ui_camera`, `ui_dashboard`, `camera_stream_controller` | Detach/cache retirement before pixel free; nonblocking UI consumer retirement with worker-owned transport cleanup |
| `moonraker_live_websocket` | Profile generation fencing on selection; runtime-owned WebSocket teardown/rebind |
| `files_page_controller` | Background file-list HTTP, one coalesced latest job and LVGL-only current-result publication |
| `ui_responsive_layout.h`, `ui_tools`, `ui_macros`, `ui_files`, `ui_page_state` | Native wrapping/columns, content-sized controls and theme-aware responsive page bounds |
| `tools/audit/aspect_preview_pipeline_test.py`, `tools/audit/camera_pipeline_test.py` | Preview dimension/ownership and camera lifetime/transform fixtures with real LVGL |
| `tools/audit/offline_navigation_test.py`, `tools/audit/files_load_worker_test.py` | Nonblocking retirement/rebind and asynchronous file-list ownership checks |
| `tools/audit/responsive_layout_test.py` | Tools/Macros/Files bounds across every built-in theme, density, text size and representative custom overrides |

## Paused-print recovery

| Module | Ownership |
| --- | --- |
| `ui_filament_recovery` | Temperature selection, paused filament actions, sensor checks and endpoint-fenced modal lifetime |

### Operator control layout checks

| Files | Ownership |
| --- | --- |
| `tools/audit/control_popups_layout_test.py`, `tools/audit/hotend_layout_test.py` | Real-LVGL temperature/fan and named hotend layouts, commands and activation guards |
| `tools/audit/motion_layout_test.py` | Motion field/footer bounds, calculations, driver state and editor lifecycle |
| `tools/audit/sensor_status_layout_test.py` | Live named sensor controls and shared wrapping status dialogs |
| `tools/audit/object_layout_test.py`, `tools/audit/cancel_layout_test.py` | Targeted object and whole-print cancellation layouts, command identity and lifecycle |
| `docs/NIGHTLY_VALIDATION.md` | Nightly closeout validation and pending panel/printing checks |

### Settings and large-text checks

| Files | Coverage |
| --- | --- |
| `tools/audit/settings_dialog_layout_test.py`, `tools/audit/theme_dialog_layout_test.py` | Scrolling Settings/theme dialogs and pinned actions |
| `tools/audit/button_text_fit_test.py`, `tools/audit/devices_text_layout_test.py` | Full labels, single-line controls and device rows |
| `tools/audit/motion_layout_test.py`, `tools/audit/chooser_refresh_test.py` | Motion/Calibration geometry and stable chooser refresh |
| `tools/audit/profiles_layout_test.py` | Main profile manager/editor/remove geometry, validation and cleanup |
| `docs/SETTINGS_LAYOUT_VALIDATION.md` | Source closeout and pending hardware/follow-up work |

## STUDIO Dark

- `main/ui_theme_studio.c` / `.h`: independent dark-theme recipes and page frame.
- `main/ui_studio_icons.c` / `.h`: native line icons for the bottom dock.
- `main/assets/fonts/studio/`: Inter glyph assets, original font and license.
- `tools/regenerate_studio_fonts.py`: optional font regeneration.
- `tools/audit/studio_layout_test.py` / `.c`: native layout, pointer and lifecycle validation.
- `docs/STUDIO_DARK_TRIAL.md`: theme composition and validation status.

## Independent cleanup branch

The firmware contains 159 C sources; all `main/*.c` files are classified in the
firmware list. The standalone and G-code mesh experiments are absent. Retired
source rewrite scripts and unused UI APIs are described in [Code cleanup](CODE_CLEANUP.md).

Lighting is owned by `case_lighting.c` (generation-bound configuration/live state/command model)
and `ui_case_lighting.c` (Tools modal). The existing live WebSocket owns discovery,
config/status forwarding and nonblocking fixed-pin command transport.

### Project input-hardening audit (v7.2.4-dev)

`camera_input_test.py`, `websocket_fragments_test.py` and `bed_mesh_input_test.py`
exercise actual camera acquisition, pre-JSON assembly and mesh-number boundaries
under ASan/UBSan. `PROJECT_AUDIT_2026_10_30.md` records scope, findings, host/target
limits and remaining trust boundaries. The obsolete synchronous
`printer_profile_health_poll_one` entry point is retired; the combined worker
remains the health owner.

### Theme Maker simulation refresh (v7.2.5-dev)

`tools/theme-maker/` hosts the desktop editor and native LVGL tablet runtime.
At that checkpoint, `shared/printer_simulation.c` owned portable command/state and clock behavior;
Linux fixtures adapt cameras, network, storage, lighting and OTA locally.
`custom_theme_background.c` and `theme_background_asset.c` retain the parked
Theme Maker export support. No firmware demo mode is enabled by this patch.


### Tablet offline demo (v7.2.8-dev)

`main/demo_platform.c/h` owns the boot selection and app-only NVS/client boundary.
`main/demo_storage.c/h` provides bounded transactional RAM settings, and
`main/demo_printer.c` publishes local state for the existing UI. The shared model
now lives in `main/printer_simulation.c/h` and the desktop links it directly.
`main/ui_demo_mode.c` supplies entry/exit confirmations and six scenarios.
`tools/audit/demo_isolation_test.py` and its C harness exercise actual runtime
and storage code with SDK spies and sanitizers. Native demo popup tests exercise
entry, exit, scenarios and desktop boot-selection refusal.


### Files demo (v7.2.9-dev)

`main/demo_files.c/h` owns the immutable sample catalog and strict metadata/image
lookup. `main/ui_demo_files.c/h` is shared by the tablet demo and Linux adapter.
`main/demo_preview_assets.inc` contains its generated image data;
`tools/demo/generate-previews.py` rebuilds those originals and small previews.


### Navigation and demo objects (v7.2.10-dev)

`printer_simulation_objects` fills the shared two-object snapshot. The demo
publisher supplies it under the existing Moonraker state lock. Normal and demo
print-start routes share Dashboard selection behavior.
`tools/audit/files_navigation_objects_test.py` exercises the actual bridge,
Dashboard destination and publisher; native `files-navigation-test.py` and
`demo-objects-test.py` check both themes and Dashboard/Printer controls.


### Demo services (v7.2.11-dev)

`printer_simulation_catalog.c/h` builds caller-owned device/macro/status JSON and
applies the supported numeric sample macros transactionally. `demo_services.c/h`
binds those samples to the real device, macro, motion and endstop controllers.
The demo backend retains its own per-printer state; no live worker is started.

`main/demo_camera.c/h` owns demo-only camera operations and locally discovered
URLs; `demo_camera_frame.c` draws the common desktop/tablet sample image.

`main/demo_calibration.c/h` simulates Calibration commands and results locally.

`main/demo_ota.c/h` owns the offline OTA sample catalog and transfer.

`main/demo_setup.c/h` holds the offline Setup sample network in RAM.

Camera test, webcam discovery and manual Moonraker verification workers use `main/async_result_slot.h` for atomic job/result ownership, independent of RTOS task-handle publication.


Backup private cleanup: `main/settings_backup_sensitive.h` contains the backup
service's volatile temporary-buffer wiping and owned-JSON deletion helpers.
It preserves cJSON reference/constant ownership and uses cJSON's allocator when
releasing printed documents.
