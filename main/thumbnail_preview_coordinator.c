#include "thumbnail_preview_coordinator.h"

#include <stdbool.h>
#include <string.h>

#include "esp_timer.h"

#include "printer_controller.h"
#include "thumbnail_manager.h"
#include "printer_preview_identity.h"

static char s_live_preview_file[160];
static uint32_t s_live_preview_generation, s_live_preview_job;
static int64_t s_live_preview_retry_after_us;
static unsigned s_live_preview_attempts;

#define LIVE_PREVIEW_RETRY_DELAY_US (5LL * 1000000LL)
#define LIVE_PREVIEW_MAX_ATTEMPTS 4U

/* Capture all old targets before any DELETE callback can install replacements. */
static void retire_preview_objects(thumbnail_preview_coordinator_context_t *context,
                                   bool keep_dashboard, bool keep_printer)
{
    lv_obj_t **slots[]={keep_dashboard?NULL:context->dashboard_canvas,context->dashboard_image,keep_printer?NULL:context->printer_canvas,keep_printer?NULL:context->printer_image};
    lv_obj_t *old[4]={0};
    for(unsigned i=0;i<4;i++)if(slots[i]){old[i]=*slots[i];*slots[i]=NULL;}
    for(unsigned i=0;i<4;i++)if(old[i]){
        bool duplicate=false;for(unsigned j=0;j<i;j++)if(old[j]==old[i])duplicate=true;
        if(!duplicate)lv_obj_delete(old[i]);
    }
}

void thumbnail_preview_coordinator_reset(void)
{
    s_live_preview_file[0] = '\0';
    s_live_preview_retry_after_us = 0;
    s_live_preview_attempts = 0;
}

void thumbnail_preview_coordinator_update(
    thumbnail_preview_coordinator_context_t *context)
{
    if (!context ||
        !context->printer_state ||
        !context->printer_file) {
        return;
    }

    /*
     * Dashboard / printer preview policy:
     * - Printing/paused: show live print_stats.filename for current host:port.
     * - Switching host/port while printing forces fresh verification.
     * - File-confirm popup uses a separate temporary preview.
     */
    bool live_printing =
        printer_controller_is_live_state(
            context->printer_state) &&
        printer_preview_has_name(context->printer_file);

    if (!live_printing) {
        thumbnail_preview_coordinator_reset();
        return;
    }

    if (thumbnail_manager_task_running()) {
        return;
    }

    size_t file_length = strlen(context->printer_file);
    if (!context->selected_print_file || file_length >= context->selected_print_file_size ||
        file_length >= sizeof(s_live_preview_file)) return;

    int64_t now = esp_timer_get_time();
    bool same_job = context->profile_generation == s_live_preview_generation &&
        context->print_job_revision == s_live_preview_job &&
        printer_preview_same_file(s_live_preview_file, context->printer_file);
    if (same_job) {
        /* An attempted load is not a successful load. Browser-started jobs
         * can arrive before metadata is available, or a download can fail.
         * Retry without requiring Printer-page navigation, but do not keep
         * fetching metadata forever for files that have no thumbnail.
         */
        if ((printer_preview_same_file(context->selected_print_file, context->printer_file) &&
             thumbnail_manager_result() == THUMBNAIL_MANAGER_RESULT_READY) ||
            s_live_preview_attempts >= LIVE_PREVIEW_MAX_ATTEMPTS ||
            now < s_live_preview_retry_after_us) {
            return;
        }
    } else {
        s_live_preview_attempts = 0;
    }

    ++s_live_preview_attempts;
    s_live_preview_retry_after_us = now + LIVE_PREVIEW_RETRY_DELAY_US;

    s_live_preview_generation = context->profile_generation;
    s_live_preview_job = context->print_job_revision;
    memcpy(s_live_preview_file, context->printer_file, file_length + 1);

    memcpy(context->selected_print_file, s_live_preview_file, file_length + 1);

    if (context->set_live_target) {
        context->set_live_target();
    }

    if (context->selected_thumbnail_path) {
        context->selected_thumbnail_path[0] = '\0';
    }

    /* Profile switches invalidate these names before restoring an endpoint-
     * validated RGB canvas. Keep that canvas visible during fresh metadata/PNG
     * verification; RAW image objects still retire before PNG memory is freed. */
    bool keep_dashboard = context->dashboard_canvas && *context->dashboard_canvas &&
        context->dashboard_canvas_file &&
        printer_preview_same_file(context->dashboard_canvas_file, context->printer_file);
    bool keep_printer = ((context->printer_canvas && *context->printer_canvas) ||
        (context->printer_image && *context->printer_image)) &&
        printer_preview_same_file(context->printer_canvas_file, context->printer_file);

    if (context->dashboard_canvas_file && !keep_dashboard) {
        context->dashboard_canvas_file[0] = '\0';
    }

    if (context->printer_canvas_file && !keep_printer) {
        context->printer_canvas_file[0] = '\0';
    }

    thumbnail_manager_set_force_refresh(true);

    retire_preview_objects(context, keep_dashboard, keep_printer);

    if (context->free_thumbnail) {
        context->free_thumbnail();
    }

    if (context->start_delayed) {
        context->start_delayed();
    }
}
