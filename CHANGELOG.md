# Changelog

## Nightly - 2027-01-01

- Keep Pause, Resume, Home and Object controls in sync with the live print. Disable Home and Pause immediately after sending an accepted command.
- Block homing during a print or pause and manual jogging or extrusion while printing. Keep live Z-offset adjustment available.
- Show missing readings clearly in Toolhead, Tune and Filament Recovery. Block filament moves when nozzle readings are invalid.
- Respect changes made by other clients: refresh stale sensor toggles, preserve live case-light brightness and dismiss completed hotend confirmations.
- Disable Cancel Object after the selected object disappears or is already canceled. Use Back to select another object.

Development prerelease for testing. Physical tablet and live-printer validation are pending.

## [7.4.0] - 2026-12-22

- Improve printer switching, connection recovery, Files refresh errors and preview handling.
- Refine print controls, fan and temperature readings, Drybox, Macros, Lighting and firmware update feedback.
- Tighten certificate, camera address and backup validation. See the [release notes](docs/releases/v7.4.0.md).

## [7.3.237-dev] - 2026-12-20

- Files now distinguishes offline Wi-Fi, an offline printer, missing host, failed requests, invalid lists, low memory and startup failures when showing cached rows.

## [7.3.236-dev] - 2026-12-20

- Files stops retrying when Moonraker denies access. If a previous list is visible, it stays in place with an access-denied notice until the next refresh.

## [7.3.235-dev] - 2026-12-20

- Bed and nozzle popups now round current and target temperatures consistently. A reading of 60.5 °C displays as 61 °C on both cards.

## [7.3.234-dev] - 2026-12-17

- Bed and nozzle temperature popups now agree on the rounded target, highlighted preset and custom entry. Only zero highlights Off.

## [7.3.233-dev] - 2026-12-13

- The part cooling fan popup shows `<1 %` for positive readings below 0.5%. Off is highlighted only at zero, and other highlights match the displayed percentage.

## [7.3.232-dev] - 2026-12-13

- The Drybox page and status snapshot now show `<1 %` for positive fan speeds below 0.5%, `1 %` at 0.5%, and `0 %` at zero. Missing or invalid readings show `-- %`.

## [7.3.231-dev] - 2026-12-13

- The Printer page shows a placeholder for missing or invalid part fan readings in Studio Dark and Operator. Positive speeds below 0.5% read `<1%` instead of zero. The fan label returns to its normal color when the fan becomes available again.

## [7.3.230-dev] - 2026-12-13

- Devices now shows `<1%` for positive fan speeds below 0.5% and `1%` at 0.5%. A stopped fan still reads `0%`. This applies to part, drybox and generic fans, including readings with RPM.

## [7.3.229-dev] - 2026-12-12

- Devices now shows `<1%` for positive output levels that would round to zero. A case light at 0.4% reads `<1%`, at 0.5% it reads `1%`, and a reported zero reads `0%`, matching Lighting.

## [7.3.228-dev] - 2026-12-12

- Devices clears the last reading for an output pin, PWM tool, or servo when the printer explicitly reports a nonnumeric or nonfinite value. The case light also rejects values outside its 0–1 brightness range. Unrelated partial updates preserve the reading, and a reported zero still displays as 0%.

## [7.3.227-dev] - 2026-12-12

- Lighting discards a held brightness drag if the output configuration changes or its live reading becomes unavailable, even if it recovers before release. A fresh drag works with the current configuration; receiving the same configuration again does not interrupt it.

## [7.3.226-dev] - 2026-12-12

- If a brightness drag is cancelled, Lighting restores the reported brightness even while the screen is still pressed. Losing the live connection clears the reading, and releasing the interrupted drag after reconnecting sends no command.

## [7.3.225-dev] - 2026-12-12

- Devices now uses the printer’s live state for core devices without falling back to cached catalog text. Bed and hotend rows preserve valid partial temperatures, and an invalid drybox heater target no longer appears as a real setting. Generic device rows can show target-only, RPM-only and hold-current-only updates. Additional numbered extruders beyond the four core hotends receive generic thermal readings; extruder steppers appear under Motion.

## [7.3.224-dev] - 2026-12-11

- If the panel cannot start the firmware update task, it shows one failure dialog with a Close action. No progress dialog opens underneath, and the event log records “Firmware update started” only when the worker actually runs.

## [7.3.223-dev] - 2026-12-11

- Firmware update failures identify whether the panel was waiting for network access, opening the download, receiving the image, or installing it. A download that stalls or ends incomplete gets its own message. If the release list is still loading after 20 seconds, the update stops before requesting exclusive network access.

## [7.3.222-dev] - 2026-12-11

- When the firmware server does not report the image size, the download dialog shows “Size unknown” and the amount received in MiB instead of a fixed 35% bar. Known-size downloads show both received and total MiB.

## [7.3.221-dev] - 2026-12-07

- Custom firmware URLs are checked against the 191-byte storage limit before the editor closes. Editing clears previous feedback. If the URL editor cannot open its keyboard, Cancel and the available Releases action remain usable without starting an update.

## [7.3.220-dev] - 2026-12-06

- If the numeric keyboard cannot open for a custom nozzle or bed temperature, the dialog explains how to retry and offers only Back. The prefilled target cannot be submitted. Tap the target again to reopen the editor.

## [7.3.219-dev] - 2026-12-05

- Hotend control shows measured and target temperatures independently. An unavailable hotend keeps its name but loses its active indicator until fresh data returns. Set temp checks Klipper readiness again when tapped.

## [7.3.218-dev] - 2026-12-05

- Opening a temperature or part-fan popup now shows dashes for unavailable readings and leaves presets unselected when the target is unknown. A reported heater target above the panel’s entry limit remains visible, but the custom editor starts blank rather than substituting its maximum.

## [7.3.217-dev] - 2026-12-05

- If the Printer Profiles field editor cannot create its keyboard, it explains the failure and offers Cancel. The original field value is preserved, API keys remain masked, and tapping the field again retries the keyboard.

## [7.3.216-dev] - 2026-12-05

- The Printer Profiles keyboard checks the saved field’s byte limit before accepting an edit. A multibyte value that is too long stays in the keyboard for correction, with the original field unchanged. Values that fit exactly are accepted intact.

## [7.3.215-dev] - 2026-12-05

- Editing a rejected port in Printer Profiles now collapses the validation warning and its spacing. A second invalid submission shows the warning again without adding another row or discarding the draft.

## [7.3.214-dev] - 2026-12-05

- Macros now recognizes literal parameter names in spaced dot, bracket, and get lookups. Dictionary method calls and computed key fragments no longer take up suggested fields. Additional named fields remain available for dynamic parameters.

## [7.3.213-dev] - 2026-12-04

- Reopening Macros retries a failed live-refresh timer and restores existing rows when refresh resumes. Clear search preserves the printer-change warning on an old page. The list distinguishes no public macros, names that could not be displayed, and a search with no matches.

## [7.3.212-dev] - 2026-12-04

- Drybox enables PLA, PETG, Hold, Resume and Stop individually, based on the exact macros the printer reports. Sensor-only configurations remain usable for monitoring. Tapping a program rechecks its availability, including after a configuration reload.

## [7.3.211-dev] - 2026-12-04

- The Drybox page now shows placeholders for hardware the printer has not reported. The banner uses only detected heater and humidity readings, including a valid 0% humidity. In Studio Dark an invalid humidity reading clears the gauge; the next valid reading restores it.

## [7.3.210-dev] - 2026-12-04

- Drybox Status shows a snapshot with separate Moonraker and Klipper states. Missing hardware, invalid readings, and unavailable printer data show dashes. The tablet address is labeled and is omitted when Wi-Fi has no address.

## [7.3.209-dev] - 2026-12-03

- The Printer page’s filament sensor dialog keeps the live reading above the command feedback when Enable or Disable fails or times out. Runout and later sensor changes remain visible, and a successful retry clears the feedback.

## [7.3.208-dev] - 2026-12-03

- A temperature sensor reporting an invalid value now clears its previous reading in Devices. Updates that omit temperature preserve the reading, and the next valid sample restores it. The drybox center sensor follows the same rule over WebSocket and HTTP.

## [7.3.207-dev] - 2026-12-03

- Count browsable Devices entries in each category and omit object names that cannot be displayed as exact single-line identifiers.
- Distinguish a missing catalog, an empty category, and a printer change. Return to the top if a catalog refresh removes the current page.
- Retry live refresh when an existing Devices page is reopened after its timer failed to start.

## [7.3.206-dev] - 2026-12-02

- Label the last reported endstop readings when a query fails without a usable message or reports conflicting states for the same endstop.
- Collapse repeated identical endstop readings and recover a missing Close action or refresh timer when reopening Live Endstops.

## [7.3.205-dev] - 2026-12-02

- Wrap Studio Dark Tools tiles into a scrollable column on narrow screens.
- Ignore nested, disabled, and bubbled Tools tile actions.
- Stop live updates to deleted controls and restore missing tiles on reopen.

## [7.3.204-dev] - 2026-12-01

- Use one Wi-Fi reading per Setup render for the Network details, Review rows, and navigation checkmarks.
- Keep network and printer names on narrow Welcome and Review screens.
- Refresh Review after an unsuccessful Finish and identify the missing requirement or save failure.

## [7.3.203-dev] - 2026-12-01

- Keep Network responsive during Wi-Fi scans and discard results after leaving the page.
- Coordinate Setup scans with Network and release driver records on empty or failed retrieval.

## [7.3.202-dev] - 2026-11-30

- Keep a Wi-Fi password dialog tied to the network it displays until it closes.
- Focus the password field when the dialog opens and scroll connection errors into view for retry.
- Give Wi-Fi scan names and signal readings separate space, and release scan records after empty or failed retrievals.

## [7.3.201-dev] - 2026-11-29

- Keep Open and Dismiss tied to the visible notification and fit both actions on narrow screens.
- Restore missing controls when a notification repeats without adding another Event History entry.
- Drop a temporary confirmation if its dismiss timer cannot start.

## [7.3.200-dev] - 2026-11-29

- Hold Event History when scrolling back so new events do not move the view.
- Confirm before clearing recorded events.
- Restore the history list on reopen or refresh if its widgets were removed.

## [7.3.199-dev] - 2026-11-28

- Show missing or invalid Drybox readings as unavailable, including humidity outside its physical range.
- Keep Drybox program status tied to printer telemetry. Track repeat requests per command and leave Stop available after a new program request.

## [7.3.198-dev] - 2026-11-28

- Match Macro and Favorites taps to the displayed name even during catalog refresh.
- Guard Review and Run against disabled, removed, or unrelated controls.
- Recheck printer readiness and macro availability before sending; keep the review open if sending is blocked.

## [7.3.197-dev] - 2026-11-27

- Keep readings with the same TMC driver when rediscovery reorders the list, and discard readings for removed drivers.
- Show incomplete driver status when monitored flags are malformed. Keep valid fault and warning indications visible.
- Skip unusable or duplicate driver names and show invalid temperatures as unavailable.

## [7.3.196-dev] - 2026-11-27

- Keep the last reported Endstops readings visible during refresh and retry. Clear them when the printer disconnects, changes, or starts printing.
- Reject replies received after the query deadline, and distinguish malformed readings from a printer with no endstops.
- Resume sampling immediately when the printer is available again. Only the current Close button dismisses the dialog.

## [7.3.195-dev] - 2026-11-27

- Show missing Devices readings as unavailable or partially known. Display low fan percentages without scaling them a second time.
- Keep Devices readings tied to the catalog revision that supplied their row names. A stale page clears its rows once when the printer changes.
- Ignore disabled Devices controls and clicks forwarded from unrelated widgets.

## [7.3.194-dev] - 2026-11-27

- Catch up with large Console message bursts in small UI batches. Keep retained rows and reuse expired labels as the log wraps.
- Use the same incremental refresh after sending a command instead of rebuilding the entire history.
- Update Studio audits for batched Console loading and inline Bed Mesh readiness.

## [7.3.193-dev] - 2026-11-27

- Keep active-print thumbnail downloads tied to the printer and job that started them. Opening or closing File Details or opening Printer no longer interrupts that fetch.
- Let the latest open File Details selection take the next turn on the shared downloader. Print completion cancels only live preview work.
- Count a live thumbnail as ready after its image is accepted, so a successful File Details download cannot suppress a live retry.

## [7.3.192-dev] - 2026-11-27

- Deliver decoded Dashboard, Printer, and File Details previews on the UI timer. Keep preview persistence in the worker.
- Queue active-print and file-detail renders separately. Changing the browsed file or closing its details no longer discards an active-print render that already has its PNG.
- Recheck the current print job and printer before installing an active preview, including consecutive prints of the same file.

## [7.3.191-dev] - 2026-11-27

- Deliver fullscreen PNG previews on the UI thread after background fetching and decoding, keeping the original preview visible while waiting.
- Discard queued or completed fullscreen work when the lightbox closes or the printer changes. Rapid replacement keeps only the newest waiting request.
- Stop retrying fullscreen metadata after an explicit permission denial.

## [7.3.190-dev] - 2026-11-27

