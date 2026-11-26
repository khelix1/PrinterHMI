#include "thumbnail_render.h"

#include <stddef.h>
#include <string.h>

#if LV_USE_LODEPNG
#include "libs/lodepng/lodepng.h"
#endif

#include "draw/lv_image_decoder_private.h"

static uint16_t thumbnail_render_rgb565_from_rgb(
    uint8_t red,
    uint8_t green,
    uint8_t blue)
{
    return (uint16_t)(
        ((uint16_t)(red >> 3) << 11) |
        ((uint16_t)(green >> 2) << 5) |
        ((uint16_t)(blue >> 3)));
}

static bool thumbnail_render_read_pixel(
    const uint8_t *base,
    uint32_t stride,
    int x,
    int y,
    lv_color_format_t color_format,
    uint16_t *out)
{
    if (!base || !out || x < 0 || y < 0) {
        return false;
    }

    const uint8_t *pixel =
        base + ((uint32_t)y * stride);

    if (color_format == LV_COLOR_FORMAT_RGB565) {
        const uint16_t *row =
            (const uint16_t *)pixel;

        *out = row[x];
        return true;
    }

    if (color_format == LV_COLOR_FORMAT_RGB888) {
        pixel += x * 3;

        *out = thumbnail_render_rgb565_from_rgb(
            pixel[0],
            pixel[1],
            pixel[2]);

        return true;
    }

    if (color_format == LV_COLOR_FORMAT_XRGB8888 ||
        color_format == LV_COLOR_FORMAT_ARGB8888) {
        pixel += x * 4;

        /*
         * LVGL's decoded 32-bit buffer is stored B, G, R, X/A
         * on this target, matching the previous main.c renderer.
         */
        *out = thumbnail_render_rgb565_from_rgb(
            pixel[2],
            pixel[1],
            pixel[0]);

        return true;
    }

    return false;
}

static bool render_rgb565(
    const lv_image_dsc_t *image,
    uint16_t *destination,
    int destination_width,
    int destination_height,
    int *packed_width,
    int *packed_height)
{
    if (!image ||
        !destination ||
        destination_width <= 0 ||
        destination_height <= 0) {
        return false;
    }

    /* Callers often supply a temporary PNG descriptor. Decode without
     * retaining that stack address or a second full-size image in LVGL cache.
     */
    lv_image_decoder_args_t args = { .no_cache = true };
    lv_image_decoder_dsc_t decoder;
    lv_result_t result =
        lv_image_decoder_open(&decoder, image, &args);

    if (result != LV_RESULT_OK ||
        !decoder.decoded ||
        !decoder.decoded->data) {
        lv_image_decoder_close(&decoder);
        return false;
    }

    const lv_draw_buf_t *decoded =
        decoder.decoded;

    int source_width =
        (int)decoded->header.w;

    int source_height =
        (int)decoded->header.h;

    if (source_width <= 0 || source_height <= 0) {
        lv_image_decoder_close(&decoder);
        return false;
    }

    uint32_t stride =
        decoded->header.stride;

    lv_color_format_t color_format =
        decoded->header.cf;

    const uint8_t *source =
        (const uint8_t *)decoded->data;

    if (packed_width && packed_height) {
        /* Pack the complete source into the largest aspect-preserving rectangle
         * within the caller's capacity. No synthetic letterbox pixels. */
        int width = destination_width;
        int height = (int)((int64_t)source_height * width / source_width);
        if (height > destination_height) {
            height = destination_height;
            width = (int)((int64_t)source_width * height / source_height);
        }
        if (width < 1) width = 1;
        if (height < 1) height = 1;
        bool valid = true;
        for (int y = 0; y < height && valid; y++) {
            int sy = (int)((int64_t)y * source_height / height);
            for (int x = 0; x < width; x++) {
                int sx = (int)((int64_t)x * source_width / width);
                if (!thumbnail_render_read_pixel(source, stride, sx, sy, color_format,
                        &destination[(size_t)y * width + x])) {
                    valid = false;
                    break;
                }
            }
        }
        lv_image_decoder_close(&decoder);
        if (valid) { *packed_width = width; *packed_height = height; }
        return valid;
    }

    size_t destination_pixels =
        (size_t)destination_width *
        (size_t)destination_height;

    for (size_t index = 0;
         index < destination_pixels;
         index++) {
        destination[index] = 0x0000;
    }

    int draw_width =
        destination_width;

    int draw_height =
        (int)((int64_t)source_height * draw_width / source_width);

    if (draw_height > destination_height) {
        draw_height = destination_height;
        draw_width =
            (int)((int64_t)source_width * draw_height / source_height);
    }

    /* A one-pixel-wide/tall thumbnail still has a valid fitted preview. */
    if (draw_width < 1) draw_width = 1;
    if (draw_height < 1) draw_height = 1;

    int offset_x =
        (destination_width - draw_width) / 2;

    int offset_y =
        (destination_height - draw_height) / 2;

    for (int y = 0; y < draw_height; y++) {
        int source_y =
            (y * source_height) / draw_height;

        for (int x = 0; x < draw_width; x++) {
            int source_x =
                (x * source_width) / draw_width;

            uint16_t pixel = 0x0000;

            if (!thumbnail_render_read_pixel(
                    source,
                    stride,
                    source_x,
                    source_y,
                    color_format,
                    &pixel)) {
                pixel = 0x0000;
            }

            destination[
                (y + offset_y) * destination_width +
                (x + offset_x)
            ] = pixel;
        }
    }

    lv_image_decoder_close(&decoder);
    return true;
}

