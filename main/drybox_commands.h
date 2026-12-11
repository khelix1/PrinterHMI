#pragma once

enum { DRYBOX_STOP_COMMAND = 4, DRYBOX_COMMAND_COUNT };
static const char *const drybox_commands[DRYBOX_COMMAND_COUNT] = {
    "DRY_PLA", "DRY_PETG", "DRY_HOLD", "DRY_RESUME", "DRY_STOP",
};