- Deliver decoded Files row thumbnails in small batches on the UI timer. A busy display can no longer drop a finished preview.
- Retry missing thumbnails on an unchanged refresh while keeping the existing rows, thumbnails, and scroll position.
- Preserve the full configured API key for thumbnail requests and release buffers for invalidated rows.

## [7.3.189-dev] - 2026-11-27

- Send Start Print requests in a background worker so the panel stays responsive.
- Recheck the reviewed printer and job immediately before submission. Keep a single request in flight and preserve the wait after an accepted or unconfirmed response.
- Only an accepted response for the still-open review can open Dashboard. Closing the review while sending leaves the request in progress.

## [7.3.188-dev] - 2026-11-27

- Stop writing the selected G-code path to flash when opening File Details; the old restore path is no longer used.
- Report an unreadable metadata response instead of carrying over an HTTP error from an earlier attempt.

## [7.3.187-dev] - 2026-11-26

- Use one File Details metadata worker and keep only the newest waiting selection.
- Stop retrying metadata requests after an explicit permission denial.

## [7.3.186-dev] - 2026-11-26

- Deliver File Details metadata on the next available UI tick so display activity cannot drop a completed result.
- Discard pending details when the dialog closes or printer changes, including on rapid reselection.

## [7.3.185-dev] - 2026-11-25

- Keep the last Files list visible during refresh and background failures, with a status in the breadcrumb.
- Avoid rebuilding unchanged file rows; preserve scroll when updated results stay in the same view.
- Discard outstanding file list requests and retire the index when closing Files.

## [7.3.184-dev] - 2026-11-25

- Report unconfirmed print starts separately from explicit rejections and briefly prevent repeat submissions.
- Reuse saved File Details thumbnails for an unchanged file without clearing the active print preview when browsing.

## [7.3.183-dev] - 2026-11-25

- Disable Stop Print and Cancel Object confirmations when the reviewed job or connection is no longer valid.
- Track pending object cancellations separately and recheck printer readiness after verifying the selected object.

## [7.3.182-dev] - 2026-11-25

- Keep Bed Mesh probing and profile-save dialogs in sync with printer readiness and current mesh availability.
- Recheck profile ownership before refreshing a mesh and read the latest mesh before opening saved profiles.
- Update connection controls tests to use the real probing review.

## [7.3.181-dev] - 2026-11-25

- Isolate Files row thumbnails by saved printer connection and file revision.
- Use the current Moonraker file size and modification time when reusing a File Details thumbnail. Fetch live when the identity is unavailable.

## [7.3.180-dev] - 2026-11-24

- Retire RAM and SD previews when a printer connection changes, even when the host and port stay the same. Profile names and camera edits retain their previews.
- Save a non-secret profile revision with new SD previews so they remain tied to the same saved connection after restart.

## [7.3.179-dev] - 2026-11-24

- Match inactive chooser-card previews to the observed G-code path. Read the path and status together, and clear image retry backoff when the observed file changes.
- Preserve the last confirmed observation after a single missed probe and reject results from before an inactive connection edit.

## [7.3.178-dev] - 2026-11-24

- Dashboard, Printer, and the active chooser card match cached previews to the current G-code path. Keep matching images across retries and avoid rebinding unchanged Dashboard previews.
- Remove the old Dashboard image when a print ends without interrupting an open File Details preview. Fullscreen preview opens the file actually pictured.

## [7.3.177-dev] - 2026-11-24

- Save each profile preview and its identity in one record. Recover the previous record across a failed FAT replacement and continue reading older SD caches.
- Reject saves after a connection edit, serialize SD work per profile, and move saved preview deletion off the display thread.

## [7.3.176-dev] - 2026-11-24

- Fetch live print thumbnail metadata in the download worker and decode SD-restored previews without holding the display lock.
- Treat consecutive prints of the same file as separate preview requests and reject downloads and renders from the older print.

## [7.3.175-dev] - 2026-11-24

- Decode PNGs for active prints and File Details off the display lock. Reuse the decoded pixels across preview surfaces and persist the snapshot from the worker.
- Keep only the latest waiting preview and discard results when the request or printer changes. Browsing files during a print leaves its preview intact.

## [7.3.174-dev] - 2026-11-22

- Decode and scale PNGs for fullscreen previews and inactive printers in the chooser without holding the display lock.
- Skip fullscreen decoding when the preview closed during download, reject stale results after decoding, and synchronize worker access to the chooser preview cache.

## [7.3.173-dev] - 2026-11-22

- Decode Files row PNG previews in the worker without holding the display lock. Keep the same aspect fit and RGB565 cache.
- Cancel queued thumbnails when leaving or refreshing Files and reject stale results. Reuse completed previews for unchanged files.

## [7.3.172-dev] - 2026-11-22

- Telemetry charts stop reading history once they reach the selected time window and defer routine plot rebuilds during scrolling.
- Keep the held graph and selected tool through a temporary disconnect. Reject offline samples even if the last live-data flag has not cleared.

## [7.3.171-dev] - 2026-11-22

- Append small bursts of Console lines without rewriting retained history, even when the buffer wraps or a filter is active.
- Pause Console list updates during touch scrolling, then pick up new lines on the next refresh.

## [7.3.170-dev] - 2026-11-22

- Parse Moonraker file lists in the background so large JSON responses do not block touch input during parsing.
- Defer file list changes during a press, scroll, or search, and coalesce server notifications while a load is already in progress.

## [7.3.169-dev] - 2026-11-21

- Update Event History from a consistent snapshot and retain existing rows while new events arrive, including when the bounded log is full.
- Show unavailable speed, flow, and toolhead positions as dashes instead of stale or invalid values; skip unchanged Printer telemetry labels.

## [7.3.168-dev] - 2026-11-20

- Keep the visible notice and its buttons in place when another notice queues behind it. Urgent faults still take priority.
- Skip unchanged Dashboard readings, elapsed/remaining text, Printer progress and Wi-Fi status updates to avoid unnecessary redraw work.

## [7.3.167-dev] - 2026-11-20

- Service due touchscreen polls before UI refresh work so a short tap is less likely to be missed when both are ready at the same time.

## [7.3.166-dev] - 2026-11-20

- The first touch wakes a blanked panel even if a printer-offline notice appeared while it was blanked. A held wake touch cannot activate the notice.

## [7.3.165-dev] - 2026-11-20

- Studio Dashboard and Printer use the two-nozzle text style for bed and single-nozzle targets while leaving their current readings at 48 px.

## [7.3.164-dev] - 2026-11-20

- Keep the Studio bed temperature at the single-nozzle size on both Dashboard and Printer.
- Use the same current/target display for the bed and single nozzle on both Studio pages.

## [7.3.163-dev] - 2026-11-20

- Keep Studio Dashboard and Printer temperatures at consistent sizes as readings change.

## [7.3.162-dev] - 2026-11-20

- Keep the Studio Dashboard bed and single-nozzle temperatures at the original large size, with targets below.

## [7.3.161-dev] - 2026-11-20

- Match the single-nozzle temperature size to the bed in Studio.
- Show current and target temperatures to one decimal place on Dashboard and Printer.

## [7.3.160-dev] - 2026-11-20

- Restore the large bed temperature on Studio Dashboard and Printer while keeping the current/target format.

## [7.3.159-dev] - 2026-11-20

- Match the bed and single-nozzle temperature displays to the tool list on Dashboard and Printer.

## [7.3.158-dev] - 2026-11-20

- Size the tool readings on Dashboard and Printer to the number of detected hotends.
- Keep the full Printer progress percentage visible at 100%.

## [7.3.157-dev] - 2026-11-20

- Show current and target temperatures for up to four detected hotends on Dashboard and Printer.
- Give Printer progress a clearer percentage and a progress bar.

## [7.3.156-dev] - 2026-11-19

- Open Console before loading retained history and show recent messages first when Follow is on.

## [7.3.155-dev] - 2026-11-19

- Make Console temperature visibility explicit and filter reports with custom sensor IDs.

## [7.3.154-dev] - 2026-11-19

- Keep Console and calibration history reads ordered while new messages arrive.
- Reuse unchanged Console rows on refresh.

## [7.3.153-dev] - 2026-11-19

- Retain up to 256 Console output entries in PSRAM, with a 64-entry internal memory fallback.

## [7.3.152-dev] - 2026-11-19

- Close the TMC driver dropdown when live data is lost or the driver list changes.
- Guard Motion Diagnostics actions and measurement editor events against stale or unrelated controls.

## [7.3.151-dev] - 2026-11-19

- Keep Bed Mesh calibration and profile dialogs from overlapping.
- Recheck printer ownership, network availability and live idle state immediately before sending Bed Mesh commands.

## [7.3.150-dev] - 2026-11-19

- Keep rejected Bed Mesh calibration confirmations open for retry.
- Show pending calibration, prevent overlapping requests after reopening, and report when a new mesh has not arrived.

## [7.3.149-dev] - 2026-11-18

- Recheck live Bed Mesh data on confirmation and require a fresh review if the mesh changed or the profile disappeared.
- Block Load while a Bed Mesh editor or confirmation is open.

## [7.3.148-dev] - 2026-11-18

- Keep brief active and background connection interruptions from generating offline/reconnected notification pairs; sustained loss warns after ten seconds.
- Preserve the distinction between a reachable Moonraker and a disconnected Klipper, with a specific warning if Klipper remains disconnected.

## [7.3.147-dev] - 2026-11-17

- Show the active extruder in filament recovery and block stale actions if the tool changes.
- Recheck readiness immediately before dispatch and follow live print status after Resume.

## [7.3.146-dev] - 2026-11-17

- Record normal print completion in Event History without opening a notification.
- Preserve Moonraker reachability when printer telemetry goes stale on a connected socket.

## [7.3.145-dev] - 2026-11-17

- Keep manual probe and Axis Twist adjustments open after rejected moves, accepts or aborts.
- Recheck printer ownership for manual actions, homing and capability for Probe Accuracy, and the active tool for PA tower setup.

## [7.3.144-dev] - 2026-11-17

- Revalidate the active confirmation and printer before sending PID, custom macro, screw tilt and gantry leveling commands.
- Start result tracking only after the command passes those checks so an abandoned confirmation leaves prior results intact.

## [7.3.143-dev] - 2026-11-17

- Keep read-only resonance and sensor checks from completing or enabling Save based on unrelated console save hints.
- Verify the confirmation, current results and active printer again before sending SAVE_CONFIG.

## [7.3.142-dev] - 2026-11-17

- Guard Shaper, Resonance and Sensor dispatch against stale dialogs and unrelated clicks.

## [7.3.141-dev] - 2026-11-17

- Choose X, Y, or both axes before running Input Shaper calibration.

## [7.3.140-dev] - 2026-11-17

- Show the Shaper calibration action when Klipper advertises SHAPER_CALIBRATE.

## [7.3.139-dev] - 2026-11-16

- Clear stalled Dashboard camera frames and report stream startup failures.
- Restart Camera FPS measurement after a feed interruption.

## [7.3.138-dev] - 2026-11-16

- Reject oversized Wi-Fi passwords in Network without truncating input.
- Keep Setup Review in sync with Wi-Fi address readiness and handle full-length network names consistently.

## [7.3.137-dev] - 2026-11-16

- Require an address before verifying Setup Wi-Fi and reject passwords that would be truncated.
- Keep Setup navigation and Continue/Skip actions bound to their current controls.

## [7.3.136-dev] - 2026-11-16

- Recover the saved sleep timeout if its timer cannot start.
- Show retry feedback when the theme chooser cannot open, and visible validation for oversized update URLs.

## [7.3.135-dev] - 2026-11-16

- Offer manual Event History refresh if live follow cannot start.
- Label static Printers and Tools status when live update timers cannot start, and retry when opened again.

## [7.3.134-dev] - 2026-11-16

- Report print completion when telemetry resumes for the same observed job and Moonraker stayed reachable.

## [7.3.133-dev] - 2026-11-15

- Keep live telemetry gaps from triggering Offline notices while Moonraker is reachable.

## [7.3.132-dev] - 2026-11-15

- Suppress duplicate print completion notices and history entries when printer status briefly changes after a job finishes.

## [7.3.131-dev] - 2026-11-14

- Disable macro actions and label Devices readings as a snapshot if live refresh cannot start.

## [7.3.130-dev] - 2026-11-15

- Keep the last reported bed mesh inspectable and disable printer actions if refresh cannot start.
- Restore coverage of live Tools diagnostic transitions in the host test.

## [7.3.129-dev] - 2026-11-15

- Mark Console live updates unavailable and disable command entry if refresh cannot start.

## [7.3.128-dev] - 2026-11-15

- Keep filament recovery target controls and sensor readings in sync with recovery availability.

## [7.3.127-dev] - 2026-11-15

- Keep Toolhead commands disabled when live readings cannot refresh.

## [7.3.126-dev] - 2026-11-15

- Keep hotend and filament sensor actions unavailable when live refresh cannot start.

## [7.3.125-dev] - 2026-11-15

- Handle refresh startup failure in Probe Accuracy, Motion Limits, TMC diagnostics, and the axis distance calculator.

## [7.3.124-dev] - 2026-11-15

- Explain when Live Endstops cannot start refreshing and skip the unmonitored query.

## [7.3.123-dev] - 2026-11-15