bool thumbnail_render_to_rgb565_fit(const lv_image_dsc_t *image, uint16_t *destination,
    int width, int height)
{
    return render_rgb565(image, destination, width, height, NULL, NULL);
}

bool thumbnail_render_to_rgb565_aspect(const lv_image_dsc_t *image,
    uint16_t *destination, int max_width, int max_height, int *width, int *height)
{
    if (!width || !height) return false;
    *width = *height = 0;
    return render_rgb565(image, destination, max_width, max_height, width, height);
}

#if LV_USE_LODEPNG
bool thumbnail_render_is_png(const uint8_t *data, size_t size)
{
    static const uint8_t signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
    return data && size >= sizeof(signature) && !memcmp(data, signature, sizeof(signature));
}

static bool render_png_rgb565(const uint8_t *data, size_t size,
    uint16_t *destination, int max_width, int max_height, int *width, int *height)
{
    if (!data || !destination || max_width <= 0 || max_height <= 0) return false;

    /* LVGL 9.5's LodePNG returns a draw buffer containing RGBA bytes. It
     * requires initialized draw buffer handlers, but does not use the
     * shared image decoder list or cache. */
    LodePNGState state;
    lodepng_state_init(&state);
    state.info_raw.colortype = LCT_RGBA;
    state.info_raw.bitdepth = 8;
    state.decoder.read_text_chunks = 0;
    state.decoder.max_icc_size = 256 * 1024;

    unsigned sw = 0, sh = 0;
    unsigned char *decoded = NULL;
    unsigned error = lodepng_inspect(&sw, &sh, &state, data, size);
    if (!error && sw && sh && sw <= 2048 && sh <= 2048 && sw * sh <= 1024 * 1024) {
        /* 16-bit RGBA plus row filters and Adam7 pass overhead. */
        state.decoder.zlibsettings.max_output_size = 8u * sw * sh + 2u * sh + 8u;
        error = lodepng_decode(&decoded, &sw, &sh, &state, data, size);
    }
    lodepng_state_cleanup(&state);
    lv_draw_buf_t *buffer = (lv_draw_buf_t *)decoded;
    if (error || !buffer || !buffer->data) {
        if (buffer) lv_draw_buf_destroy(buffer);
        return false;
    }

    int w = max_width;
    int64_t fitted_height = (int64_t)sh * w / sw;
    int h = max_height;
    if (fitted_height > max_height) {
        w = (int)((int64_t)sw * h / sh);
    } else {
        h = (int)fitted_height;
    }
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    bool packed = width && height;
    size_t stride = packed ? w : max_width;
    if (!packed) {
        memset(destination, 0, (size_t)max_width * max_height * sizeof(*destination));
        destination += (size_t)((max_height - h) / 2) * stride + (max_width - w) / 2;
    }

    /* Advance source X by the quotient and remainder instead of dividing
     * for every destination pixel (up to 900 x 520 in the lightbox). */
    unsigned step = sw / (unsigned)w;
    unsigned remainder = sw % (unsigned)w;
    for (int y = 0; y < h; ++y) {
        const uint8_t *row = buffer->data + ((int64_t)y * sh / h) * buffer->header.stride;
        uint16_t *out = destination + (size_t)y * stride;
        unsigned sx = 0, fraction = 0;
        for (int x = 0; x < w; ++x) {
            const uint8_t *pixel = row + sx * 4;
            out[x] = thumbnail_render_rgb565_from_rgb(pixel[0], pixel[1], pixel[2]);
            sx += step;
            fraction += remainder;
            if (fraction >= (unsigned)w) {
                fraction -= (unsigned)w;
                ++sx;
            }
        }
    }
    lv_draw_buf_destroy(buffer);
    if (packed) { *width = w; *height = h; }
    return true;
}

bool thumbnail_render_png_rgb565_aspect(const uint8_t *data, size_t size,
    uint16_t *destination, int max_width, int max_height, int *width, int *height)
{
    if (!width || !height) return false;
    *width = *height = 0;
    return render_png_rgb565(data, size, destination, max_width, max_height, width, height);
}

bool thumbnail_render_png_rgb565_fit(const uint8_t *data, size_t size,
    uint16_t *destination, int width, int height)
{
    return render_png_rgb565(data, size, destination, width, height, NULL, NULL);
}
#endif
