#pragma once

#include <math.h>
#include <stdio.h>

/* Pass percentages here, not normalized Moonraker fractions. */
static inline int device_format_percentage_suffix(char *out, size_t size, double percent,
                                                  const char *suffix)
{
    if (percent > 0 && percent < 0.5)
        return snprintf(out, size, "<1%s", suffix);
    return snprintf(out, size, "%.0f%s", round(percent), suffix);
}

static inline int device_format_percentage(char *out, size_t size, double percent)
{
    return device_format_percentage_suffix(out, size, percent, "%");
}
