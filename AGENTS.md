# PrinterHMI development workflow

PrinterHMI is an ESP32-P4 touchscreen HMI for Klipper printers through Moonraker. Firmware uses C, LVGL, and ESP-IDF. The ESP32-C6 coprocessor handles Wi-Fi through ESP-Hosted. The GitHub mirror is `khelix1/PrinterHMI`. The primary Linux Mint checkout is `~/P4/PrinterHMI_v3_2`. `~/P4/PrinterHMI-local-ai` is a trial worktree. Keep work inside the checkout the user opened. The primary checkout may supply an existing build dependency.

## Start of a session

- Read `docs/AI_HANDOFF.md` if present. Check the working directory, `git status --short --branch`, `git log -1 --oneline`, and relevant pending diffs. Establish the actual branch or detached HEAD, commit, and development version from the checkout before making changes. Use GitHub for published state and the local checkout for applied but unpublished work.
- Preserve existing edits and staged work. Review the latest supplied patch and local diff before building a follow-up. If a file already has user changes, work with them. Ask only if a material conflict cannot be resolved safely from the evidence.
- Use the source, relevant tests, and existing project documentation to orient yourself. Read the callers, callback ownership, and matching assertions before changing code. Inspect only the relevant files in depth and expand along the affected call paths.

## What the user's shorthand means

- **“Next” or “next batch”** means pick up the active pass, identify the next concrete issue, and carry it through inspection, fix, and verification. State the scope briefly and proceed. **“Next large batch”** means group several verified, related fixes that share a user workflow or validation path.
- For the current bug pass, prioritize what operators see or experience across the project. Look beyond the chooser and leave Demo outside the pass unless the user brings it back into scope. Good surfaces to inspect include dialogs, navigation, Files, Devices, the Printer page, Settings, Tools, and stale or misleading feedback.
- For a review or Plan request, inspect and report findings. For an authorized implementation in Build mode, edit locally, run the relevant checks, and show the result. If the user asks for a transferable patch, deliver a reviewable patch or the established versioned Python apply script. Follow existing version conventions. For an apply script, validate the intended repository, branch or base revision and expected file state, run `git apply --check` before applying, preserve existing changes, and verify resulting files and `git diff --check`. Follow the existing backup and hash-verification conventions where applicable.

## UI and firmware expectations

- Match the actual tablet. Preserve existing visual language and shared widgets. Prefer compact, flat sections, consistent dividers, clear contrast, and no decorative cards or side scrollbars in the chooser. Respect narrow layouts, large text, density, and accessibility settings.
- For Appearance work, follow the current branch's intentional theme set. The established simplified chooser uses **Studio Dark** as default and **Operator** as the other built-in choice. Preserve supported saved choices and follow the user's instructions for custom themes. Match Studio Dark to the real firmware theme.
- Verify keyboard layout, focus/cursor, and dismissal wherever the keyboard is reused. Keep feedback local to the initiating workflow when practical. Check Close/Back, reopening, cancellation, retry after failure, duplicate taps, and printer switching where relevant. Old callbacks, pending commands, and stale data must not appear to belong to the newly selected printer.
- When touching transport, backup, or OTA, preserve established profile security, recovery, and confirmation behavior. For Theme Maker changes, compare the native LVGL preview to firmware behavior and check popup close actions and export compatibility.

## Build and verify

- Reuse the checks under `tools/audit/`. Read each relevant audit to confirm what it exercises. Add a regression check when the existing audits would miss the failure. Run `git diff --check`, review `git diff --stat` and the patch, and report staged changes separately if relevant.
- When I ask to build, compile, or verify that the firmware compiles, run the following from the root of the current PrinterHMI checkout on the machine with ESP-IDF installed:

  ```bash
  bash tools/build_idf6_hosted3.sh
  ```

  Pass no arguments. The wrapper loads ESP-IDF 6.0.2, applies the project's build patches, and puts build output under `build-idf6-hosted3/`. Confirm the wrapper exists in the current checkout. Wait for the build to finish and report the exit status. If it fails, show the first actionable error.

- For the Bed Mesh host audit in the trial worktree, run:

  ```bash
  python3 tools/audit/bed_mesh_profiles_layout_test.py \
    --lvgl-dir ~/P4/PrinterHMI_v3_2/managed_components/lvgl__lvgl
  ```

  This command covers native profile layouts, live mesh viewing, and standalone compilation. If an assertion fails, identify the affected UI element, code path, and likely operator-visible effect. Report physical tablet verification separately.

- Report the files changed, what the operator experiences, the exact commands and observed results, and any remaining tablet or printer checks. For UI changes, give a short click-through using the relevant theme, density, text scale, or printer state. For releases, follow the checkout's release instructions and verify the intended version, artifact layout, and checksums.

## Keep the handoff current

When asked to start or update the handoff, maintain `docs/AI_HANDOFF.md` with the verified branch/commit/version, pending diff or applied-patch state, current scope, completed fixes, exact checks and outcomes, tablet/printer verification still pending, and the next concrete task. Treat it as a compact working record. Base it on current evidence and name anything still unknown. Keep durable workflow preferences here.

For the first handoff in the trial worktree, inspect whether the Bed Mesh footer height diagnostic is still pending. If it is, check that it uses a signed `int32_t` height with `PRId32`, `%u` for the unsigned button index, and the existing 48-pixel threshold. Record only what the checkout and actual audit results support. Establish the main checkout's current development version separately when working there.
