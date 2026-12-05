#pragma once

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include "cJSON.h"

/* Keep headroom for display rounding and signed integer conversion. */
static inline bool moonraker_telemetry_number(const cJSON *item, double scale, double *out)
{
    if (!cJSON_IsNumber(item) || !isfinite(item->valuedouble)) return false;
    double value = item->valuedouble * scale;
    if (!isfinite(value) || fabs(value) > INT32_MAX / 2) return false;
    if (out) *out = value;
    return true;
}

/* A missing field is a partial update. A supplied bad sample retires the reading. */
static inline bool moonraker_sensor_temperature_update(const cJSON *object, double *out)
{
    const cJSON *field = cJSON_GetObjectItemCaseSensitive(object, "temperature");
    if (!field) return false;
    if (!moonraker_telemetry_number(field, 1.0, out) || *out < -273.15)
        *out = -999.0;
    return true;
}

static inline bool moonraker_drybox_program(double value, int maximum)
{
    return value >= 0 && value <= maximum && value == (int)value;
}