- Disable filament recovery commands if live refresh cannot start, and retain action ownership during refresh.

## [7.3.122-dev] - 2026-11-15

- Disable Lighting controls if refresh cannot start, and clear stale readings when live lighting data is unavailable.

## [7.3.121-dev] - 2026-11-15

- Keep file print review and expanded details retryable after popup allocation failure, and ignore actions from unrelated or deleted print controls.

## [7.3.120-dev] - 2026-11-15

- Show retry feedback and skip metadata fetch when Files cannot open file details.

## [7.3.119-dev] - 2026-11-15

- Reserve result timers before starting Dashboard preview rendering and file thumbnail downloads.

## [7.3.118-dev] - 2026-11-15

- Keep Dashboard camera startup retryable when its refresh timer cannot open.
- Retire the Files result timer when the list worker cannot start.

## [7.3.117-dev] - 2026-11-15

- Keep the Camera page retryable when it cannot allocate its refresh timer.

## [7.3.116-dev] - 2026-11-15

- Keep encrypted backup and restore verification retryable when progress tracking cannot open.

## [7.3.115-dev] - 2026-11-15

- Keep Firmware releases retryable when the panel cannot allocate its result timer.

## [7.3.114-dev] - 2026-11-15

- Keep printer profile connection tests, camera tests, and camera searches retryable if the panel cannot prepare to track the result.

## [7.3.113-dev] - 2026-11-15

- Keep Setup Wi-Fi scans, connection verification, camera discovery, and stream tests retryable if the panel cannot allocate a result timer.

## [7.3.112-dev] - 2026-11-15

- Bring failed print estimate saves, printer profile and certificate errors, backup restore startup failures, and rejected Bed Mesh actions into view.

## [7.3.111-dev] - 2026-11-15

- Bring Settings dialog errors into view when a save, theme refresh, theme removal, or reset fails.

## [7.3.110-dev] - 2026-11-14

- Keep sleep timeout save failures visible beside the unchanged setting until a save succeeds.

## [7.3.109-dev] - 2026-11-14

- Keep an inline brightness warning visible when the live change could not be saved.

## [7.3.108-dev] - 2026-11-14

- Clearly mark finished backup and restore operations and remove the progress bar after failures.

## [7.3.107-dev] - 2026-11-14

- Explain firmware release check failures and offer Retry when the check cannot start.

## [7.3.106-dev] - 2026-11-14

- Explain why Calibration controls are disabled and retain the current status when revisiting the page.

## [7.3.105-dev] - 2026-11-14

- Clarify Bed Mesh empty and disconnected states. Show actions that are available and label the last reported mesh before the profile name.

## [7.3.104-dev] - 2026-11-14

- Distinguish a drybox that is not configured from Klipper startup, printer faults and lost connections.

## [7.3.103-dev] - 2026-11-14

- Show live connection status in Devices even when the device list has not changed.

## [7.3.102-dev] - 2026-11-14

- Keep Camera Retry available while automatic reconnect waits for a usable frame.

## [7.3.101-dev] - 2026-11-14

- Show Klipper readiness and faults in Console, and explain how to recover from an empty filtered view.

## [7.3.100-dev] - 2026-11-14

- Show distinct Macros messages when a printer is offline, waiting for Klipper, or loading the macro catalog.

## [7.3.99-dev] - 2026-11-14

- Give Files clear retry guidance for missing Wi-Fi, unavailable printers, access denial and file list failures.

## [7.3.98-dev] - 2026-11-14

- Separate Wi-Fi and printer connection status on Network. Show a credential hint for an HTTP access denial and clear old HTTP codes when Wi-Fi drops.

## [7.3.97-dev] - 2026-11-14

- Show completed and cancelled prints explicitly on Dashboard and Printer. Clear the ETA for both outcomes and avoid showing stale progress after cancellation.

## [7.3.96-dev] - 2026-11-14

- Show when Dashboard print status is unavailable, and distinguish Klipper startup and faults from lost connections in the chooser and machine banners.

## [7.3.95-dev] - 2026-11-14

- Retire cached printer health, pending probe results and retry delays when a profile’s connection settings change.

## [7.3.94-dev] - 2026-11-14

- Keep HTTP errors and rejected status payloads from marking inactive printers offline. Measure retry delays from the end of the request.

## [7.3.93-dev] - 2026-11-14

- Discard printer status and preview requests from before a tablet Wi-Fi reconnect. Reset the inactive worker retry timers when it observes the new connection.

## [7.3.92-dev] - 2026-11-14

- Verify printer status before downloading chooser previews. Defer the active print thumbnail while the chooser is open and ignore inactive probe results when the tablet loses its network.

## [7.3.91-dev] - 2026-11-14

- Keep the known total layer visible on Dashboard and Printer while the current layer is unknown. Clear Printer layer counts when offline.

## [7.3.90-dev] - 2026-11-11

- Preserve the reported current layer when it exceeds the estimated total. Dashboard and Printer show the known current layer with an unknown total.

## [7.3.89-dev] - 2026-11-11

- Allow a Z-based layer estimate after printing starts even if Klipper reports layer zero and file progress is unavailable.

## [7.3.88-dev] - 2026-11-11

- Show an unknown layer during a live print when only the total layer count is known.

## [7.3.87-dev] - 2026-11-11

- Hide Dashboard print metrics until live telemetry is available. Cached layer metadata can no longer display layer zero during a disconnect.

## [7.3.86-dev] - 2026-11-11

- Show a paused ETA whenever live printer status confirms a pause, even without a valid clock or current estimate.

## [7.3.85-dev] - 2026-11-11

- Preserve Files search when retrying a failed first load on the same printer.

## [7.3.84-dev] - 2026-11-11

- Return to the nearest listed parent when a successful Files refresh no longer contains the open folder. Keep the current search and avoid guessing when the index is full.
- Reject overlong folder paths instead of silently truncating them.

## [7.3.83-dev] - 2026-11-11

- Show case-distinct and long folder names in Files, and remove the separate 24-folder display cap.
- Break date and size sort ties by filename.

## [7.3.82-dev] - 2026-11-11

- Fall back to the first available camera when the saved default cannot be read, and ignore invalid camera view flags.

## [7.3.81-dev] - 2026-11-11

- Validate saved camera strings before use. An invalid label falls back to the numbered name; an invalid URL leaves the camera unavailable.

## [7.3.80-dev] - 2026-11-11

- Refuse camera view saves when the camera is missing or its saved URL cannot be read.

## [7.3.79-dev] - 2026-11-10

- Clear a removed camera’s rotation, mirror settings, and saved default selection if it was the default. Ordinary camera edits retain these settings.

## [7.3.78-dev] - 2026-11-10

- Clear leftover camera metadata before adding a printer to an unused slot, so it cannot inherit the removed printer’s cameras or view preferences.

## [7.3.77-dev] - 2026-11-10

- Apply the saved accent choice in Studio Dark, including Settings chevrons, outlined actions, and the selected row in the accent chooser. Theme Default restores the Studio palette.

## [7.3.76-dev] - 2026-11-10

- Reject primary camera URL edits for unused printer slots instead of reporting a save that disappears on reload.
- Reject overlong printer names before storage access instead of silently truncating them; preserve default and exact-limit names.

## [7.3.75-dev] - 2026-11-10

- Retry failed Setup progress reads and prevent step saves from overwriting an unread checklist. A saved completion flag still takes precedence.

## [7.3.74-dev] - 2026-11-10

- Retry loading the remembered Custom OTA URL after a temporary storage failure. Missing or empty settings still use the configured default.

## [7.3.73-dev] - 2026-11-09

- Retry transient storage failures when loading print progress, remaining-time and ETA preferences instead of permanently caching defaults.
- Settle genuinely absent settings to defaults, retain failed-save rollback, and keep demo selections isolated from stored live preferences.
- Exercise retry, absence, save and demo behavior under ASan/UBSan alongside existing estimate and telemetry coverage.

## [7.3.72-dev] - 2026-11-08

- Retire obsolete connection cards when a printer profile is deleted or its name, endpoint, API key or TLS setting changes, preserving Event History and unrelated faults.
- Rebaseline background notification observers on complete connection identity instead of host/port alone, preventing stale-profile recovery alerts.
- Retire old active-printer connection actions on same-slot configuration-generation changes.
- Share connection-card retirement between active/background observers and reset stale overflow state when their queue becomes empty.
- Retain genuine Quiet-mode loss warnings and normal recovery logging/debounce behavior.

## [7.3.71-dev] - 2026-11-08

- Quote macro parameter values containing hash characters so Klipper-style comment parsing preserves the value and following parameters.
- Recheck the reviewed macro against the discovered catalog before Run; disable unavailable reviews and retain exact commands for retry.
- Centralize exact-name membership under the macro controller lock and reuse it from regular and custom-calibration macro dialogs.
- Add parser round-trip, catalog-query, stale-review and native macro workflow checks.

## [7.3.70-dev] - 2026-11-08

- Reject encoded NUL characters in shared bounded JSON ingress so object keys and identifiers cannot alias shorter C strings; retain literal backslashes and ordinary Unicode.
- Ignore lighting status envelopes carrying an error field instead of allowing them to confirm a pending command.
- Retire lighting slider gestures when detected availability changes, including disappear/return between UI refreshes; unchanged discovery preserves valid gestures.
- Align the older deep-failure audit with the shared firmware-version and JSON parsers, retaining its worker, mutex, task and theme-read checks.

## [7.3.69-dev] - 2026-11-08

- Retire active mesh and saved-profile metadata when the active printer runtime resets, using the telemetry-to-mesh lock order and retaining reusable buffers.
- Honor Klipper `[[]]` mesh-clear responses; reject malformed retained grid cells/rows instead of substituting zero-height points.
- Fail closed if the Bed Mesh mutex could not be created, and preserve allocated buffers during reinitialization.
- Disable stale Save/Remove confirmations with local feedback and clear the old rendered surface when only saved profiles remain.
- Extend real parser, runtime-reset, profile-dialog and renderer regression coverage.

## [7.3.68-dev] - 2026-11-08

- Classify Console severity using response prefixes, retaining explicit Klipper errors while avoiding failures caused by keywords embedded in informational output.
- Prevent warning messages, SAVE_CONFIG HELP descriptions and similarly named macro identifiers from enabling calibration Apply & Restart.
- Complete resonance-test sessions on the final CSV-written response without enabling persistence or later reporting a false waiting timeout.
- Keep response interpretation in Console and completion/save policy in the calibration session controller; exercise their real ingestion pipeline under ASan/UBSan.

## [7.3.67-dev] - 2026-11-08

- Exclude extruder_stepper motors and empty generic-heater names from PID selection.
- Revalidate the reviewed PID heater and custom calibration macro against the current discovered catalog before starting a session or sending a command.
- Preserve confirmation/retry feedback for unavailable selections; catalog reordering retains the originally reviewed name.

## [7.3.66-dev] - 2026-11-08

- Reject camera discovery results after the target profile changes, including inactive-profile edits that do not advance the active configuration generation.
- Skip queued webcam probes after active configuration changes and clear copied credentials when results are consumed/discarded or task creation fails.
- Report partial camera import failures instead of claiming successful saves; retain Find/Scan retry actions.
- Publish discarded-result status so profile/setup dialogs retire stale waiting timers. Keep the native provider aligned with import-failure feedback.
- Repair native Network helper inclusion and local discovery timer ownership/running-state integration after prior firmware refactors.

## [7.3.65-dev] - 2026-11-07

- Protect an incompletely read printer-profile collection from ordinary writes, avoiding API-key/camera erasure and silent default-port persistence after NVS read errors.
- Refuse guessed/default connections after unreadable required profile/schema/active-selection data; retain fail-closed TLS behavior and genuine first-run/legacy compatibility.
- Validate returned Wi-Fi and profile string lengths/termination before using saved values.
- Report profile recovery guidance locally and refuse new plain/encrypted exports of incomplete settings while preserving existing backups and explicit full restore.

## [7.3.64-dev] - 2026-11-07

- Prefer validated Moonraker metadata layer_count over height-derived totals and account for first_layer_height in current/total layer estimates.
- Round up partial final layers instead of dropping them from height-derived totals.
- Source active-print layer metadata from the existing file/job/profile-owned background cache, removing the obsolete thumbnail layer cache/getter.
- Fence Dashboard metadata by job revision and printer generation; test first-layer math, parser bounds, late metadata and stale snapshots.

## [7.3.63-dev] - 2026-11-07

- Keep absent/zero print layers at zero during preparation instead of converting probing/raised Z into a layer when file progress advances.
- Gate layer estimation on print-duration and available filament-use evidence, sharing the same policy between Dashboard and Printer.
- Preserve positive Klipper layer reports and test the preparation-to-print transition, invalid telemetry and existing external-start fallback.

## [7.3.62-dev] - 2026-11-07

- Preserve Klipper coordinate/extrusion modes, parsing offsets and feedrate after successful Toolhead jog and manual extrusion scripts, using a dedicated saved state and MOVE=0 restore.
- Format complete scripts before copying to caller buffers; reject insufficient space with cleared output.
- Keep offline demo movement compatible with the wrapped commands and verify state preservation, exact UI dispatch and malformed-script rejection.

## [7.3.61-dev] - 2026-11-07

