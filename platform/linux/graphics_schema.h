#ifndef MARINO_GRAPHICS_SCHEMA_H
#define MARINO_GRAPHICS_SCHEMA_H

#include <glib.h>
#include <json-glib/json-glib.h>

/* Handwritten component schema. The stored object matches the web
 * normalizeBuiltin authoring snapshot. The caller owns *out. */
char *graphics_schema_store(JsonObject *source, JsonObject **out);
gboolean graphics_schema_known(const char *type);
JsonObject *graphics_schema_copy_object(JsonObject *object);
char *graphics_schema_canonical(JsonNode *node);
char *graphics_schema_canonical_object(JsonObject *object);

#endif
