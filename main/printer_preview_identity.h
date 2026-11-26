#pragma once

#include <stdbool.h>
#include <string.h>

/* Moonraker G-code names are relative to the gcodes root. Some callers
 * include a leading slash or "./"; folder names and case remain significant. */
static inline const char *printer_preview_relative_name(const char *name)
{
    if (!name) return "";
    while (*name == '/' || (name[0] == '.' && name[1] == '/'))
        name += (*name == '/') ? 1 : 2;
    return name;
}

static inline bool printer_preview_has_name(const char *name)
{
    name = printer_preview_relative_name(name);
    return *name && strcmp(name, "No file") != 0 && strcmp(name, "--") != 0;
}

static inline bool printer_preview_same_file(const char *left, const char *right)
{
    return printer_preview_has_name(left) && printer_preview_has_name(right) &&
        !strcmp(printer_preview_relative_name(left), printer_preview_relative_name(right));
}

static inline bool printer_preview_can_show(const char *cached, bool active_print, const char *job)
{
    return printer_preview_has_name(cached) &&
        (!active_print || printer_preview_same_file(cached, job));
}