- Reject generic nozzle temperature commands when the active hotend changed after the dialog opened; reopening refreshes the target.
- Reject disabled, foreign and bubbled-child preset button events before dispatch.
- Cover stale preset/custom targets, reopening, explicitly selected heaters and valid fan presets with the real LVGL popup implementation.

## [7.3.60-dev] - 2026-11-07

- Save accessibility options with one NVS handle and a single commit after all four key writes, rather than committing each option separately.
- Retain live options on failed saves and cover every storage failure boundary plus retry with a staged-NVS regression fixture.

## [7.3.59-dev] - 2026-11-07

- Update the remembered custom OTA URL only after a successful NVS commit; reject truncation and skip unchanged saves.
- Use C atomics for OTA running/cancel flags shared between UI and worker cores.
- Reject embedded-NUL release captures and GitHub header setup failures, preserving the previous catalog and allowing retry.

## [7.3.58-dev] - 2026-11-06

- Wipe owned backup JSON strings, serialized plaintext and temporary configuration snapshots before releasing them on export, preflight, restore and rollback paths.
- Reject backup passphrases exceeding 96 UTF-8 bytes before copying or starting work; align form guidance with the crypto worker’s byte limits.
- Add production backup cleanup and worker lifecycle fault-injection coverage, retaining existing restore rotation and dialog checks.

## [7.3.57-dev] - 2026-11-06

- Reject overlong absolute camera URLs instead of silently shortening them, and reject unsupported URI schemes instead of treating them as relative proxy paths.
- Build discovered webcam entries in cleared temporary slots so missing or rejected snapshot URLs cannot retain previous scan data.
- Clear truncated relative snapshot output and reject webcam error envelopes even when they contain a result list.

## [7.3.56-dev] - 2026-11-06

- Verify Moonraker endpoint identity/readiness from complete bounded JSON instead of keyword matches in a truncated response prefix.
- Honor a later non-ready printer-info state, decode escaped identities correctly and reject JSON errors, trailing data, oversized/deep and embedded-NUL probe replies.
- Reject API-key setup failure in endpoint/webcam probes and live polling before network ownership or transmission; reject embedded NULs in live status captures.

## [7.3.55-dev] - 2026-11-06

- Stop print-start requests if Content-Type, API-key or body setup fails, returning the setup error without sending or acquiring the shared lane.
- Stop authenticated shared/exclusive GET requests when API-key header setup fails; retain cleared data/length/status outputs and caller-owned exclusive cleanup.
- Refresh request-boundary tests to use production state/capture types and cover the full 255-byte metadata filename encoding limit.

## [7.3.54-dev] - 2026-11-06

- Route standalone RESTART through Moonraker’s host-restart API on WebSocket and HTTP, alongside the existing firmware-restart route.
- Recognize standalone recovery commands surrounded by blank/comment lines without redirecting parameterized or multi-command scripts; retain M112 priority.
- Abort command requests when Content-Type, API-key or body setup fails, reporting the setup error without transmission or network-lane acquisition.

## [7.3.53-dev] - 2026-11-06

- Preserve an explicit G28 homing prerequisite when a calibration action resolves to a detected printer macro.
- Cover all calibration aliases and the real screws/gantry UI-to-resolver path; retain unprefixed actions, literal parameterized scripts and standard fallbacks.

## [7.3.52-dev] - 2026-11-05

- Publish Setup Wi-Fi scan records and completion with one atomic result handoff, preventing a previous worker from clearing the next scan’s busy state.
- Distinguish scan/start/result-read failures from a successful scan with no networks; preserve retries and close/reopen behavior.

## [7.3.51-dev] - 2026-11-05

- Forward captured printer API keys through Files-row, fullscreen, selected-file and inactive-printer thumbnail downloads.
- Capture/scrub selected-file download credentials and reject launch if the active endpoint or generation changes during preparation.
- Clear quiet-download output pointers/lengths before network ownership acquisition fails; preserve explicit anonymous compatibility APIs.

## [7.3.50-dev] - 2026-11-05

- Use each inactive printer’s captured API key for its status/metadata requests instead of retaining the active startup key.
- Discard background results after inactive endpoint, key, transport or configured-state changes, without forcing an active-printer reconnect.
- Hide health cached for a different endpoint, reconcile inactive edits on each polling turn, and avoid carrying old-endpoint retry delays into unknown health.

## [7.3.49-dev] - 2026-11-05

- Treat unchanged profile connection fields and primary camera URLs as successful no-op saves without flash writes or generation changes.
- Rebind the active connection after profile editing only when configuration generation changes, including accepted partial saves.

## [7.3.48-dev] - 2026-11-05

- Reject file selections that exceed the thumbnail session path capacity before changing selected file, cached selection or preview state.
- Report the path-length failure on Files and safely support selecting the existing session buffer.

## [7.3.47-dev] - 2026-11-05

- Retire deleted print-time preference controls and disable Save when required fields are missing.
- Reject duplicate/disabled save actions and fence storage completion to its original dialog, preserving replacements and retry selections.

## [7.3.46-dev] - 2026-11-05

- Timestamp authoritative/demo printer-health snapshots and clear freshness on explicit offline or unknown results.
- Debounce the active-to-inactive notification baseline so brief printer-selection gaps do not fabricate Reconnected notices; retain confirmed loss/recovery behavior.

## [7.3.45-dev] - 2026-11-05

- Keep inactive-printer health checks running when the active printer is offline; defer thumbnail downloads during reconnection.
- Show Verifying in the chooser once inactive live state expires instead of retaining an old Printing/Paused label.

## [7.3.44-dev] - 2026-11-05

- Keep manual Moonraker verification and LAN discovery restartable after fast worker completion or task-creation failure.
- Reject oversized endpoint hosts/API keys before copying them; clear temporary verification API keys after completion or failed startup.
- Publish discovery running/cancellation state atomically and update older worker fixtures for task-handle-free startup.

## [7.3.43-dev] - 2026-11-05

- Keep the live camera stream restartable after early worker exit, queue allocation failure, or task-creation failure.
- Reject oversized camera stream URLs and reject failed headers/non-200 HTTP responses before reading video data.
- Release the shared transport if a camera stop arrives while acquiring it.

## [7.3.42-dev] - 2026-11-05

- Keep camera tests and discovery restartable when their workers finish before task creation returns; protect results while consumers copy them.
- Clear discovery API keys after probing and turn binary lighting outputs fully on regardless of remembered PWM brightness.

## [7.3.41-dev] - 2026-11-05

- Clear stale Wi-Fi scan rows on rescan and keep result status across Network refreshes.
- Make unnamed scan results non-selectable and keep inline rows out of popup selection state.

## [7.3.40-dev] - 2026-11-04

- Show “ETA paused” on Dashboard instead of a finish time that assumes immediate resume.

## [7.3.39-dev] - 2026-11-04

- Mark Dashboard ETAs after local midnight with a day offset, including across daylight-saving changes.

## [7.3.38-dev] - 2026-11-04

- Theme the Print progress & time fields and expanded option lists using the shared selector styles.
- Give the Cancel Object confirmation button room for its label at larger text sizes.

## [7.3.37-dev] - 2026-11-04

- Load active-job estimate metadata independently of thumbnail previews and retry temporarily unavailable metadata in the background.

## [7.3.36-dev] - 2026-11-04

- Add four print progress modes and independent time-remaining and ETA source selections in Settings.
- Read file position, slicer progress, and filament usage through WebSocket and HTTP fallback. Match file metadata to the current job before using it.

## [7.3.35-dev] - 2026-11-04

- Keep Dashboard and Printer progress consistent and hide stale Dashboard print details when the connection is offline.
- Show placeholders for invalid elapsed and remaining times instead of converting them to integers.

## [7.3.34-dev] - 2026-11-04

- Keep demo commands from changing simulated hardware while offline or after shutdown.
- Reject malformed demo heater, fan, motion, offset, and filament sensor commands.

## [7.3.33-dev] - 2026-11-04

- Honor OTA cancellation up to the start of firmware validation and keep overlapping starts out of the progress dialog.
- Reject short reads and trailing data if a plain or encrypted backup changes size during restore.

## [7.3.32-dev] - 2026-11-04

- Reject oversized Console commands without changing or sending the input, and preserve complete commands in history.

## [7.3.31-dev] - 2026-11-04

- Discard thumbnail downloads invalidated by printer or preview changes before the display adopts the image.
- Give Files detail priority over background live thumbnail refresh while the dialog is open.

## [7.3.30-dev] - 2026-11-04

- Key SD thumbnail PNGs by printer endpoint and both paths to keep unrelated previews separate.
- Reject oversized thumbnail requests before allocating a transfer buffer, and use the shared encoder for live metadata.

## [7.3.29-dev] - 2026-11-04

- Stop retired Files row and fullscreen preview jobs before downloading the image if metadata returns after a printer switch or view change.
- Preserve Files preview slots and cache revisions when a queue submission needs a retry.

## [7.3.28-dev] - 2026-11-04

- Skip invalid or oversized thumbnail paths before selecting a preview. Files rows still prefer smaller suitable images; other previews use the largest usable original.
- Share thumbnail selection and URL encoding across preview consumers. Reject a path that cannot be encoded in full.

## [7.3.27-dev] - 2026-11-04

- Discard Lighting slider gestures interrupted by reconnects or canceled touches, and remember brightness when reopening Lighting on the same printer.
- Clear pending Lighting controls when the printer no longer reports the light.
- Require matching live Speed/Flow readings to confirm a change and discard gestures interrupted by an observed disconnect.

## [7.3.26-dev] - 2026-11-04

- Retire Toolhead controls and hotend activation confirmations when the observed print job changes.
- Reject invalid or truncated jog, extrusion, and runtime Z offset commands.

## [7.3.25-dev] - 2026-11-03

- Drop speed and flow gestures and pending values when the observed print job changes.
- Require a fresh temperature or fan dialog after a job change, and bound displayed inputs before integer conversion.

## [7.3.24-dev] - 2026-11-03

- Share Pause dispatch and duplicate suppression between Dashboard and Printer, scoped to the observed print job.
- Require a fresh Filament Recovery dialog after a job or printer change.
- Advance the demo job revision on simulated job changes so those guards also work in demo mode.

## [7.3.23-dev] - 2026-11-03

- Suppress duplicate Start Print requests while an accepted request is waiting for live status.
- Require a fresh print review after the observed job changes.

## [7.3.22-dev] - 2026-11-03

- Start the exact G-code path shown in print review instead of reading the shared preview selection at dispatch time.

## [7.3.21-dev] - 2026-11-03

- Bind Stop Print and Cancel Object confirmations and duplicate-send guards to the observed print job.

## [7.3.20-dev] - 2026-11-03

- Use Cancel Object consistently in the object list, confirmation, and command feedback.

## [7.3.19-dev] - 2026-11-03

- Escape discovered object names when building Moonraker WebSocket subscriptions.
- Reject object exclusion names containing G-code delimiters or quoting characters.

## [7.3.18-dev] - 2026-11-03

- Reject out-of-range live measurements and invalid Drybox program codes before publishing them.
- Validate toolhead and object map coordinates and bound the map projection to the display area.

## [7.3.17-dev] - 2026-11-03

- Decode live HTTP telemetry and inactive printer status from their exact Moonraker objects.
- Validate metadata before using file details, layer estimates, or thumbnail paths.
- Reject truncated downloads and HTTP text with embedded NUL bytes; keep the status-only connection probe independent of response size.

## [7.3.16-dev] - 2026-11-03

- Require complete, bounded WebSocket JSON objects and exact numeric response IDs.
- Keep discovered controls and configuration intact when a discovery reply is malformed or reports an error.
- Parse WebSocket response routing once before handing the result to its owner.

## [7.3.15-dev] - 2026-11-03

- Retry saved CA certificate reads after temporary NVS failures instead of caching the failure until reboot.
- Reject incomplete or malformed stored CA strings before publishing trust material.
- Exercise actual CA storage, import preservation and HTTPS/WSS recovery under storage/allocation faults.

## [7.3.14-dev] - 2026-11-03

- Preserve the full supported macro command through WebSocket and HTTP JSON escaping.
- Reject oversized semantic actions instead of silently dispatching a shortened command.
- Share command capacity between the macro builder, action resolver and transport envelopes.

## [7.3.13-dev] - 2026-11-02

- Use the bounded firmware-identity version parser for OTA stable release tags and retire the duplicate sscanf parser.
- Require bounded, complete JSON release catalogs.
- Reject invalid, fractional or out-of-range asset sizes before integer conversion.

## [7.3.12-dev] - 2026-11-02

- Resolve metadata thumbnail paths against the G-code parent directory before encoding.
- Apply the same folder-aware resolution to rows, details, fullscreen and inactive-printer previews.
- Increase selected-preview encoding capacity for resolved paths.
- Add nested-folder metadata and real row-fetch regressions.

## [7.3.11-dev] - 2026-11-02

- Carry supported filenames through URL encoding, metadata HTTP requests and JSON print-start requests without truncation.
- Strictly parse bounded file lists, skip overlong paths and malformed entries, and report invalid responses locally.
- Remove the obsolete path-scraping fallback and its public interface.
- Bound numeric metadata before integer conversion and ignore non-finite/negative file statistics.

