#pragma once

#include <math.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
    double size;
    double modified;
} files_preview_revision_t;

static inline uint64_t files_preview_hash_field(uint64_t hash, const char *field)
{
    do {
        hash ^= (unsigned char)*field;
        hash *= UINT64_C(1099511628211);
    } while (*field++);
    return hash;
}

/* Both caches use the same non-secret connection and file identity. The
 * original full path matters even when basenames or endpoints match. */
static inline uint64_t files_preview_key(const char *host, int port, int profile,
    uint32_t scope, const char *file, files_preview_revision_t revision)
{
    if (!host || !*host || !file || !*file || port < 1 || port > 65535 ||
        profile < 0 || scope == UINT32_MAX ||
        !isfinite(revision.size) || revision.size <= 0 ||
        !isfinite(revision.modified) || revision.modified <= 0) return 0;
    char fields[96];
    int len = snprintf(fields, sizeof(fields), "%d:%d:%lu:%.17g:%.17g",
        port, profile, (unsigned long)scope, revision.size, revision.modified);
    if (len <= 0 || (size_t)len >= sizeof(fields)) return 0;
    uint64_t hash = files_preview_hash_field(UINT64_C(14695981039346656037), "files-preview-v1");
    hash = files_preview_hash_field(hash, host);
    hash = files_preview_hash_field(hash, fields);
    hash = files_preview_hash_field(hash, file);
    return hash ? hash : 1;
}
