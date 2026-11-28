# Preview rendering

Dashboard, Printer and Files previews preserve the complete source image. The
shared RGB565 renderer packs the complete original into an aspect-aware canvas
within the existing 286×215 capacity, without synthetic letterbox pixels or
cutting off model edges. A 900×520 source produces 286×165 pixels; a portrait
520×900 source produces 124×215. Native LVGL `CONTAIN` fits that canvas into the page's
preview frame with no extra inset. Different image/frame proportions leave
unused space instead of cropping or stretching. This supersedes the earlier
center-crop/`COVER` policy after Operator previews were reported cut off.

The fullscreen high-resolution path still displays the complete original
thumbnail with aspect-fit rendering. Its initial cached fallback now preserves
the full model too. Existing black pixels in slicer thumbnails remain part of
the image. Cache bounds, loading behavior and tap-to-close are unchanged.

## Cache ownership and bounds

Profile previews hold at most four RGB565 buffers bounded by 286×215 pixels. Active publications
reuse an equal-sized buffer; PNG publications keep a staging buffer until decode
succeeds so a failed decode cannot damage the previous preview. All profile cache
access is under the display lock. LVGL image resources are dropped before a
source descriptor or its backing pixels change. Invalidation retains storage
while old widgets may still reference it; reset requires consumers to be detached
and keeps revision numbers advancing.

Files keeps at most 24 RGB565 buffers with the same maximum capacity. The worker renders into one
PSRAM staging buffer, then takes the display lock before the slot mutex and
transfers ownership into the current slot. There is no second permanent copy.
Stale generations are discarded; old storage is dropped/freed only under the
same display lock. Slot buffers remain bounded across page generations rather
than being treated as a leak when retained after navigation.

The two pools together retain at most 3,443,440 bytes of RGB565 pixel data. This
excludes descriptor metadata, active page canvases, staging, compressed PNGs,
transient decoder work and the fullscreen buffers. Pixel buffers in these pools
use PSRAM only; allocation failure preserves the previous valid profile preview
or leaves a Files placeholder instead of consuming large internal-RAM blocks.

Fullscreen owns a small, aspect-preserving fallback snapshot independently of
the source page or cache. The worker fetches and decodes the larger PNG, then
hands its buffer to the UI timer. Installing the 900×520 fullscreen canvas
releases the fallback. Closing the overlay cancels pending delivery and releases
its owned buffers. A transfer already in flight can finish, but its result is
discarded if the lightbox or printer has changed.

The shared decoder already uses `no_cache` for temporary image descriptors and
closes its decode session on success/failure; this behavior is retained. SD cache
retention and download-buffer ownership are described below.

## Verification

Run `python3 tools/audit/preview_cache_ownership_test.py` for profile cache bounds,
PSRAM failure, Files publication/ownership and fullscreen lifetime checks.
Run `python3 tools/audit/preview_fill_test.py` with managed LVGL sources, or supply
`--lvgl-dir /path/to/lvgl`. Tests build real LVGL and check wide/portrait/square
sources, fit sampling, buffer guards, extreme aspect ratios, fullscreen fit and
preview-well containment. The retained fill utility has separate crop checks.

On hardware, check Dashboard and Printer for the same print, including reconnect,
profile switching and reopening each page. Confirm that previews retain the complete model
without distortion and that tapping opens the complete high-resolution
thumbnail. Check the Files preview and its popup, normal/larger text themes,
loading placeholders, unavailable previews and tap-to-close behavior.

## SD cache retention and transfer buffers

File-preview PNGs in `/sdcard/hmi/thumbs`
use a cache key derived from the printer host and port, complete G-code path,
and thumbnail path. Older filename-only entries are not reused and age out
during normal cleanup. That directory and legacy `thumbs32` retain at most 64 PNG files and 16 MiB each during normal writes. Cleanup evicts
older modification times, keeps the newly written PNG, and resolves equal times
by filename. This is write-age retention, not an access-based LRU. Only immediate
regular `.png` files participate; profile startup previews, metadata, nested
directories and user files are excluded. An existing large backlog drains by up
to 64 deletions per successful write. Cleanup is best effort on SD errors and
runs during cache writes, never as a new boot scan.

`thumbnail_cache_io` owns the portable write/retention policy. The manager
serializes cache reads and writes with a lazily initialized mutex. Writes stage
to a sibling `.tmp`, close it and rename it into place; failed write/close/rename
removes staging and preserves the preceding cache when replacement rollback
succeeds. For filesystems rejecting overwrite with EEXIST, replacement uses a
sibling `.bak` and restores it if installation fails. Filesystem replacement
semantics and power-loss durability still depend on the SD filesystem. Individual
PNG writes remain capped at 512 KiB. Cache failure remains optional: downloaded
previews can display without SD storage.