## [7.3.10-dev] - 2026-11-02

- Reject stale live device updates if the catalog is replaced during formatting.
- Ignore non-finite device readings and driver fault flags.
- Reject fractional or non-finite endstop request IDs before conversion.
- Share strict bounded JSON parsing between Console and Lighting.
- Keep malformed Lighting documents from acknowledging pending changes.

## [7.3.9-dev] - 2026-11-02

- Open macro run dialogs only on short taps, so releasing a Favorite long press does not open a dialog.
- Keep Favorite feedback inline after the row list refresh.
- Reject Favorite gestures behind an open macro dialog or from a stale printer page.
- Exercise real LVGL press/hold/release sequences for Favorite add and remove.

## [7.3.8-dev] - 2026-11-02

- Bound Console notification scanning to the supplied frame length and validate complete, bounded JSON.
- Validate stored macro favorites before string comparisons and retry failed loads.
- Keep Favorites unchanged on save failures and show local failure feedback instead of success.
- Replace the ambiguous favorite-toggle API with an explicit desired-state setter.
- Omit overlong macro names instead of turning them into truncated commands.
- Keep catalog generations nonzero on wrap and remove duplicate legacy favorite entries together.

## [7.3.7-dev] - 2026-11-03

- Reject camera names and URLs that cannot round-trip through catalog fields before saving.
- Clear camera lookup outputs on invalid input and distinguish missing slots from URL read errors.
- Strictly validate SD preview metadata, including ports, line lengths and trailing data.
- Reject ambiguous metadata filenames before preview persistence.
- Lock preview-cache reads, retain newer live previews during SD restore and reject stale profile loads.
- Retry transient display-lock failures instead of permanently skipping restoration.

## [7.3.6-dev] - 2026-11-03

- Stop profile persistence immediately on a failed configured-flag write instead of erasing its API key.
- Preserve stored profiles when schema reads fail, schemas are unsupported, or no valid saved profiles load.
- Require TLS for unreadable or malformed saved TLS fields; retain HTTP compatibility for missing legacy fields.
- Preserve camera URLs during basic profile edits and clarify persistence guarantees.

## [7.3.5-dev] - 2026-11-03

- Reject failed Wi-Fi password reads and clear both credential outputs on load failure.
- Preserve maximum-length SSIDs and passwords in all three station configuration paths.
- Share fixed-width station field construction; reject oversized credentials before saving.

## [7.3.4-dev] - 2026-11-03

- Preserve the only recovery backup after interrupted rotation or failed rollback, for plain and encrypted exports.
- Share backup promotion logic within the backup module.
- Report failed settings rollback and partial backup deletion accurately.

## [7.3.3-dev] - 2026-11-02

- Reject undersized JPEG frame headers in camera connection tests.
- Reject oversized camera discovery hosts and API keys rather than silently truncating them.

## [7.3.2-dev] - 2026-11-02

- Preserve supported API keys and long encoded filenames in file-detail loads.
- Reject invalid ports and oversized job fields before launching the worker.

## [7.3.1-dev] - 2026-11-02

- Bind layer metadata to its file and printer generation; remove duplicated metadata storage from main.
- Preserve full URL encoding for long filenames in metadata requests.

## [7.3.0] - 2026-11-01

- Add a tablet offline demo and refresh Theme Maker tablet simulation.
- Move offline demo entry to Settings and improve externally started print layer estimates.

## [7.2.23-dev] - 2026-11-01

- Estimate current layer when an external print progresses but the printer keeps reporting layer zero.

## [7.2.22-dev] - 2026-11-01

- Move the offline demo entry from the printer chooser to Settings.

## [7.2.21-dev] - 2026-11-01

- Update the offline demo introduction to describe the available sample workflows and maintenance limits.

## [7.2.20-dev] - 2026-11-01

- Keep simulated print pause, resume and cancel commands consistent with the current printer state.

## [7.2.19-dev] - 2026-11-01

- Add a continuous sample print journey check in both themes and document demo verification.

## [7.2.18-dev] - 2026-10-31

- Keep sample printer discovery retry available in offline demo.

## [7.2.17-dev] - 2026-10-31

- Enable the Network page in demo mode with local sample Wi-Fi and printer discovery.
- Keep sample passwords out of saved credentials and real Wi-Fi operations.

## [7.2.16-dev] - 2026-10-31

- Enable Setup Center in the offline demo with a sample network and printer discovery.
- Keep sample network credentials and discovery separate from real Wi-Fi.

## [7.2.15-dev] - 2026-10-31

- Add an offline OTA catalog and simulated transfer to tablet demo.
- Block real OTA workers in demo; allow cancellation and completion without reboot.

## [7.2.14-dev] - 2026-10-31

- Enable real Calibration dialogs in tablet demo using bounded local commands and results.
- Simulate probe accuracy, guided probe/Z, screws, gantry, shaper, resonance, PID and pressure-advance workflows.
- Keep demo saves local and reset calibration state on printer changes or disconnects.

## [7.2.13-dev] - 2026-10-31

- Keep the Dashboard Camera/Thumbnail toggle above incoming frames and thumbnail updates.
- Return from Dashboard camera fullscreen to the Dashboard live view.
- Mark the sample feed as DEMO CAMERA and remove the desktop-only layering workaround.

## [7.2.12-dev] - 2026-10-31

- Enable the actual Camera page in tablet demo with local sample views.
- Share sample artwork with the desktop, label it clearly, and isolate all camera transport.
- Keep selection, rotation, mirroring, fullscreen and catalog settings in demo RAM.

## [7.2.11-dev] - 2026-10-31

- Enable Devices, Macros and Drybox in tablet demo with shared offline catalogs.
- Publish local live readings, lighting values, motion details and positional endstop replies.
- Add bounded numeric sample-macro execution and filament-presence feedback.
- Simulate Drybox heating, humidity, Hold/Resume/Stop and emergency/error shutdown.
- Preserve per-printer jobs/filament/Drybox state and retain transport/storage isolation.


## [7.2.10-dev] - 2026-10-31

- Select Dashboard when opening it programmatically after a demo print start.
- Return successful normal-firmware print starts to Dashboard; preserve Files on failure/cancel.
- Publish demo object-exclusion capability, object names/polygons and per-printer excluded state.
- Reset exclusions for fresh sample jobs and printing/paused/idle scenarios.


## [7.2.9-dev] - 2026-10-31

- Share Files browsing/search/folders/details/print confirmation between desktop and tablet demo.
- Add embedded previews and local full-resolution thumbnail/metadata routes.
- Start sample jobs with consistent heating targets, progress and layer state; reject unknown or busy starts.
- Restore demo Dashboard/Printer previews and active layer/time updates without network or SD workers.
- Retire local preview/selection owners on printer switches. Live Files behavior remains unchanged.


## [7.2.8-dev] - 2026-10-31

- Add selectable tablet offline demo with restart confirmation and RAM settings.
- Keep saved printer profiles/preferences separate and block live transports in demo.
- Reuse the desktop printer model for simulated controls, progress, scenarios, Lighting and Bed Mesh.
- Mark unsupported firmware demo workflows explicitly; retain broader desktop fixtures.


## [7.2.7-dev] - 2026-10-31

- Place Operator's detected Lighting action inside the Tools header instead of
  partly above it. Reserve title/subtitle space while the button is visible
  and restore that space when the active printer has no case light.
- Reapply the alignment when the page resizes; retain Studio's plain heading
  and the existing detection and command guards.


## [7.2.6-dev] - 2026-10-30

- Exercise all 15 native page routes and standalone control dialogs in Studio
  and Operator, including repeated appearance and Printer-page rebuilds.
- Reset Printer card references before creating either layout, fixing stale
  Studio-only temperature targets when switching to Operator.
- Route desktop Escape through the foreground dialog's actual dismissal action
  instead of deleting its objects; simulated OTA cancellation now retires its
  timer and permits reopening. Preserve nested confirmations and dropdown owners.
- Keep fullscreen Camera/preview dismissal and notice acknowledgement with their
  real owners. Add an optional sanitizer build for host regression checks.


## [7.2.5-dev] - 2026-10-30

- Refresh Theme Maker against current main, preserving its native firmware UI
  and theme export/background support without importing the parked 3D viewer.
- Add an explicit Tablet simulation view using native widgets and built-in
  appearance independently of the theme being edited.
- Compile the real Setup Center, Lighting and OTA review/progress dialogs.
  Service replies and installation remain local simulations.
- Share command effects, timed heating and print progress in a portable model;
  add idle, printing, paused, completed, disconnected and error scenarios.
- Preserve backend state across page navigation and stop automatic native
  retry loops after a helper failure. Firmware offline demo integration follows
  separately; this patch does not enable it on the tablet.


## [7.2.4-dev] - 2026-10-30

- Fix an oversized-camera-test JPEG heap overwrite; enforce buffer capacity on
  every byte, bound the frame-read phase and reject failed HTTP/header responses.
- Reject truncated camera-test URLs before creating the worker.
- Reject missing, overlapping, changed-length and stale-generation WebSocket
  fragments before JSON parsing; reset assembly on reconnect/retirement.
- Reject non-finite/unrepresentable Bed Mesh numbers before publication.
- Stop application OTA logs from recording full download URLs and tokens.
- Remove the unused synchronous printer-health poller and stale API comment.
- Repair About modified-source/channel coverage and Bed Mesh fixture linkage.
- Review all main-repository documentation; correct security/build/recovery/OTA
  instructions, configuration defaults and paths, and label historical records.
- Add sanitizer-backed camera, fragment and mesh input regressions. See the
  [project audit](docs/PROJECT_AUDIT_2026_10_30.md) for findings and remaining risks.

## [7.2.3-dev] - 2026-10-29

- Label local `-dev` firmware as Development in Settings, About and OTA identity.
- Treat moves between Development, Nightly, Custom and Stable as channel switches;
  development patch counters no longer produce false stable downgrade warnings.
- Retain numeric upgrade/downgrade ordering within Stable and date ordering
  within Nightly. Show an explicit Switch to Stable confirmation.
- Keep modified-source marking visible for Development builds.
- Add legacy `7.2.2-dev` → `7.2.0` regressions and real OTA dialog checks.

## [7.2.0] - 2026-10-29

### Stable case lighting release preparation

- Consolidate Tools case_led detection, on/off and PWM brightness, slider feedback
  and active-printer visibility through v7.2.2-dev.
- Fix sub-1% On/Off handling and tighten live confirmation matching.
- Move command formatting outside the RTOS lock and fence concurrent changes.
- Remove unused test scaffolding; retain active API and model/transport coverage.
- See [v7.2.0 release notes](docs/releases/v7.2.0.md) for validation limits.

## [7.2.2-dev] - 2026-10-29

### Lighting discovery visibility

- Show Tools Lighting only for a detected case_led on the active printer.
- Recheck ownership on click to reject stale actions between refresh ticks.
- Retain the existing four Tools tiles and current lighting controls.

## [7.2.1-dev] - 2026-10-29

### Lighting slider feedback

- Hold the requested position while waiting for live confirmation.
- Use shared themed slider styling with a slim track and thumb clearance.
- Retain timeout/failure rollback and single-command release behavior.

## [7.2.0-dev] - 2026-10-29

### Tools case lighting

- Add live case_led on/off and PWM brightness in a Tools header action.
- Honor output scale, serialize release-only commands and confirm live values.
- Fence commands to the active printer and disable unavailable/offline controls.
- Add model/transport and native UI ownership/layout tests.

## [7.1.0] - 2026-10-28

### Stable release preparation

- Consolidate accepted non-viewer development through v7.1.55-dev: Files caching,
  Dashboard filename layout, live Bed Mesh, connection/setup and lifecycle fixes.
- Retire stale code and preview/UI compatibility paths; preserve stored settings
  migration and Quiet connection-loss warnings.
- Keep experimental G-code viewing and Theme Maker outside this release.
- See [v7.1.0 release notes](docs/releases/v7.1.0.md) for scope and validation limits.

## [7.1.55-dev] - 2026-10-28

### Remove unreachable Printer status formatter

- Remove an unused status-summary API; retain shared status dialogs.
- Keep long-file layout and lifecycle coverage on the active popup implementation.

## [7.1.54-dev] - 2026-10-28

### Remove obsolete preview crop renderer

- Remove unused center-crop sampling and its public entry point.
- Drop the redundant renderer mode flag; retain active packing and full-image fit.
- Keep active pixel, padding, dimensions and buffer-bound coverage.

## [7.1.53-dev] - 2026-10-28

### Remove unused lightbox and Wi-Fi wrappers

- Remove three lightbox and two scan wrappers with no firmware callers.
- Keep file-pinned fullscreen loading and shared scan/password implementations.
- Retarget existing ownership, worker and dialog tests to retained paths.

## [7.1.52-dev] - 2026-10-28

### Remove unused component constructors

- Remove generic Active Print, unowned page-state and wrapped-thumbnail constructors.
- Retarget fixtures to active profile/owned/standard creation APIs.
- Retain active layouts, buffer ownership and lifecycle checks.

## [7.1.51-dev] - 2026-10-28

### Remove obsolete button constructors

