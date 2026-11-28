#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef void (*file_print_start_done_cb_t)(uint32_t request, bool started,
                                           bool uncertain, const char *message);

/* Display-thread entry point. Completion is delivered on the display thread. */
bool file_print_start_queue(const char *file, uint32_t request, uint32_t generation,
                            uint32_t job, file_print_start_done_cb_t done);