Moonraker downloads retain the existing 512 KiB receive capacity, timeout and
network ownership. Successful transfers attempt a PSRAM realloc to the actual
PNG size before handing ownership to the caller. Allocation failure preserves
the complete original buffer; existing decode/publication/release paths remain
responsible for freeing it. Small previews and 900×520 fullscreen sizing are
unchanged. That behavior was introduced during the LVGL modernization; see the current
changelog for release status.

## Aspect-aware pipeline checks

Dashboard, Printer, and File Details decode PNGs in the render worker and bind
the result on the UI timer. Active-print and File Details requests each keep
their newest waiting render. The active result must match the printer and
print-job revision; the details result must match the current selection.
The worker saves an accepted preview to SD after the UI has installed it.

Live and details requests share one downloader. Its current request owns its
file until delivery, independently of which file is selected in Files. If
details opens during an active download, the latest open selection takes the
next turn. Finishing a print retires live work without cancelling details.

`python3 tools/audit/aspect_preview_pipeline_test.py` exercises the production
Dashboard restore/apply/render-worker functions and Active Print canvas reuse
against real LVGL. It checks wide/portrait/square dimension changes, packed stride,
source-header invalidation, deferred UI delivery, competing renders, stale
worker rejection, and containment across themes and text sizes. Renderer tests verify each packed
pixel, output dimensions and untouched buffer tails; cache tests cover variable
Files descriptor dimensions and publication ownership.

On hardware, compare wide, tall and square previews on Dashboard, Printer and
Files, including the ready-to-print popup and fullscreen fallback. Images should
use more of the frame where old cache padding limited them, retain the whole
model and stay stable across profile/page/theme switches. Source PNG black
borders remain. The full-resolution lightbox path is unchanged.

## Revision-aware Files row cache

Files rows use a 96×96 RGB565 canvas and select the smallest adequate source
thumbnail from Moonraker metadata, with the available larger source as fallback.
A list reload preserves READY buffers only when profile generation, endpoint,
credentials, file path, size and modification time match. The catalogue and queue
retain their existing 64-entry bound. Missing/invalid revision metadata disables
reuse. Profile changes are fenced before I/O, decode/store and publication.

With SD mounted, decoded pixels are stored in 256 fixed buckets under
`/sdcard/hmi/rows/00.rgb` through `ff.rgb` (about 4.8 MB of live records). Headers
include the full profile slot, saved connection scope, endpoint, and file revision key, dimensions, exact byte length and
header/pixel checksums. Collisions, invalid dimensions, corrupt/truncated/trailing
records miss safely. Replacement is best-effort with bounded temporary/backup
names; an SD failure falls back to network/decode. Credentials are not stored.
The File Details popup keys saved PNGs on the same identity plus the resolved
thumbnail path. It obtains file size and modification time in the existing
Moonraker metadata request. A missing scope or file revision bypasses disk reuse
and falls back to the live request. Old row cache entries recycle in place; older
PNG cache names are no longer consulted. Live-print previews continue to use
their separate profile snapshot.

Unseen files still pay the initial HTTP/decode cost. RAM hits avoid both during
the session, and decoded SD hits retain the benefit across restarts. File-list
HTTP latency is unchanged. The operator verified the source branch's Files
behavior across reboots; the independently ported firmware needs a panel smoke test.

## Printer switch continuity (v7.1.36-dev)

The profile callback clears old ownership once before restoring the new profile's
endpoint-validated cached preview. It must not call another preview reset after
that restoration. When live print status arrives, a matching RGB canvas stays
visible while fresh metadata/PNG verification proceeds. The source PNG image
objects are still retired before freeing PNG memory; RGB canvases own separate
pixel storage. A different filename or invalidated profile name clears the old
canvas. Profile switching clears canvas names before destination cache restore,
so identical filenames from different printers cannot establish ownership alone.
Fresh fetches and bounded retries are retained; a failed verification can leave
the last validated cached image visible. This does not retain stale telemetry as
live printer state or change fullscreen/source selection policy.


Thumbnail HTTP downloads use the owning job's captured Moonraker API key,
including an explicitly empty key for an unauthenticated profile. Credentials
are forwarded separately from the encoded thumbnail path. The selected-file
download manager is bound to the captured active endpoint/generation and clears
its temporary key before releasing each job.