- Remove an unused custom-color constructor and five wrappers.
- Retain active semantic buttons and their pressed-state/layout coverage.
- Remove obsolete API names from the button-label inventory scanner.

## [7.1.50-dev] - 2026-10-28

### Remove stale notification and preview interfaces

- Remove two boolean notification APIs; retain stored preference migration.
- Remove unused Active Print filename-size and placeholder-hide helpers.
- Exercise current notification levels directly in existing host fixtures.

## [7.1.49-dev] - 2026-10-28

### Remove unused preview helpers

- Remove legacy scale/fill helpers and two unused convenience wrappers.
- Retarget safety fixtures to active file-image, placeholder and containment APIs.
- Retain decoder, cache, lightbox and worker behavior.

## [7.1.48-dev] - 2026-10-28

### Remove obsolete combined memory labels

- Remove two unused label-binding APIs, their cached state and formatter.
- Retain active metric-cell formatting and retarget lifecycle tests to those APIs.

## [7.1.47-dev] - 2026-10-27

### Remove unused entry points and state

- Remove the unreachable standalone Moonraker port popup; port editing remains in
  the printer-profile editor, including range validation and save retry.
- Remove three unused backup compatibility wrappers, two Dashboard thumbnail
  forwarding helpers, the duplicate thumbnail-ready setter and the unused Files
  destroy wrapper. Keep the active progress, preview and teardown paths.
- Remove the permanently-null Files popup label and never-written HTTP-busy flag;
  pass its existing false value explicitly without changing poll scheduling.
- Retarget host fixtures to active APIs and retain NULL-progress callback coverage.

## [7.1.46-dev] - 2026-10-27

### Shared shell ownership and refresh cleanup

- Retire top-bar/navigation handles on direct deletion and stop the clock timer
  when its top bar or clock label is retired. Preserve replacement shells opened
  by DELETE callbacks during teardown.
- Guard early/late calls and bind navigation/printer-switch actions to current
  controls. Retain all eight routes, E-stop behavior and printer-switch callback.
- Avoid identical clock, printer-name and Wi-Fi indicator writes; preserve clock
  formatting, timezone updates and RSSI hysteresis.
- Remove the unbound shell ETA field and an identical-font conditional.
- Add real shell lifecycle/clock/status tests on the pushed v45 checkpoint.


## [7.1.45-dev] - 2026-10-27

### Network page ownership and refresh cleanup

- Retire Network root/field references on direct deletion and preserve replacement
  pages created by DELETE callbacks during normal teardown.
- Avoid unchanged Network text/color writes and stop a retired owner's refresh.
- Guard nested scan rendering, bound SSID display/copy to 32 bytes and disable a
  scan row if its callback data cannot be allocated. Retain row-owned cleanup.
- Remove three permanently-null application editor handles, their destroy-helper
  arguments and the unused Network hint field. Current popup editors remain owned
  by Network Tools and Setup Center.
- Extend native Network tests for teardown/reopen, retired fields, replacement
  callbacks, refresh silence, bounded SSIDs, allocation failure and balanced row data.


## [7.1.44-dev] - 2026-10-27

### Timed control refresh cleanup

- Avoid rewriting unchanged Toolhead position, homed/feedback and Z-offset labels
  on every 500 ms refresh; preserve live changes and feedback expiry.
- Reject callbacks from unrelated timers in Toolhead, Hotend and Filament Sensor
  owners; retain current timer cadence and explicit immediate refresh calls.
- Remove the write-only Toolhead tab variable and duplicate hotend target array.
  Keep actual visible/selected tab state and all six exact preset commands.
- Extend native control tests for redraw silence, live transitions, timer ownership,
  displayed tab state, preset values and existing dispatch/lifecycle behavior.


## [7.1.43-dev] - 2026-10-27

### Setup completion check marks

- Replace hard-coded incomplete Time zone and Display navigation states with
  saved completion flags. Mark successful preference saves or Continue accepting
  the current values, and retain progress across reopen and reboot.
- Mark Welcome after Continue and Review after successful Finish. Previously
  completed setups satisfy the informational/preference steps automatically.
- Keep Network, Printer and optional Camera checks tied to their current state;
  skipping an unconfigured camera never marks it complete.
- Keep failed/canceled saves unchecked; completion-marker failures remain
  retryable without discarding a successful appearance save or its UI rebuild.


## [7.1.42-dev] - 2026-10-27

### Setup deferred callback cleanup

- Cancel queued theme/text changes when Setup Center or its owned fields are
  deleted, releasing the busy latch so reopened Setup remains navigable.
- Match deferred callbacks to their pending epoch; a stale callback cannot
  consume or unlock a replacement owner's pending appearance change.
- Retire the permanently-null step-window handle, its unreachable cleanup helper
  and nine old patch-marker comments. Retain current stage and poll cleanup.
- Extend the real Setup audit with cancellation/reopen, no-save-on-cancel,
  bounded timers, duplicate clicks and callback-driven owner replacement cases.


## [7.1.41-dev] - 2026-10-27

### Calibration timer and callback ownership

- Retire the Calibration refresh timer and detached workflow dialogs when LVGL
  deletes the page directly, as well as through normal navigation.
- Clear Probe/Z and Axis Twist confirmation handles on direct deletion. Prevent
  rebuilding the page inside teardown and reject callbacks from retired timers.
- Guard calibration starts against duplicate transport reentry and stop old UI
  transitions when the command callback closes the page or switches printers.
  Recheck capabilities, idle state and reviewed homing before dispatch.
- Extend the real LVGL Calibration audit with teardown/reopen, printer-switch,
  command-reentry and rejected-start cases. Keep Quiet connection-loss warnings.


## [7.1.40-dev] - 2026-10-26

### Unbound telemetry and label plumbing

- Retire eight permanently-null legacy Dashboard metric slots and their no-op
  runtime branches; current live Dashboard writers retain metric ownership.
- Remove unused Printer/top-bar label aliases and context fields, two ETA wrappers
  reached only through the null top-bar slot, and a write-only HTTP success timestamp.
- Remove ignored Printer banner/Wi-Fi row/webcam-normalization arguments and the
  obsolete Wi-Fi absolute-row-offset accumulator. Keep current rendering and URL policy.
- Add actual Dashboard runtime pipeline coverage for timing/layers, offline/reconnect,
  preview routing and completion cleanup. Retain recent connection/notification fixes.


## [7.1.39-dev] - 2026-10-26

### Retire compatibility plumbing

- Remove the no-op Dashboard filename setter and its no-op completion call;
  the shared status banner retains filename ownership.
- Retire empty Printer filename handles and controller fields, plus ignored
  metadata/filename/state/progress arguments from the live-status interface.
- Remove the ignored Camera setup callbacks and Drybox button fill parameter,
  updating all current production and host-fixture callers.
- Delete the unused application polling-interval macro; actual polling and
  WebSocket freshness scheduling remain unchanged.
- Preserve connection, notification, preview and Files fixes from v36-v38.


## [7.1.38-dev] - 2026-10-26

### Quiet-mode connection recovery

- Keep confirmed connection-loss warnings in Quiet. On recovery, clear the old
  offline warning without showing a reconnected/online card in Quiet.
- Record both loss and recovery in Event History. Standard/Detailed retain both
  cards; switching to Quiet removes queued recovery cards but keeps loss warnings.
- Classify connection notices explicitly, preserving printer faults, paused-print
  warnings, generic warnings and essential recovery instructions at every level.
- Update notification preference descriptions and real-owner regressions for
  active and inactive printers. Transport state/timing and backup settings remain unchanged.


## [7.1.37-dev] - 2026-10-26

### Connection-state publication race

- Publish verified WebSocket status time under the same lock as connection flags.
  Recheck that timestamp under the lock before the runtime expires stale status.
- Prevent an earlier stale probe from overwriting a newer online update during
  switching/subscription. Derive runtime flags from the synchronized snapshot,
  including the fresh fast path, so a real disconnect wins immediately.
- Retain the three-second freshness bound, profile reset, Klipper readiness,
  disconnect events and WebSocket-owned reconnect without competing HTTP polling.
- Add real JSON/status/runtime interleaving regressions; the v36 runtime fails
  the reproducer. v36's preview continuity remains in place.


## [7.1.36-dev] - 2026-10-26

### Printer-switch preview continuity

- Reset preview state once before restoring the destination profile's cached
  image, instead of clearing it a second time after restoration.
- Keep a matching RGB canvas visible when live printing/paused status starts
  fresh thumbnail verification; retire PNG-backed image objects before freeing
  their source and still clear mismatched or profile-invalidated canvases.
- Retain fresh metadata/thumbnail requests, failed-download retry bounds and
  profile/endpoint validation. Add actual switch-bridge and coordinator regressions.


## [7.1.35-dev] - 2026-10-26

### Internal and repository cleanup

- Retire five unused helper APIs, including the thumbnail wrappers left uncalled
  after the old global restore path was removed; remove their three private
  copy/icon lookup helpers as well.
- Remove the uncalled title-based Printer icon decorator. Current cards keep their
  existing icon and color construction; no visible UI change is intended.
- Delete the completed July root-archive script and seven empty tracked root files
  with no build/configuration consumers. Active recovery and build scripts remain.
- Correct outdated Phase-1 comments in WebSocket and shell interfaces to describe
  current snapshot publication and application routing ownership.


## [7.1.34-dev] - 2026-10-26

### Stale API cleanup from current main

- Retire 19 uncalled helper definitions and their declarations, plus an
  unimplemented Active Print filename declaration and the obsolete global
  thumbnail-restore result enum.
- Remove the unused direct Moonraker state accessor; active asynchronous consumers
  continue using snapshots. Retain active profile save, security, webcam list,
  per-profile preview, encrypted worker and variable-distance toolhead paths.
- Remove unused reset/getter/configuration shims and empty toolhead/Wi-Fi init
  stubs. Correct the Wi-Fi scan module's outdated ownership comment.
- Keep Files caching, Dashboard filename behavior, Bed Mesh viewing and the
  non-viewer boundary from main unchanged. No firmware speed or size gain is claimed.


## [7.1.33-dev] - 2026-10-26

### Independent fixes and cleanup from main

- Keep the experimental 3D G-code viewer on its existing branches; this branch
  starts at main's bce8481 and carries no viewer source, actions, touch-port changes
  or experimental tools.
- Reuse revision-matched Files row RGB565 thumbnails in RAM and in bounded SD
  buckets, choose smaller source images, and reject stale profile results.
- Extend Studio's Dashboard filename above the percentage and keep long names
  scrolling without overlapping large-text progress.
- Display available Bed Mesh snapshots while printing or paused; retain idle-only
  calibration and profile-changing controls.
- Retire the obsolete source rewrite scripts, unused preview/motion/status modules,
  thumbnail prototype and unconsumed UI factories. Preserve live data migrations,
  recovery, themes and build helpers.
- Add standalone source/boundary, cache corruption, thumbnail ownership/worker,
  actual-page and live Bed Mesh regression checks.


## [7.0.0] - 2026-10-20

### Added and improved

- Studio interface redesign and system-wide LVGL 9.5 modernization.
- Consistent responsive dialogs, keyboard layouts, cursor feedback, scrolling,
  large-text controls and theme previews.
- Printer setup, profiles, authentication/TLS/certificate selection and camera
  configuration workflows.
- Filament recovery, active-print temperature/fan controls, calibration and
  motion diagnostics, Files previews, Console, telemetry and notification levels.
- Plain/encrypted configuration backup and restore progress, results and
  passphrase feedback, including TLS and primary camera settings.
- Firmware channel/revision identity, OTA review, transfer metrics and cancellation.

### Fixed

- Stale dialog callbacks, popup teardown, duplicate dispatch, profile switching
  and retry handling across operator controls.
- Preview/camera ownership, file navigation, live refresh and status invalidations.
- CA import rollback, duplicate-endpoint TLS downgrades, URL validation,
  restored API-key validation, print filename JSON encoding and size bounds.
- Backup serializer allocation failures, malformed/deep SD JSON, lost camera
  URLs, truncated passphrases/firmware URLs and OTA catalog mutex failures.

### Release notes

- Stable publication builds ESP-IDF 6.0.2 P4 and ESP-Hosted 3.0.5 C6 assets.
- The previous intermittent backup-to-OTA panic/rollback remains unconfirmed;
  these changes are not claimed to resolve that event.

## [6.5.6] - 2026-10-04

### Added

- Repeated-sample Probe Accuracy checks with final statistics.
- Live endstop queries under Devices, refreshed every two seconds while idle.
- Public-macro search, detected parameter fields and final command review.
- Motion runtime limits, a hardware-geometry axis-distance calculator and TMC driver diagnostics.

### Fixed

- Recheck printer readiness and workflow requirements when Tools actions run.
- Fence calibration sessions and diagnostics to the active printer and handle timeouts.
- Save Bed Mesh profiles and SAVE_CONFIG as one confirmed, ordered script.
- Use an overlap-safe Motion driver-name copy for optimized firmware builds.

### Documentation

- Align current product/version references, architecture, source catalog, Tools guide and release checks with 6.5.6.

## [6.5.5] - 2026-10-03

### Fixed

