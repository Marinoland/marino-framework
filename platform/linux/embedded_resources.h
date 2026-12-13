#ifndef MARINO_EMBEDDED_RESOURCES_H
#define MARINO_EMBEDDED_RESOURCES_H

#include <glib.h>

typedef struct {
    const char *path;
    const unsigned char *data;
    gsize length;
} MarinoEmbeddedResource;

extern const unsigned char marino_embedded_key[16];
extern const MarinoEmbeddedResource marino_embedded_resources[];

char *marino_resource_normalize(const char *relative_path, GError **error);
char *marino_resource_resolve(const char *current_resource,
                            const char *relative_path,
                            GError **error);
char *marino_resource_read(const char *relative_path, gsize *length, GError **error);

#endif