- Refresh Dashboard thumbnails for browser-started prints without requiring page navigation; retry transient metadata/download failures with bounded, spaced attempts.
- Wait for Moonraker readiness before fetching the live print preview.
- Keep Dashboard and Printer layer estimates synchronized using live G-code Z.
- Preserve virtual-SD progress priority across partial WebSocket updates and use consistent integer progress displays.

## [6.5.4] - 2026-08-26

### Fixed

- Corrected Dashboard print ETA so it remains a completion time instead of tracking the current clock after a print completes.

## [6.5.3]

- Harden UI popup teardown and first-click file metadata/preview loading.
- Improve camera, OTA, printer-state, and Wi-Fi responsiveness.


## [6.5.2] - 2026-08-22

### Fixed

- Refresh Dashboard camera visibility immediately when switching printers.
- Keep the Camera/Thumbnail toggle interactive when it becomes visible after a printer change.
- Preserve the all-theme in-card camera/thumbnail placement correction.



## [6.5.1] - 2026-08-22

### Fixed

- Hardened ESP32-P4 JD9165 LCD reset timing for reliable startup and wake recovery.
- Explicitly enables the JD9165 panel after initialization before the backlight is restored.
- Preserved the stable camera, dashboard, and operator-shell behavior from v6.5.0.



## [6.5.0] - 2026-08-20

- Added the guided first-run Setup Center with in-card Wi-Fi, printer, and camera discovery.
- Improved offline setup behavior, camera/OTA lifecycle handling, and shared localization coverage.

This file records product-level changes. Detailed development history before
v4.0.0 is preserved under `docs/history/`.

## [6.4.1] - 2026-08-16

### Fixed

- Removed the default-camera NVS-key format-truncation warning that caused the
  v6.4.0 GitHub ESP-IDF build check to fail despite producing a valid firmware image.

## [6.4.0] - 2026-08-16

### Added

- Completed per-printer camera management for up to four Moonraker-discovered MJPEG streams.
- Added persistent friendly camera names, direct named slot selection, default-camera selection, and safe camera removal confirmation.
- Camera discovery now imports and reports every webcam returned by Moonraker, retaining each discovered name and URL.

### Changed

- USE CAMERA applies the selected camera immediately; the Camera page updates its selector and stream without requiring page navigation.
- The Camera page honors the saved default camera on initial open after boot and after profile changes.

## [6.3.0] - 2026-08-15

### Added

- Added Camera v2: a persistent per-printer catalog for up to four camera streams, secure Moonraker webcam discovery/import, identified active-camera selection, fullscreen live MJPEG viewing, PSRAM-first stream storage and hardware JPEG decode.

### Fixed

- Gave secure camera discovery a PSRAM-first TLS task stack, eliminating the camera-search stack-protection reset.
- Cleared the last decoded camera frame when the active printer has no configured camera.
- Kept the startup splash at a solid backlight level until handoff, preventing the hard-start flicker captured at reduced saved brightness.
- Rebuilt the persistent Camera page after a theme change and normalized its footer controls so they remain within the live-view card.

### Validation

- Verified on the ESP32-P4 panel: secure camera discovery, live stream, fullscreen, unconfigured-camera behavior, cold boot, OTA and Operator Shell navigation.

## [6.2.1] - 2026-08-15

### Fixed

- Stabilized the startup splash by keeping it on LVGL's top layer during page construction, reducing progress redraws, and delaying backlight restoration until the first MIPI frame is stable.
- Made the Files page transition immediate while its Moonraker library request starts after the first rendered frame.
- Added automatic retries for transient Moonraker file-list fetch failures.

### Changed

- Normalized the existing per-printer camera configuration declarations and NVS persistence path in preparation for Camera v2.

### Validation

- Verified startup splash behavior, Files navigation and refresh, Camera streaming, and the complete Operator Shell on the ESP32-P4 panel.

## [6.2.0] - 2026-08-15

### Added

- Added the Operator Shell theme: an eight-item print-cell navigation rail and a consistent operational layout across Dashboard, Printer, Files, Camera, Tools, Console, Drybox, and Settings.
- Added live MJPEG camera streaming for the active printer, including Moonraker camera discovery, per-printer stream configuration, PSRAM-first frame storage, continuous hardware JPEG decode on ESP32-P4, fullscreen viewing, and Dashboard preview.
- Added a four-card Tools hub for Calibration, Bed Mesh, Devices, and Macros.

### Changed

- Redesigned the printer-profile editor and camera setup workflow with shared popup controls and usable on-screen keyboards.
- Reworked the Printer page into an Active Print workspace with compact live controls, complete machine metrics, and a lower action rail.
- Made Files open immediately, autoload its library after the first frame, and retry transient Moonraker file-list failures automatically.
- Made the splash overlay render on LVGL's top layer, preventing startup page construction from flashing through it.

### Validation

- Verified on the ESP32-P4 panel: eight-item navigation, live Camera stream, Camera configuration, Files browsing and refresh, Tools routing, Console, Drybox, Settings, and Operator Shell layout fitting.

## [6.1.1] - 2026-08-11

### Added

- Added current/minimum internal-heap and PSRAM diagnostics plus the largest
  contiguous internal block to Settings → System Information.

## [6.1.0] - 2026-08-09

### Added

- Released opt-in per-profile HTTPS/WSS Moonraker transport with verified local CA trust, no HTTP downgrade, and unchanged optional API-key behavior.
- Added per-profile SD-card-root `.pem` selection, PSRAM-first certificate storage, and automatic HTTPS port 443 selection.
- Added a public generic Nginx installer that validates Moonraker first, creates an IP/DNS-SAN certificate, verifies the HTTPS endpoint, exports the public CA, and restores the prior site if verification fails.


- Added a non-publishing GitHub Actions CI gate for source-policy audits, portable dependency-lock validation, and a clean ESP-IDF 6.0.2 P4 build with a firmware-size budget.

### Changed

- Added a persistent active-printer E-STOP, named stop/recovery feedback, and confirmed Settings restart control.

- Added a clear attended-operation confirmation before a PID heater heat cycle starts.

- Extracted the shared calibration-results and confirmed Apply & Restart workflow into its own explicit-context owner.

- Extracted the PID calibration picker and guarded heater command dispatch from the Calibration page into its own explicit-context workflow owner.









- Extracted Custom Calibration macro selection and dispatch into `ui_calibration_custom` with explicit page callbacks.
- Extracted Screws Tilt and Z Tilt/QGL workflows into `ui_calibration_geometry` with explicit page-owned context.
- Extracted reusable Calibration cards, labels and capability summaries from `ui_calibration` into `ui_calibration_layout` without changing calibration workflows.
- Extracted OTA release-catalog and custom-URL popup dispatch from `main.c` into `ota_ui_controller` without changing OTA transport behavior.
- Extracted NVS-only Wi-Fi credential persistence from `main.c` into `wifi_credentials_store`; connection and UI behavior remain unchanged.
- Extracted post-splash OTA rollback confirmation from `main.c` into the focused `ota_boot_validation` service without changing update behavior.
- Clarified current module ownership boundaries and future extraction seams without changing runtime behavior.
- Completed the active-source legacy naming cleanup: `_v32` API and type suffixes are now removed without changing behavior.
- Removed the non-interactive in-app Theme Laboratory. Custom themes remain available as validated SD-card packages, with clear external-authoring guidance.
- Updated active documentation and release tooling for the `khelix1/PrinterHMI` repository rename, the supported ESP-IDF 6.0.2 platform, and the active CI gate.
- Removed legacy `_v32` filenames from active modules; behavior and public interfaces are unchanged.
- Removed obsolete dashboard helpers so fresh PrinterHMI builds remain warning-free.
- Made CI verify the tracked ESP-IDF SDIO compatibility correction by target version, file set, line count and source markers, avoiding container-specific Git diff metadata.
- Added a strict CI gate that rejects compiler warnings from PrinterHMI application sources without treating upstream ESP-IDF notes or third-party diagnostics as product warnings.

## [6.0.6] - 2026-08-08

### Added

- Optional AES-256-GCM encrypted configuration backups. Encrypted backups include Moonraker API keys only after passphrase protection; ordinary backups remain key-free.
- Responsive progress feedback while creating encrypted backups and verifying encrypted restores, plus a confirmed Clear All Backups operation that never changes live settings.
- Optional per-printer Moonraker API-key authentication. API keys are masked in the editor, used by HTTP and live WebSocket connections, excluded from ordinary SD-card configuration backups, and never written to event logs.

### Changed

- Moonraker discovery now completes a full local IPv4 subnet scan, testing ports 7125 through 7128 with the proven one-address TCP probe. Once an address responds, all four ports are HTTP-verified serially so separate instances on the same host are not skipped.
- Added a non-blocking Test action to the printer profile editor. It verifies a manual Moonraker endpoint and reports the detected printer identity and Klipper readiness before an operator explicitly saves.
- Clarified the About popup platform identity: ESP-IDF's `-dirty` suffix explicitly identifies the intentional ESP-Hosted SDIO compatibility patch.
- Configuration backup restore now validates before replacement, preserves recoverable previous files, and keeps destructive backup cleanup separate from live printer settings.

## [6.0.5] - 2026-08-07

### Changed

- Empty printer slots now open directly into the matching Add Printer form.
- Moonraker discovery identifies verified candidates by printer hostname when
  available, pre-fills fresh profile names, marks Klipper readiness, and uses
  bounded batched TCP port checks before HTTP verification.

## [6.0.4] - 2026-08-07

### Fixed

- Bound disconnected Moonraker WebSocket attempts to two seconds and
  paused inactive-printer HTTP work while the active endpoint reconnects.
- Added a 20-second cooldown after an inactive-printer failure so an
  unavailable profile cannot repeatedly contend for hosted Wi-Fi.
- Made a selected unavailable profile show `OFFLINE / RETRYING` immediately
  instead of the ambiguous `CHECKING...` chooser state.
- Preserved per-profile health across active-printer changes only when the
  profile endpoint is unchanged. The serialized inactive-profile worker now
  publishes each printer's current Moonraker print state to the chooser.
- Expired inactive positive state after five seconds. One missed inactive
  request now shows `VERIFYING...`; only a second confirmation failure
  changes an already-online printer to `OFFLINE`.

### Validation

- Built the ESP32-P4 firmware through `tools/build_idf6_hosted3.sh`.
- Verified active Moonraker reconnection remains responsive.
- Verified inactive healthy, starting, unreachable, shutdown and recovery
  states update automatically in the chooser without selecting a printer.

## [6.0.3] - 2026-08-05

### Added

- Added a professional Settings > About PrinterHMI popup with live image
  identity, software acknowledgements and creator credit for khelix.
- Added precise shared Manual Probe controls for Probe/Z and Axis Twist:
  symmetric TESTZ steps from 1.00 mm down to 0.005 mm.

### Fixed

- Stable and Nightly release selections now use their GitHub asset only for
  that installation. They no longer replace the saved Custom OTA URL.

### Validation

- Built the ESP32-P4 firmware through `tools/build_idf6_hosted3.sh`.
- Verified the About popup, Custom OTA URL persistence and fine TESTZ
  controls on the target panel.


## [6.0.2] - 2026-08-05

### Added

- Modernized Moonraker discovery with the shared modal popup, themed status,
  scrollable list, selectable rows and semantic footer actions.
- Added discovery of Moonraker endpoints on ports 7125 through 7128 and
  guaranteed every counted endpoint is published to the result list.
- Added a confirmed `REMOVE SELECTED` action to Manage Printers. It removes
  only the HMI's local profile, health state and cached preview; it never
  changes Klipper, Moonraker or the physical printer.

### Fixed

- Kept the operator UI responsive while an active Moonraker WebSocket is
  reconnecting by suppressing the synchronous HTTP fallback on the shell
  runtime task and making reconnect/discovery sends non-blocking.
- Moved inactive-printer preview and health HTTP work to its own
  low-priority worker so an unreachable saved profile cannot stall touch or
  page navigation.
- Made `virtual_sdcard.progress` authoritative on the WebSocket path and
  reset job-scoped progress, duration and layer state at each new print.
  A newly started job can no longer inherit the previous job's percentage
  or layer number while Moonraker status refreshes.

### Validation

- Built the ESP32-P4 firmware through `tools/build_idf6_hosted3.sh`.
- Verified disconnected Moonraker handling, printer-profile removal and
  fresh new-print progress/layer presentation on the target panel.

## [6.0.1] - 2026-08-02

### Added

- Added a reproducible full-stack builder for the ESP32-P4 application and
  matching ESP32-C6 ESP-Hosted 3.0.5 firmware.
- Added normal P4 and C6 full-flash images, component images, an internal
  manifest, flashing instructions and SHA-256 verification to one release
  archive.
- Added optional bootstrap installation of the exact ESP-IDF 6.0.2 tag.

### Changed

- Made ESP-IDF 6.0.2 the only active build toolchain for the current P4+C6
  firmware stack.
- Replaced the stable publisher's external transition-image dependency with
  the newly built and verified IDF6 stack archive.

### Validation

- Built both processors from the current repository workflow.
- Verified every packaged file and the outer archive against SHA-256 sums.
- Verified byte-for-byte placement of the P4 application at `0x20000` and
  the C6 application at `0x10000` in their full-flash images.


## [6.0.0] - 2026-08-01

### Changed

- Migrated the ESP32-P4 application to ESP-IDF 6.0.2.
- Upgraded the P4 host and ESP32-C6 co-processor to ESP-Hosted 3.0.5 with
  RPC v2.
- Upgraded ESP Wi-Fi Remote to 1.5.3.
- Established `tools/build_idf6_hosted3.sh` as the canonical build path.
- Restored the removable SD card on its native high-speed interface.

### Fixed

- Eliminated active-printer switching crashes and related OTA instability.
- Removed obsolete network settling and readiness delays while retaining
  WebSocket generation fencing and exclusive OTA ownership.
- Prevented release-catalog traffic from overlapping an active OTA download.
- Added the missing ESP-Hosted 3.0.5 host-side Wi-Fi RSSI RPC dispatch.
- Added accurate live Wi-Fi signal bars to the top status area.

### Build and migration

- Added guarded, tracked compatibility patches for ESP-IDF 6.0.2 SDIO and
  ESP-Hosted 3.0.5 RSSI dispatch.
- Added a verified C6 3.0.5 USB transition image for devices upgrading from
  the v5.1.2 C6 2.12.8 stack.
- Updated stable and nightly publishing to use the reproducible IDF6 build.

### Validation

- Verified matching ESP-Hosted 3.0.5 versions, RPC v2 and 40 MHz four-bit
  SDIO on the target panel.
- Verified repeated printer switching during prints, chooser state, OTA,
  SD-card mounting and live RSSI reporting.
- Verified reboot, OTA validation and normal Moonraker WebSocket operation.

## [5.1.2] - 2026-07-31

### Fixed

- Replaced the unstable ESP-Hosted 2.12.8 P4 host component with the verified
  2.9.3 host while retaining the installed ESP32-C6 2.12.8 firmware.
- Serialized short HTTP transactions and reserved exclusive network ownership
  for Wi-Fi scans and actual firmware downloads.
- Prevented the GitHub release catalog from blocking Custom URL OTA startup.
- Expanded the PSRAM-backed GitHub release response buffer from 128 KiB to
  256 KiB so the growing stable and nightly catalog is not discarded.
- Added visible release-catalog and OTA-start failure diagnostics.

### Validation

- Verified sustained WebSocket operation, inactive-printer health polling,
  chooser updates and repeated active-printer switching without an
  unrecoverable SDIO restart.
- Verified Devices, Stable OTA, Nightly OTA and Custom URL OTA workflows on
  the target panel.

## [5.1.1] - 2026-07-31

### Fixed

- Matched the ESP-Hosted P4 component and C6 firmware at 2.12.8.
- Stabilized Devices and OTA transitions by retaining one capability-aware
  WebSocket subscription and quiescing competing network activity before OTA.
- Preserved TX byte transfers with RX block transfers to avoid intermittent
  unrecoverable SDIO timeout resets.
- Added boot diagnostics for the ESP32-C6 co-processor firmware version.

### Build

- Added a guarded CMake hook that reapplies the tested ESP-Hosted transfer
  mode after managed-component regeneration.
- Kept the known-good ESP-IDF 5.4.4 and 40 MHz four-bit SDIO configuration.

### Validation

- Verified repeated Devices-to-OTA cycles, successful OTA completion and
  reboot with matching ESP-Hosted 2.12.8 host and co-processor versions.


## [5.1.0] - 2026-07-31

### Added

- Added a capability-aware Calibration workspace with guided PID, Input
  Shaper, Axis Twist, Z Tilt, Pressure Advance, Probe Z and custom workflows.
- Added shared manual-probe controls, calibration session tracking and
  confirmation before persistent SAVE_CONFIG operations.
- Added a capability-aware Devices catalog with category filters, pagination
  and synchronized live values.
- Added printer-action resolution and a repeatable v5 feature-architecture
  ownership audit.

### Changed

- Split Calibration into page composition, motion, Pressure Advance and
  manual-probe modules.
- Split Bed Mesh into page composition, gestures, rendering and profile
  controls.
- Split Devices into page composition, catalog view, live-value adapter and
  controller layers.
- Preserved the existing Console and Macros page/controller boundaries.

### Validation

- Verified incremental and final ESP-IDF 5.4.4 builds on the target firmware
  tree.
- Verified Calibration, Bed Mesh, Devices, Console and Macros on the target
  panel.
- Verified architecture, version, public-tree and firmware identity audits.

## [5.0.0] - 2026-07-28

### Added

- Added Bed Mesh as a dedicated sidebar page with a solid height-colored 3D
  surface, optional surface grid, rear X/Y/Z reference planes, origin markers
  and minimum, maximum and range statistics.
- Added drag rotation, responsive pinch zoom and two-finger graph panning.
- Added Bed Mesh calibration and detected profile management.
- Added a dedicated Console page with bounded command/response history,
  JSON-safe transport and response severity classification.
- Added automatic discovery of public Klipper macros with helper-macro
  filtering, execution confirmation and Console history integration.

### Changed

- Reordered the sidebar into Dashboard, Printer, Files, Bed Mesh, Macros,
  Console, Telemetry, Drybox, Network and Settings.
- Replaced the BED-card long-press entry point with a first-class Bed Mesh
  destination.
- Routed the new pages through shared themes, semantic buttons, modal popups,
  standard page geometry and existing Moonraker transport.
- Moved persistent Macros page and shell state into PSRAM-backed contexts
  allocated after scheduler startup.

### Fixed

- Corrected Bed Mesh pinch direction, sensitivity, redraw pacing and gesture
  competition.
- Corrected mesh origin placement, surface-line visibility and rear reference
  grid placement.
- Prevented overlapping profile-name copies during profile sorting.
- Protected FreeRTOS timer-task creation from the internal startup-RAM
  regression introduced by static Macros and sidebar state.

### Validation

- Added v5-specific build, startup, sidebar, Bed Mesh, Macros and Console
  release gates.

## [4.2.2] - 2026-07-26

### Changed

- Unified active-print filename presentation across the Dashboard and Printer
  page.
- Made `virtual_sdcard.progress` the primary live progress source, with
  `display_status.progress` retained as a compatibility fallback.
- Unified Remaining and ETA calculations under the shared printer controller.
- Made the top bar show the actual estimated completion clock instead of
  labeling the remaining-duration value as ETA.

### Fixed

- Corrected volumetric-flow presentation by treating retraction velocity as a
  magnitude and suppressing insignificant idle noise.
- Kept Dashboard, Printer page and top-bar timing values synchronized.
- Made completed jobs report `0:00` remaining while unknown timing remains
  `--:--`.


## [4.2.1] - 2026-07-25

### Added

- Added an on-device browser for stable releases and identity-aware nightly
  builds published by the official PrinterHMI GitHub repository.
- Added separate `STABLE` and `NIGHTLY` release channels with development-build
  warnings and exact installed-nightly detection.
- Added release status, publication date and time, firmware size and
  release-note details for each compatible OTA asset.
- Added explicit installation, downgrade and same-version reinstall
  confirmation paths.
- Added a secondary custom OTA URL path for local and development servers.

### Security

- Added trusted certificate-bundle verification to the GitHub Releases API
  request and HTTPS release-asset OTA download.
- Restricted stable entries to non-draft semantic-version releases containing
  the exact expected PrinterHMI OTA asset.
- Restricted nightly entries to prereleases with strict nightly tags, exact
  firmware assets and matching embedded-identity release metadata.

### Changed

- Made the official remote release browser the primary Settings OTA entry.
- Kept GitHub catalog parsing off the LVGL thread.
- Moved release-catalog buffers, task stack, mutex and selected-release state
  to PSRAM-backed runtime allocation to protect startup internal RAM.
- Increased OTA HTTP transmit buffering for GitHub signed-asset redirects.
- Updated nightly publishing so each firmware image embeds its exact nightly
  tag while restoring the stable version file after the build.

## [4.2.0] - 2026-07-25

### Added

- Added versioned custom-theme packages loaded from the SD card.
- Added custom-theme discovery, validation, preview, selection, persistence,
  configuration backup/restore and protected removal.
- Added per-page custom layout geometry, palette, radius and surface-opacity
  overrides with built-in theme fallbacks.

### Changed

- Upgraded LVGL from 9.2.2 to 9.5.0.
- Kept Foundry, Operator and Dark Glass compiled into firmware as protected
  fallback themes.

### Fixed

- Added missing standard I/O declarations found by the LVGL clean rebuild.

### Validation

- Verified a clean ESP-IDF 5.4.4 build with LVGL 9.5.0.
- Verified startup, navigation, built-in themes, popups, previews, telemetry,
  scrolling and display sleep/wake on target hardware.

## [4.1.0] - 2026-07-24

### Added

- Added capability-driven discovery and controls for as many as four hotends,
  including live temperatures, independent targets and active-tool selection.
- Added live Moonraker switch and motion filament-sensor status, with compact
  single-sensor state and detailed multi-sensor reporting.
- Added operator event history with chronological live updates and clear
  control.
- Added configuration backup and restore.
- Added Moonraker discovery directly to printer profile Add/Edit.
- Added an active-print layer fallback based on file metadata when the slicer
  does not publish `SET_PRINT_STATS_INFO`.
- Added nightly firmware and SHA-256 publication through the end-of-night
  checkpoint workflow.

### Changed

- Made printer controls reflect discovered Moonraker capabilities.
- Added auto-scaling telemetry ranges and removed unnecessary chart sliders.
- Hardened WebSocket profile rebinding, stale-client event handling and
  capability rediscovery.
- Expanded Dashboard status cards for filament state while preserving preview
  proportions.
- Enabled the two-framebuffer, avoid-tearing LVGL direct-mode display path.
- Separated the fast OTA UI timer from the general application refresh timer.
- Moved ESP-Hosted/C6 transport initialization ahead of visible display
  startup.
- Normalized OTA keyboard, editor and progress-popup transitions.

### Fixed

- Fixed delayed OTA keyboard and progress-popup closure.
- Fixed OTA cancellation responsiveness and final image validation handling.
- Fixed Add Printer host/IP and hostname text entry.
- Fixed active-printer connection failure and recovery states.
- Fixed live capability state after switching between Moonraker profiles.
- Reduced startup flashing to a single initial panel appearance.
- Removed obsolete UI compatibility symbols reported by the compiler.

### Validation

- Verified clean ESP-IDF 5.4.4 builds and target operation.
- Verified cold boot, warm reboot, power-cycle and display sleep/wake behavior.
- Verified multi-printer switching, Moonraker/Klipper restart recovery,
  previews, telemetry, layer reporting and printer controls.
- Verified configuration backup/restore and OTA update behavior.

## [4.0.0] - 2026-07-22

### Added

- Multi-printer profile management for up to four Moonraker endpoints.
- Runtime Classic, Operator and Dark Glass themes.
- Accent, density and accessibility appearance controls.
- Theme Lab and theme previews.
- Persistent timezone, brightness and display-sleep settings.
- Modal shared popups with normalized footers.
- Exclude-object visualization and selection.
- Files search, row thumbnails, long-press preview and metadata display.
- Printer-profile preview caching on SD storage.
- PrinterHMI logo assets and splash integration.

### Changed

- Normalized operator pages, status bars, page geometry and popup controls.
- Routed current UI styling through shared theme and component modules.
- Reduced routine serial output after startup stability testing.
- Moved suitable large buffers and preview data toward PSRAM-backed storage.

### Fixed

- Protected LVGL updates with the display lock during startup and profile
  identity changes.
- Corrected OTA first-boot validation and rollback cancellation.
- Corrected clock timezone handling after SNTP synchronization.
- Corrected several popup, file-preview and cancel-object build/runtime defects.

## Historical releases

The v3.0 through v3.3 transition was an iterative hardware bring-up and UI


## Development Update — Public Repository Hardening

### Public repository audit modularization

Extracted the embedded public-tree safety audit from `tools/end_of_night_checkpoint.sh` into the new reusable script:

* `tools/audit/public_tree_audit.sh`

`end_of_night_checkpoint.sh` now delegates repository validation to the standalone audit tool, making the audit reusable for future GitHub Actions workflows and manual validation while preserving existing checkpoint behavior.

### Compiler format-warning cleanup

Removed the global compiler suppression:

```cmake
add_compile_options(-Wno-format)
```

and replaced it with:

```cmake
add_compile_options(-Wformat=2)
```

Resolved every format warning originating from PrinterHMI-owned source code.

Changes included:

* Safe truncation handling for dashboard print filenames.
* Safer folder path construction in the Files controller.
* Increased buffer size for custom temperature popup initialization.
* Replaced unnecessary empty `snprintf()` usage with direct buffer clearing.

### Validation

Completed successfully:

* Clean project build.
* No remaining PrinterHMI-owned format warnings.
* Hardware smoke testing passed.
* Public repository safety audit continues to pass after modularization.

Remaining format warnings originate only from third-party components (ESP-IDF and LVGL) and are outside PrinterHMI source ownership.

### Project impact

This work improves overall code quality and prepares the project for future continuous integration by:

* Eliminating a project-wide compiler warning suppression.
* Making repository safety validation reusable.
* Reducing technical debt without changing runtime behavior.

ownership refactor. Its original plans, crash records and step-by-step logs are
retained verbatim under `docs/history/`.
