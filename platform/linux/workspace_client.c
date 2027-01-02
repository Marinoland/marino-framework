#include "workspace_client.h"

#include <glib/gstdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if defined __has_include
#  if __has_include("marino_capabilities.h")
#    include "marino_capabilities.h"
#  endif
#endif
#ifndef MARINO_CAP_WORKSPACE_CORE
#define MARINO_CAP_WORKSPACE_CORE 1
#endif
#ifndef MARINO_CAP_WORKSPACE_EDITOR
#define MARINO_CAP_WORKSPACE_EDITOR 1
#endif
#ifndef MARINO_CAP_WORKSPACE_TRANSPORT
#define MARINO_CAP_WORKSPACE_TRANSPORT 1
#endif


#define WORKSPACE_TEXT_MAX_BYTES ((gsize) 8 * 1024 * 1024)
#define WORKSPACE_BINARY_MAX_BYTES ((gsize) 64 * 1024 * 1024)

typedef struct _WorkspaceRequest WorkspaceRequest;

typedef struct _BuildJob BuildJob;

struct _WorkspaceClient {
    JSGlobalContextRef context;
    JSObjectRef object;
    GtkWindow *window;
    char *apps_root;
    char *framework_root;
    GSubprocess *build_process;
    BuildJob *build_job;
};

struct _WorkspaceRequest {
    WorkspaceClient *client;
    JSObjectRef resolve;
    JSObjectRef reject;
    char *project;
    char *directory;
};

typedef struct _Listed {
    char *name;
    gboolean directory;
    goffset size;
} Listed;

static const char *starter_script =
    "var app = new function() {\n"
    "  this.start = function() {\n"
    "  };\n"
    "}();\n"
    "\n"
    "api.onReady(function() {\n"
    "  app.start();\n"
    "});\n";

static char *
js_copy_string(JSContextRef context, JSValueRef value)
{
    JSStringRef string;
    size_t size;
    char *result;

    if (value == NULL || JSValueIsNull(context, value) || JSValueIsUndefined(context, value)) {
        return g_strdup("");
    }
    string = JSValueToStringCopy(context, value, NULL);
    if (string == NULL) return g_strdup("");
    size = JSStringGetMaximumUTF8CStringSize(string);
    result = g_malloc(size);
    JSStringGetUTF8CString(string, result, size);
    JSStringRelease(string);
    return result;
}

static JSValueRef
js_utf8(JSContextRef context, const char *text)
{
    JSStringRef string = JSStringCreateWithUTF8CString(text != NULL ? text : "");
    JSValueRef value = JSValueMakeString(context, string);
    JSStringRelease(string);
    return value;
}

static void
set_js_property(JSContextRef context, JSObjectRef object, const char *name, JSValueRef value)
{
    JSStringRef property = JSStringCreateWithUTF8CString(name);
    JSObjectSetProperty(context, object, property, value, kJSPropertyAttributeNone, NULL);
    JSStringRelease(property);
}

static char *
arg_text(JSContextRef context, size_t count, const JSValueRef arguments[], size_t index)
{
    if (index >= count) return g_strdup("");
    return js_copy_string(context, arguments[index]);
}

static char *
trimmed_arg(JSContextRef context, size_t count, const JSValueRef arguments[], size_t index)
{
    char *owned = arg_text(context, count, arguments, index);
    char *trimmed = g_strdup(g_strstrip(owned));
    g_free(owned);
    return trimmed;
}

static JSObjectRef
make_promise(WorkspaceClient *client, JSValueRef *exception, WorkspaceRequest **request_out)
{
    JSObjectRef resolve = NULL;
    JSObjectRef reject = NULL;
    JSObjectRef promise = JSObjectMakeDeferredPromise(client->context, &resolve, &reject, exception);
    WorkspaceRequest *req;

    if (promise == NULL || resolve == NULL || reject == NULL) return NULL;
    req = g_new0(WorkspaceRequest, 1);
    req->client = client;
    req->resolve = resolve;
    req->reject = reject;
    JSValueProtect(client->context, resolve);
    JSValueProtect(client->context, reject);
    *request_out = req;
    return promise;
}

static void
finish_request(WorkspaceRequest *req)
{
    if (req == NULL) return;
    if (req->resolve != NULL) JSValueUnprotect(req->client->context, req->resolve);
    if (req->reject != NULL) JSValueUnprotect(req->client->context, req->reject);
    g_free(req->project);
    g_free(req->directory);
    g_free(req);
}

static void
reject_with(WorkspaceRequest *req, const char *message)
{
    JSValueRef arg = js_utf8(req->client->context, message != NULL ? message : "Workspace is unavailable.");
    JSObjectCallAsFunction(req->client->context, req->reject, NULL, 1, &arg, NULL);
    finish_request(req);
}

static void
resolve_with(WorkspaceRequest *req, JSValueRef result)
{
    JSObjectCallAsFunction(req->client->context, req->resolve, NULL, 1, &result, NULL);
    finish_request(req);
}

static JSValueRef
promise_rejected(JSContextRef context, WorkspaceClient *client, const char *message, JSValueRef *exception)
{
    WorkspaceRequest *req = NULL;
    JSObjectRef promise = make_promise(client, exception, &req);
    if (promise == NULL) return JSValueMakeUndefined(context);
    reject_with(req, message);
    return promise;
}

static JSValueRef
promise_resolved(JSContextRef context, WorkspaceClient *client, JSValueRef result, JSValueRef *exception)
{
    WorkspaceRequest *req = NULL;
    JSObjectRef promise = make_promise(client, exception, &req);
    if (promise == NULL) return JSValueMakeUndefined(context);
    resolve_with(req, result);
    return promise;
}

static gboolean
prefix_dir(const char *root, const char *candidate)
{
    size_t length = strlen(root);
    if (strncmp(candidate, root, length) != 0) return FALSE;
    return candidate[length] == '\0' || candidate[length] == G_DIR_SEPARATOR;
}

static char *
confine(const char *root, const char *full, char **error)
{
    char *canon_root = g_canonicalize_filename(root, NULL);
    char *canon = g_canonicalize_filename(full, NULL);
    char *real_root = realpath(canon_root, NULL);
    const char *check_root = real_root != NULL ? real_root : canon_root;
    char *real_full = realpath(canon, NULL);
    char *result = NULL;

    if (real_full != NULL) {
        if (prefix_dir(check_root, real_full)) result = g_strdup(real_full);
    } else {
        char *cursor = g_strdup(canon);
        GPtrArray *tail = g_ptr_array_new_with_free_func(g_free);
        char *found = NULL;
        while (cursor != NULL) {
            found = realpath(cursor, NULL);
            if (found != NULL) break;
            char *base = g_path_get_basename(cursor);
            char *parent = g_path_get_dirname(cursor);
            g_ptr_array_insert(tail, 0, base);
            if (g_str_equal(parent, cursor)) {
                g_free(parent);
                g_free(cursor);
                cursor = NULL;
                break;
            }
            g_free(cursor);
            cursor = parent;
        }
        if (found != NULL && prefix_dir(check_root, found)) {
            char *built = g_strdup(found);
            guint index;
            for (index = 0; index < tail->len; index++) {
                char *next = g_build_filename(built, g_ptr_array_index(tail, index), NULL);
                g_free(built);
                built = next;
            }
            result = g_canonicalize_filename(built, NULL);
            g_free(built);
            if (!prefix_dir(check_root, result)) {
                g_free(result);
                result = NULL;
            }
        }
        g_free(cursor);
        g_ptr_array_free(tail, TRUE);
        free(found);
    }

    if (result == NULL && error != NULL && *error == NULL) {
        *error = g_strdup("Path escapes the workspace.");
    }
    g_free(canon_root);
    g_free(canon);
    free(real_root);
    free(real_full);
    return result;
}

static char *
find_apps_root(void)
{
    const char *env = g_getenv("MARINO_APPS");
    if (env != NULL && env[0] != '\0') {
        if (g_file_test(env, G_FILE_TEST_IS_DIR)) return g_canonicalize_filename(env, NULL);
        return NULL;
    }
    {
        const char *home = g_get_home_dir();
        char *fallback = g_build_filename(home, "code", "marino_apps", NULL);
        if (g_mkdir_with_parents(fallback, 0700) != 0) {
            g_free(fallback);
            return NULL;
        }
        return fallback;
    }
}

static gboolean
valid_project_name(const char *name)
{
    const char *cursor;
    if (name == NULL || !g_ascii_isalnum(name[0])) return FALSE;
    for (cursor = name + 1; *cursor != '\0'; cursor++) {
        if (!g_ascii_isalnum(*cursor) && *cursor != '_' && *cursor != '-' && *cursor != '.') return FALSE;
    }
    return TRUE;
}

static char *
find_framework_root(void)
{
    const char *env = g_getenv("MARINO_FRAMEWORK_HOME");
    char *starts[2];
    int start_index;
    if (env != NULL && env[0] != '\0') {
        char *script = g_build_filename(env, "bin", "marino", NULL);
        char *platform = g_build_filename(env, "platform", NULL);
        gboolean found = g_file_test(script, G_FILE_TEST_IS_REGULAR) &&
                         g_file_test(platform, G_FILE_TEST_IS_DIR);
        g_free(script);
        g_free(platform);
        if (found) return g_canonicalize_filename(env, NULL);
        return NULL;
    }
    starts[0] = NULL;
    {
        char *exe = g_file_read_link("/proc/self/exe", NULL);
        if (exe != NULL) {
            starts[0] = g_path_get_dirname(exe);
            g_free(exe);
        }
    }
    starts[1] = g_get_current_dir();
    for (start_index = 0; start_index < 2; start_index++) {
        char *dir = starts[start_index];
        int depth;
        starts[start_index] = NULL;
        for (depth = 0; depth < 10 && dir != NULL; depth++) {
            char *script = g_build_filename(dir, "bin", "marino", NULL);
            char *platform = g_build_filename(dir, "platform", NULL);
            gboolean found = g_file_test(script, G_FILE_TEST_IS_REGULAR) &&
                             g_file_test(platform, G_FILE_TEST_IS_DIR);
            g_free(script);
            g_free(platform);
            if (found) {
                g_free(starts[0]);
                g_free(starts[1]);
                return dir;
            }
            {
                char *parent = g_path_get_dirname(dir);
                if (g_str_equal(parent, dir)) {
                    g_free(parent);
                    g_free(dir);
                    dir = NULL;
                } else {
                    g_free(dir);
                    dir = parent;
                }
            }
        }
        g_free(dir);
    }
    return NULL;
}

static char *
require_project_name(const char *name, char **error)
{
    if (name == NULL || name[0] == '\0') {
        *error = g_strdup("A project name is required.");
        return NULL;
    }
    if (!valid_project_name(name)) {
        *error = g_strdup("Project name must be a single path segment.");
        return NULL;
    }
    return g_strdup(name);
}

static char *
copy_relative(const char *input, gboolean allow_empty, char **error)
{
    char *copy;
    char **parts;
    GPtrArray *kept;
    guint index;
    char *joined;

    if (input == NULL) input = "";
    while (*input == ' ' || *input == '\t') input++;
    if (input[0] == '\0') {
        if (allow_empty) return g_strdup("");
        *error = g_strdup("A file path is required.");
        return NULL;
    }
    if (g_path_is_absolute(input) || (g_ascii_isalpha(input[0]) && input[1] == ':')) {
        *error = g_strdup("Path escapes the workspace.");
        return NULL;
    }
    copy = g_strdup(input);
    for (index = 0; copy[index] != '\0'; index++) {
        if (copy[index] == '\\') copy[index] = '/';
    }
    parts = g_strsplit(copy, "/", -1);
    g_free(copy);
    kept = g_ptr_array_new_with_free_func(g_free);
    for (index = 0; parts[index] != NULL; index++) {
        if (parts[index][0] == '\0' || g_str_equal(parts[index], ".")) continue;
        if (g_str_equal(parts[index], "..")) {
            g_strfreev(parts);
            g_ptr_array_free(kept, TRUE);
            *error = g_strdup("Path escapes the workspace.");
            return NULL;
        }
        g_ptr_array_add(kept, g_strdup(parts[index]));
    }
    g_strfreev(parts);
    if (kept->len == 0) {
        g_ptr_array_free(kept, TRUE);
        if (allow_empty) return g_strdup("");
        *error = g_strdup("A file path is required.");
        return NULL;
    }
    g_ptr_array_add(kept, NULL);
    joined = g_strjoinv("/", (gchar **) kept->pdata);
    g_ptr_array_free(kept, TRUE);
    return joined;
}

static char *
project_dir(WorkspaceClient *client, const char *name, char **error)
{
    char *input = g_strdup(name != NULL ? name : "");
    char *dir;
    char *base;
    char *entry;
    char *full;
    g_strstrip(input);
    if (input[0] == '\0') {
        g_free(input);
        *error = g_strdup("A project path is required.");
        return NULL;
    }
    if (input[0] == '~' && input[1] == G_DIR_SEPARATOR) {
        char *expanded = g_build_filename(g_get_home_dir(), input + 2, NULL);
        g_free(input);
        input = expanded;
    }
    if (g_path_is_absolute(input) || strchr(input, G_DIR_SEPARATOR) != NULL) {
        full = g_canonicalize_filename(input, NULL);
    } else {
        char *checked = require_project_name(input, error);
        if (checked == NULL) {
            g_free(input);
            return NULL;
        }
        if (client->apps_root == NULL) {
            g_free(checked);
            g_free(input);
            *error = g_strdup("Workspace is unavailable.");
            return NULL;
        }
        dir = g_build_filename(client->apps_root, checked, NULL);
        full = confine(client->apps_root, dir, error);
        g_free(dir);
        g_free(checked);
        if (full == NULL) {
            g_free(input);
            return NULL;
        }
    }
    base = g_path_get_basename(full);
    entry = g_strdup_printf("%s.mfproj", base);
    dir = g_build_filename(full, entry, NULL);
    if (!valid_project_name(base) || !g_file_test(full, G_FILE_TEST_IS_DIR) ||
        !g_file_test(dir, G_FILE_TEST_IS_REGULAR)) {
        *error = g_strdup_printf("Unknown project '%s'.", input);
        g_free(full);
        full = NULL;
    }
    g_free(input);
    g_free(base);
    g_free(entry);
    g_free(dir);
    return full;
}

static char *
child_path(const char *root, const char *relative, gboolean allow_empty, char **error)
{
    char *rel = copy_relative(relative, allow_empty, error);
    char *built;
    char *full;
    if (rel == NULL) return NULL;
    if (rel[0] == '\0') {
        g_free(rel);
        return confine(root, root, error);
    }
    built = g_build_filename(root, rel, NULL);
    g_free(rel);
    full = confine(root, built, error);
    g_free(built);
    return full;
}

static gboolean
too_large(gsize size, gboolean binary, char **error)
{
    gsize cap = binary ? WORKSPACE_BINARY_MAX_BYTES : WORKSPACE_TEXT_MAX_BYTES;
    if (size > cap) {
        *error = g_strdup(binary ? "File is larger than 64 MB." : "File is larger than 8 MB.");
        return TRUE;
    }
    return FALSE;
}

static char *
starter_project(const char *name)
{
    return g_strdup_printf(
        "{\n"
        "  \"application\": {\n"
        "    \"id\": \"org.marino.%s\",\n"
        "    \"name\": \"%s\"\n"
        "  },\n"
        "  \"platforms\": [\n"
        "    \"linux\",\n"
        "    \"windows\",\n"
        "    \"android\",\n"
        "    \"web\"\n"
        "  ],\n"
        "  \"includes\": [\n"
        "    \"ui/%s/%s.ui\"\n"
        "  ]\n"
        "}\n",
        name, name, name, name);
}

static char *
starter_ui(const char *name)
{
    return g_strdup_printf(
        "{\n"
        "  \"ui\": {\n"
        "    \"window\": {\n"
        "      \"title\": \"%s\",\n"
        "      \"width\": 800,\n"
        "      \"height\": 600,\n"
        "      \"layout\": {\n"
        "        \"type\": \"vertical\",\n"
        "        \"spread\": false,\n"
        "        \"children\": [\n"
        "          {\n"
        "            \"id\": \"title\",\n"
        "            \"type\": \"label\",\n"
        "            \"text\": \"%s\"\n"
        "          }\n"
        "        ]\n"
        "      }\n"
        "    },\n"
        "    \"menus\": []\n"
        "  }\n"
        "}\n",
        name, name);
}

static char *
starter_readme(const char *name)
{
    return g_strdup_printf(
        "# %s\n"
        "\n"
        "%s is a Marino Framework application. The window is `ui/%s/%s.ui` "
        "and its behavior starts in `ui/%s/%s.js`.\n"
        "\n"
        "## Building\n"
        "\n"
        "This repository describes the application. It does not contain a native "
        "toolkit. [Marino Framework](https://github.com/Marinoland/marino-framework) "
        "reads `%s.mfproj` and builds the Linux, Windows, Android, and Web "
        "applications from these files. Clone that repository and set "
        "`MARINO_FRAMEWORK_HOME` to it.\n"
        "\n"
        "From the framework directory:\n"
        "\n"
        "```sh\n"
        "./bin/marino build \"$HOME/code/marino_apps/%s\" linux\n"
        "./bin/marino run \"$HOME/code/marino_apps/%s\" linux\n"
        "```\n"
        "\n"
        "Use `windows`, `android`, or `web` in place of `linux`. On Windows, run "
        "`bin\\marino.bat build` and `bin\\marino.bat run` the same way.\n",
        name, name, name, name, name, name, name, name, name);
}

static JSObjectRef
status_object(JSContextRef context, const char *path)
{
    JSObjectRef obj = JSObjectMake(context, NULL, NULL);
    set_js_property(context, obj, "ok", JSValueMakeBoolean(context, TRUE));
    set_js_property(context, obj, "path", js_utf8(context, path != NULL ? path : ""));
    return obj;
}

static JSObjectRef
entry_object(JSContextRef context, const char *name, gboolean directory, goffset size)
{
    JSObjectRef obj = JSObjectMake(context, NULL, NULL);
    set_js_property(context, obj, "name", js_utf8(context, name));
    set_js_property(context, obj, "directory", JSValueMakeBoolean(context, directory));
    set_js_property(context, obj, "size", JSValueMakeNumber(context, (double) size));
    return obj;
}

static gint
compare_listed(gconstpointer left, gconstpointer right)
{
    const Listed *a = *(Listed * const *) left;
    const Listed *b = *(Listed * const *) right;
    if (a->directory != b->directory) return a->directory ? -1 : 1;
    return g_strcmp0(a->name, b->name);
}

static gint
compare_strings(gconstpointer left, gconstpointer right)
{
    return g_strcmp0(*(char * const *) left, *(char * const *) right);
}

static const char *
file_extension(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (dot == NULL || dot == name || dot[1] == '\0') return "";
    return dot + 1;
}

static gboolean
allowed_import(const char *extension)
{
    return g_ascii_strcasecmp(extension, "png") == 0 ||
           g_ascii_strcasecmp(extension, "jpg") == 0 ||
           g_ascii_strcasecmp(extension, "jpeg") == 0 ||
           g_ascii_strcasecmp(extension, "gif") == 0 ||
           g_ascii_strcasecmp(extension, "wav") == 0 ||
           g_ascii_strcasecmp(extension, "js") == 0 ||
           g_ascii_strcasecmp(extension, "json") == 0 ||
           g_ascii_strcasecmp(extension, "mfproj") == 0 ||
           g_ascii_strcasecmp(extension, "ui") == 0 ||
           g_ascii_strcasecmp(extension, "scene") == 0 ||
           g_ascii_strcasecmp(extension, "component") == 0;
}

static gboolean
decode_base64(const char *text, guint8 **data_out, gsize *length_out, char **error)
{
    GString *clean;
    const char *cursor;
    guint8 *data;
    gsize length = 0;

    clean = g_string_new(NULL);
    for (cursor = text != NULL ? text : ""; *cursor != '\0'; cursor++) {
        if (g_ascii_isspace(*cursor)) continue;
        if (!g_ascii_isalnum(*cursor) && *cursor != '+' && *cursor != '/' && *cursor != '=') {
            g_string_free(clean, TRUE);
            *error = g_strdup("The file data is not valid base64.");
            return FALSE;
        }
        g_string_append_c(clean, *cursor);
    }
    if (clean->len % 4 == 1) {
        g_string_free(clean, TRUE);
        *error = g_strdup("The file data is not valid base64.");
        return FALSE;
    }
    data = g_base64_decode(clean->str, &length);
    g_string_free(clean, TRUE);
    if (data == NULL) {
        *error = g_strdup("The file data is not valid base64.");
        return FALSE;
    }
    if (too_large(length, TRUE, error)) {
        g_free(data);
        return FALSE;
    }
    *data_out = data;
    *length_out = length;
    return TRUE;
}

static JSValueRef
capability_rejected(JSContextRef context, JSObjectRef this_object, const char *message, JSValueRef *exception)
{
    WorkspaceClient *client = JSObjectGetPrivate(this_object);
    return promise_rejected(context, client, message, exception);
}

#if MARINO_CAP_WORKSPACE_CORE
static JSValueRef
workspace_projects(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                   size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    WorkspaceClient *client = JSObjectGetPrivate(this_object);
    GDir *dir;
    GPtrArray *names;
    const char *name;
    JSObjectRef array;
    guint index;
    (void) function;
    (void) argument_count;
    (void) arguments;

    if (client->apps_root == NULL) {
        return promise_rejected(context, client, "Workspace is unavailable.", exception);
    }
    dir = g_dir_open(client->apps_root, 0, NULL);
    if (dir == NULL) return promise_rejected(context, client, "Workspace is unavailable.", exception);
    names = g_ptr_array_new_with_free_func(g_free);
    while ((name = g_dir_read_name(dir)) != NULL) {
        char *entry;
        if (!valid_project_name(name)) continue;
        entry = g_build_filename(client->apps_root, name, NULL);
        {
            char *marker = g_strdup_printf("%s.mfproj", name);
            char *marker_path = g_build_filename(entry, marker, NULL);
            if (g_file_test(entry, G_FILE_TEST_IS_DIR) && g_file_test(marker_path, G_FILE_TEST_IS_REGULAR)) {
                g_ptr_array_add(names, g_canonicalize_filename(entry, NULL));
            }
            g_free(marker);
            g_free(marker_path);
        }
        g_free(entry);
    }
    g_dir_close(dir);
    g_ptr_array_sort(names, compare_strings);
    array = JSObjectMakeArray(context, 0, NULL, NULL);
    for (index = 0; index < names->len; index++) {
        JSObjectSetPropertyAtIndex(context, array, index, js_utf8(context, g_ptr_array_index(names, index)), NULL);
    }
    g_ptr_array_free(names, TRUE);
    return promise_resolved(context, client, array, exception);
}

static JSValueRef
workspace_list(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
               size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    WorkspaceClient *client = JSObjectGetPrivate(this_object);
    gboolean hidden = FALSE;
    char *project;
    char *directory;
    char *error = NULL;
    if (argument_count >= 3 && !JSValueIsUndefined(context, arguments[2])) {
        if (!JSValueIsBoolean(context, arguments[2])) {
            return promise_rejected(context, client, "list hidden must be a boolean.", exception);
        }
        hidden = JSValueToBoolean(context, arguments[2]);
    }
    project = arg_text(context, argument_count, arguments, 0);
    directory = arg_text(context, argument_count, arguments, 1);
    char *root;
    char *full;
    GDir *dir;
    GPtrArray *entries;
    const char *name;
    JSObjectRef array;
    guint index;
    (void) function;

    root = project_dir(client, project, &error);
    g_free(project);
    if (root == NULL) {
        g_free(directory);
        JSValueRef promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    full = child_path(root, directory, TRUE, &error);
    g_free(directory);
    g_free(root);
    if (full == NULL) {
        JSValueRef promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    if (!g_file_test(full, G_FILE_TEST_IS_DIR)) {
        g_free(full);
        return promise_rejected(context, client, "File not found.", exception);
    }
    dir = g_dir_open(full, 0, NULL);
    if (dir == NULL) {
        g_free(full);
        return promise_rejected(context, client, "File not found.", exception);
    }
    entries = g_ptr_array_new();
    while ((name = g_dir_read_name(dir)) != NULL) {
        Listed *item;
        char *child;
        GStatBuf st;
        if (g_strcmp0(name, ".") == 0 || g_strcmp0(name, "..") == 0) continue;
        if (!hidden && name[0] == '.') continue;
        child = g_build_filename(full, name, NULL);
        if (g_stat(child, &st) != 0) {
            g_free(child);
            continue;
        }
        item = g_new0(Listed, 1);
        item->name = g_strdup(name);
        if (S_ISDIR(st.st_mode)) {
            item->directory = TRUE;
            item->size = 0;
            g_ptr_array_add(entries, item);
        } else if (S_ISREG(st.st_mode)) {
            item->directory = FALSE;
            item->size = (goffset) st.st_size;
            g_ptr_array_add(entries, item);
        } else {
            g_free(item->name);
            g_free(item);
        }
        g_free(child);
    }
    g_dir_close(dir);
    g_free(full);
    g_ptr_array_sort(entries, compare_listed);
    array = JSObjectMakeArray(context, 0, NULL, NULL);
    for (index = 0; index < entries->len; index++) {
        Listed *item = g_ptr_array_index(entries, index);
        JSObjectSetPropertyAtIndex(context, array, index,
            entry_object(context, item->name, item->directory, item->size), NULL);
        g_free(item->name);
        g_free(item);
    }
    g_ptr_array_free(entries, TRUE);
    return promise_resolved(context, client, array, exception);
}

static JSValueRef
workspace_read(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
               size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    WorkspaceClient *client = JSObjectGetPrivate(this_object);
    char *project = arg_text(context, argument_count, arguments, 0);
    char *file_path = arg_text(context, argument_count, arguments, 1);
    char *error = NULL;
    char *root;
    char *full;
    char *contents = NULL;
    gsize length = 0;
    char *valid;
    JSValueRef promise;
    (void) function;

    root = project_dir(client, project, &error);
    g_free(project);
    if (root == NULL) {
        g_free(file_path);
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    full = child_path(root, file_path, FALSE, &error);
    g_free(file_path);
    g_free(root);
    if (full == NULL) {
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    if (g_file_test(full, G_FILE_TEST_IS_DIR) || !g_file_get_contents(full, &contents, &length, NULL)) {
        g_free(full);
        g_free(contents);
        return promise_rejected(context, client, "File not found.", exception);
    }
    g_free(full);
    if (too_large(length, FALSE, &error)) {
        g_free(contents);
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    valid = g_utf8_make_valid(contents, (gssize) length);
    g_free(contents);
    promise = promise_resolved(context, client, js_utf8(context, valid), exception);
    g_free(valid);
    return promise;
}

static JSValueRef
workspace_read_bytes(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                     size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    WorkspaceClient *client = JSObjectGetPrivate(this_object);
    char *project = arg_text(context, argument_count, arguments, 0);
    char *file_path = arg_text(context, argument_count, arguments, 1);
    char *error = NULL;
    char *root;
    char *full;
    char *contents = NULL;
    gsize length = 0;
    char *encoded;
    JSValueRef promise;
    (void) function;

    root = project_dir(client, project, &error);
    g_free(project);
    if (root == NULL) {
        g_free(file_path);
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    full = child_path(root, file_path, FALSE, &error);
    g_free(file_path);
    g_free(root);
    if (full == NULL) {
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    if (g_file_test(full, G_FILE_TEST_IS_DIR) || !g_file_get_contents(full, &contents, &length, NULL)) {
        g_free(full);
        g_free(contents);
        return promise_rejected(context, client, "File not found.", exception);
    }
    g_free(full);
    if (too_large(length, TRUE, &error)) {
        g_free(contents);
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    encoded = g_base64_encode((const guint8 *) contents, length);
    g_free(contents);
    promise = promise_resolved(context, client, js_utf8(context, encoded), exception);
    g_free(encoded);
    return promise;
}

static char *
prepare_write(WorkspaceClient *client, const char *project, const char *file_path, char **relative, char **error)
{
    char *root = project_dir(client, project, error);
    char *rel;
    char *full;
    char *parent;
    if (root == NULL) return NULL;
    rel = copy_relative(file_path, FALSE, error);
    if (rel == NULL) {
        g_free(root);
        return NULL;
    }
    full = child_path(root, rel, FALSE, error);
    g_free(root);
    if (full == NULL) {
        g_free(rel);
        return NULL;
    }
    if (g_file_test(full, G_FILE_TEST_IS_DIR)) {
        g_free(full);
        g_free(rel);
        *error = g_strdup("That path is a directory.");
        return NULL;
    }
    parent = g_path_get_dirname(full);
    if (g_mkdir_with_parents(parent, 0700) != 0) {
        g_free(parent);
        g_free(full);
        g_free(rel);
        *error = g_strdup("Workspace is unavailable.");
        return NULL;
    }
    g_free(parent);
    *relative = rel;
    return full;
}

static JSValueRef
workspace_write(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    WorkspaceClient *client = JSObjectGetPrivate(this_object);
    char *project = arg_text(context, argument_count, arguments, 0);
    char *file_path = arg_text(context, argument_count, arguments, 1);
    char *text = arg_text(context, argument_count, arguments, 2);
    char *error = NULL;
    char *relative = NULL;
    char *full;
    JSValueRef promise;
    (void) function;

    if (too_large(strlen(text), FALSE, &error)) {
        g_free(project);
        g_free(file_path);
        g_free(text);
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    full = prepare_write(client, project, file_path, &relative, &error);
    g_free(project);
    g_free(file_path);
    if (full == NULL) {
        g_free(text);
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    if (!g_file_set_contents(full, text, (gssize) strlen(text), NULL)) {
        g_free(full);
        g_free(relative);
        g_free(text);
        return promise_rejected(context, client, "Workspace is unavailable.", exception);
    }
    g_free(full);
    g_free(text);
    promise = promise_resolved(context, client, status_object(context, relative), exception);
    g_free(relative);
    return promise;
}

static JSValueRef
workspace_write_bytes(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                      size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    WorkspaceClient *client = JSObjectGetPrivate(this_object);
    char *project = arg_text(context, argument_count, arguments, 0);
    char *file_path = arg_text(context, argument_count, arguments, 1);
    char *data = arg_text(context, argument_count, arguments, 2);
    char *error = NULL;
    char *relative = NULL;
    char *full;
    guint8 *bytes = NULL;
    gsize length = 0;
    JSValueRef promise;
    (void) function;

    if (!decode_base64(data, &bytes, &length, &error)) {
        g_free(project);
        g_free(file_path);
        g_free(data);
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    g_free(data);
    full = prepare_write(client, project, file_path, &relative, &error);
    g_free(project);
    g_free(file_path);
    if (full == NULL) {
        g_free(bytes);
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    if (!g_file_set_contents(full, (const char *) bytes, (gssize) length, NULL)) {
        g_free(full);
        g_free(relative);
        g_free(bytes);
        return promise_rejected(context, client, "Workspace is unavailable.", exception);
    }
    g_free(full);
    g_free(bytes);
    promise = promise_resolved(context, client, status_object(context, relative), exception);
    g_free(relative);
    return promise;
}

static JSValueRef
workspace_mkdir(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    WorkspaceClient *client = JSObjectGetPrivate(this_object);
    char *project = arg_text(context, argument_count, arguments, 0);
    char *file_path = arg_text(context, argument_count, arguments, 1);
    char *error = NULL;
    char *root;
    char *rel;
    char *full;
    JSValueRef promise;
    (void) function;

    root = project_dir(client, project, &error);
    g_free(project);
    if (root == NULL) {
        g_free(file_path);
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    rel = copy_relative(file_path, FALSE, &error);
    g_free(file_path);
    if (rel == NULL) {
        g_free(root);
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    full = child_path(root, rel, FALSE, &error);
    g_free(root);
    if (full == NULL) {
        g_free(rel);
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    if (g_file_test(full, G_FILE_TEST_EXISTS)) {
        g_free(full);
        g_free(rel);
        return promise_rejected(context, client, "That file already exists.", exception);
    }
    if (g_mkdir_with_parents(full, 0700) != 0) {
        g_free(full);
        g_free(rel);
        return promise_rejected(context, client, "Workspace is unavailable.", exception);
    }
    g_free(full);
    promise = promise_resolved(context, client, status_object(context, rel), exception);
    g_free(rel);
    return promise;
}

static JSValueRef
workspace_remove(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                 size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    WorkspaceClient *client = JSObjectGetPrivate(this_object);
    char *project = arg_text(context, argument_count, arguments, 0);
    char *file_path = arg_text(context, argument_count, arguments, 1);
    char *error = NULL;
    char *root;
    char *full;
    GStatBuf st;
    JSObjectRef obj;
    (void) function;

    root = project_dir(client, project, &error);
    g_free(project);
    if (root == NULL) {
        g_free(file_path);
        JSValueRef promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    full = child_path(root, file_path, FALSE, &error);
    g_free(file_path);
    g_free(root);
    if (full == NULL) {
        JSValueRef promise = promise_rejected(context, client, error, exception);
        g_free(error);
        return promise;
    }
    if (g_lstat(full, &st) != 0) {
        g_free(full);
        return promise_rejected(context, client, "File not found.", exception);
    }
    if (S_ISDIR(st.st_mode)) {
        GDir *dir = g_dir_open(full, 0, NULL);
        const char *name = NULL;
        gboolean empty = TRUE;
        if (dir == NULL) {
            g_free(full);
            return promise_rejected(context, client, "File not found.", exception);
        }
        while ((name = g_dir_read_name(dir)) != NULL) {
            empty = FALSE;
            break;
        }
        g_dir_close(dir);
        if (!empty || g_rmdir(full) != 0) {
            g_free(full);
            return promise_rejected(context, client,
                empty ? "Workspace is unavailable." : "Directory is not empty.", exception);
        }
    } else if (g_unlink(full) != 0) {
        g_free(full);
        return promise_rejected(context, client, "Workspace is unavailable.", exception);
    }
    g_free(full);
    obj = JSObjectMake(context, NULL, NULL);
    set_js_property(context, obj, "ok", JSValueMakeBoolean(context, TRUE));
    return promise_resolved(context, client, obj, exception);
}

static gboolean
path_inside(const char *parent, const char *child)
{
    gsize length = strlen(parent);
    if (strncmp(child, parent, length) != 0) return FALSE;
    return child[length] == '\0' || child[length] == G_DIR_SEPARATOR;
}

static JSValueRef
workspace_rename(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                 size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    WorkspaceClient *client = JSObjectGetPrivate(this_object);
    char *project = arg_text(context, argument_count, arguments, 0);
    char *from_path = arg_text(context, argument_count, arguments, 1);
    char *to_path = arg_text(context, argument_count, arguments, 2);
    char *error = NULL;
    char *root = NULL;
    char *from_rel = NULL;
    char *to_rel = NULL;
    char *from_full = NULL;
    char *to_full = NULL;
    char *parent = NULL;
    JSValueRef promise = NULL;
    (void) function;

    root = project_dir(client, project, &error);
    if (root == NULL) {
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        goto done;
    }
    from_rel = copy_relative(from_path, FALSE, &error);
    if (from_rel == NULL) {
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        goto done;
    }
    to_rel = copy_relative(to_path, FALSE, &error);
    if (to_rel == NULL) {
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        goto done;
    }
    from_full = child_path(root, from_rel, FALSE, &error);
    if (from_full == NULL) {
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        goto done;
    }
    to_full = child_path(root, to_rel, FALSE, &error);
    if (to_full == NULL) {
        promise = promise_rejected(context, client, error, exception);
        g_free(error);
        goto done;
    }
    if (g_strcmp0(from_rel, to_rel) == 0) {
        promise = promise_resolved(context, client, status_object(context, to_rel), exception);
        goto done;
    }
    if (!g_file_test(from_full, G_FILE_TEST_EXISTS)) {
        promise = promise_rejected(context, client, "File not found.", exception);
        goto done;
    }
    if (g_file_test(to_full, G_FILE_TEST_EXISTS)) {
        promise = promise_rejected(context, client, "That file already exists.", exception);
        goto done;
    }
    if (path_inside(from_full, to_full)) {
        promise = promise_rejected(context, client, "The new path is inside the old path.", exception);
        goto done;
    }
    parent = g_path_get_dirname(to_full);
    if (g_mkdir_with_parents(parent, 0700) != 0 || g_rename(from_full, to_full) != 0) {
        promise = promise_rejected(context, client, "Workspace is unavailable.", exception);
        goto done;
    }
    promise = promise_resolved(context, client, status_object(context, to_rel), exception);

done:
    g_free(project);
    g_free(from_path);
    g_free(to_path);
    g_free(root);
    g_free(from_rel);
    g_free(to_rel);
    g_free(from_full);
    g_free(to_full);
    g_free(parent);
    if (promise == NULL) {
        promise = promise_rejected(context, client, "Workspace is unavailable.", exception);
    }
    return promise;
}

static JSValueRef
workspace_create(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                 size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    WorkspaceClient *client = JSObjectGetPrivate(this_object);
    char *name = arg_text(context, argument_count, arguments, 0);
    char *error = NULL;
    char *root;
    char *json_name;
    char *script_name;
    char *json_text;
    char *stored;
    (void) function;

    {
        char *checked = require_project_name(name, &error);
        if (checked == NULL) {
            g_free(name);
            JSValueRef promise = promise_rejected(context, client, error, exception);
            g_free(error);
            return promise;
        }
        if (client->apps_root == NULL) {
            g_free(checked);
            g_free(name);
            return promise_rejected(context, client, "Workspace is unavailable.", exception);
        }
        root = g_build_filename(client->apps_root, checked, NULL);
        g_free(name);
        name = checked;
    }
    if (g_file_test(root, G_FILE_TEST_EXISTS)) {
        g_free(root);
        g_free(name);
        return promise_rejected(context, client, "Project already exists.", exception);
    }
    if (g_mkdir_with_parents(root, 0700) != 0) {
        g_free(root);
        g_free(name);
        return promise_rejected(context, client, "Workspace is unavailable.", exception);
    }
    {
        char *ui_dir = g_build_filename(root, "ui", name, NULL);
        char *asset_dir = g_build_filename(root, "assets", NULL);
        gboolean made = g_mkdir_with_parents(ui_dir, 0700) == 0 &&
                        g_mkdir_with_parents(asset_dir, 0700) == 0;
        g_free(ui_dir);
        g_free(asset_dir);
        if (!made) {
            g_free(root);
            g_free(name);
            return promise_rejected(context, client, "Workspace is unavailable.", exception);
        }
    }
    json_name = g_strdup_printf("%s.mfproj", name);
    script_name = g_strdup_printf("%s.js", name);
    json_text = starter_project(name);
    {
        char *ui_file = g_strdup_printf("%s.ui", name);
        char *json_path = g_build_filename(root, json_name, NULL);
        char *ui_path = g_build_filename(root, "ui", name, ui_file, NULL);
        char *ui_text = starter_ui(name);
        char *script_path = g_build_filename(root, "ui", name, script_name, NULL);
        char *readme_path = g_build_filename(root, "README.md", NULL);
        char *readme_text = starter_readme(name);
        gboolean wrote = g_file_set_contents(json_path, json_text, -1, NULL) &&
                         g_file_set_contents(ui_path, ui_text, -1, NULL) &&
                         g_file_set_contents(script_path, starter_script, -1, NULL) &&
                         g_file_set_contents(readme_path, readme_text, -1, NULL);
        g_free(json_path);
        g_free(ui_file);
        g_free(ui_path);
        g_free(ui_text);
        g_free(script_path);
        g_free(readme_path);
        g_free(readme_text);
        g_free(json_text);
        stored = g_strdup(root);
        g_free(root);
        if (!wrote) {
            g_free(stored);
            g_free(json_name);
            g_free(script_name);
            g_free(name);
            return promise_rejected(context, client, "Workspace is unavailable.", exception);
        }
    }
    g_free(json_name);
    g_free(script_name);
    g_free(name);
    {
        JSValueRef promise = promise_resolved(context, client, status_object(context, stored), exception);
        g_free(stored);
        return promise;
    }
}

#else
#define WORKSPACE_STUB(name, message) \
static JSValueRef \
name(JSContextRef context, JSObjectRef function, JSObjectRef this_object, \
     size_t argument_count, const JSValueRef arguments[], JSValueRef *exception) \
{ \
    (void) function; \
    (void) argument_count; \
    (void) arguments; \
    return capability_rejected(context, this_object, message, exception); \
}
WORKSPACE_STUB(workspace_projects, "Workspace documents are not in this build.")
WORKSPACE_STUB(workspace_list, "Workspace documents are not in this build.")
WORKSPACE_STUB(workspace_read, "Workspace documents are not in this build.")
WORKSPACE_STUB(workspace_read_bytes, "Workspace documents are not in this build.")
WORKSPACE_STUB(workspace_write, "Workspace documents are not in this build.")
WORKSPACE_STUB(workspace_write_bytes, "Workspace documents are not in this build.")
WORKSPACE_STUB(workspace_mkdir, "Workspace documents are not in this build.")
WORKSPACE_STUB(workspace_remove, "Workspace documents are not in this build.")
WORKSPACE_STUB(workspace_rename, "Workspace documents are not in this build.")
WORKSPACE_STUB(workspace_create, "Workspace documents are not in this build.")
#undef WORKSPACE_STUB
#endif

#if MARINO_CAP_WORKSPACE_EDITOR
static void
on_import_finish(GObject *source_object, GAsyncResult *result, gpointer user_data)
{
    WorkspaceRequest *req = user_data;
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source_object);
    GError *gio_error = NULL;
    GFile *file = gtk_file_dialog_open_finish(dialog, result, &gio_error);
    char *error = NULL;
    char *root;
    char *folder;
    char *basename;
    char *contents = NULL;
    gsize length = 0;
    char *dest = NULL;
    char *stored;
    JSObjectRef obj;

    if (file == NULL) {
        if (gio_error != NULL && g_error_matches(gio_error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED)) {
            g_clear_error(&gio_error);
            obj = JSObjectMake(req->client->context, NULL, NULL);
            set_js_property(req->client->context, obj, "ok", JSValueMakeBoolean(req->client->context, FALSE));
            set_js_property(req->client->context, obj, "canceled", JSValueMakeBoolean(req->client->context, TRUE));
            resolve_with(req, obj);
            return;
        }
        error = gio_error != NULL ? g_strdup(gio_error->message) : g_strdup("Workspace is unavailable.");
        g_clear_error(&gio_error);
        reject_with(req, error);
        g_free(error);
        return;
    }
    if (!g_file_load_contents(file, NULL, &contents, &length, NULL, &gio_error)) {
        error = gio_error != NULL ? g_strdup(gio_error->message) : g_strdup("File not found.");
        g_clear_error(&gio_error);
        g_object_unref(file);
        reject_with(req, error);
        g_free(error);
        return;
    }
    basename = g_file_get_basename(file);
    g_object_unref(file);
    if (basename == NULL || basename[0] == '\0' || basename[0] == '.' || strchr(basename, '/') != NULL) {
        g_free(contents);
        g_free(basename);
        reject_with(req, "Path escapes the workspace.");
        return;
    }
    if (!allowed_import(file_extension(basename))) {
        g_free(contents);
        g_free(basename);
        reject_with(req, "That file type cannot be imported.");
        return;
    }
    if (too_large(length, TRUE, &error)) {
        g_free(contents);
        g_free(basename);
        reject_with(req, error);
        g_free(error);
        return;
    }
    root = project_dir(req->client, req->project, &error);
    if (root == NULL) {
        g_free(contents);
        g_free(basename);
        reject_with(req, error);
        g_free(error);
        return;
    }
    folder = child_path(root, req->directory != NULL ? req->directory : "", TRUE, &error);
    if (folder == NULL) {
        g_free(root);
        g_free(contents);
        g_free(basename);
        reject_with(req, error);
        g_free(error);
        return;
    }
    if (g_mkdir_with_parents(folder, 0700) != 0 || !g_file_test(folder, G_FILE_TEST_IS_DIR)) {
        g_free(root);
        g_free(folder);
        g_free(contents);
        g_free(basename);
        reject_with(req, "File not found.");
        return;
    }
    dest = g_build_filename(folder, basename, NULL);
    {
        char *confined = confine(root, dest, &error);
        g_free(dest);
        dest = confined;
    }
    g_free(root);
    g_free(folder);
    if (dest == NULL) {
        g_free(contents);
        g_free(basename);
        reject_with(req, error);
        g_free(error);
        return;
    }
    if (g_file_test(dest, G_FILE_TEST_EXISTS)) {
        g_free(dest);
        g_free(contents);
        g_free(basename);
        reject_with(req, "Asset already exists.");
        return;
    }
    if (!g_file_set_contents(dest, contents, (gssize) length, NULL)) {
        g_free(dest);
        g_free(contents);
        g_free(basename);
        reject_with(req, "Workspace is unavailable.");
        return;
    }
    g_free(dest);
    g_free(contents);
    if (req->directory != NULL && req->directory[0] != '\0') {
        stored = g_strdup_printf("%s/%s", req->directory, basename);
    } else {
        stored = g_strdup(basename);
    }
    g_free(basename);
    obj = JSObjectMake(req->client->context, NULL, NULL);
    set_js_property(req->client->context, obj, "ok", JSValueMakeBoolean(req->client->context, TRUE));
    set_js_property(req->client->context, obj, "canceled", JSValueMakeBoolean(req->client->context, FALSE));
    set_js_property(req->client->context, obj, "name", js_utf8(req->client->context, strrchr(stored, '/') != NULL ? strrchr(stored, '/') + 1 : stored));
    set_js_property(req->client->context, obj, "path", js_utf8(req->client->context, stored));
    g_free(stored);
    resolve_with(req, obj);
}

static JSValueRef
workspace_import(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                 size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    WorkspaceClient *client = JSObjectGetPrivate(this_object);
    WorkspaceRequest *req = NULL;
    JSObjectRef promise;
    GtkFileDialog *dialog;
    GtkFileFilter *filter;
    GListStore *store;
    char *project;
    char *directory;
    char *error = NULL;
    char *checked;
    (void) function;

    promise = make_promise(client, exception, &req);
    if (promise == NULL) return JSValueMakeUndefined(context);
    project = arg_text(context, argument_count, arguments, 0);
    directory = arg_text(context, argument_count, arguments, 1);
    checked = project_dir(client, project, &error);
    if (checked == NULL) {
        g_free(project);
        g_free(directory);
        reject_with(req, error);
        g_free(error);
        return promise;
    }
    g_free(checked);
    {
        char *rel = copy_relative(directory, TRUE, &error);
        if (rel == NULL) {
            g_free(project);
            g_free(directory);
            reject_with(req, error);
            g_free(error);
            return promise;
        }
        g_free(directory);
        req->directory = rel;
    }
    req->project = project;

    dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Import asset");
    filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "Assets");
    gtk_file_filter_add_suffix(filter, "png");
    gtk_file_filter_add_suffix(filter, "jpg");
    gtk_file_filter_add_suffix(filter, "jpeg");
    gtk_file_filter_add_suffix(filter, "gif");
    gtk_file_filter_add_suffix(filter, "wav");
    gtk_file_filter_add_suffix(filter, "js");
    gtk_file_filter_add_suffix(filter, "json");
    gtk_file_filter_add_suffix(filter, "mfproj");
    gtk_file_filter_add_suffix(filter, "ui");
    gtk_file_filter_add_suffix(filter, "scene");
    gtk_file_filter_add_suffix(filter, "component");
    store = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(store, filter);
    g_object_unref(filter);
    gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(store));
    g_object_unref(store);
    gtk_file_dialog_open(dialog, client->window, NULL, on_import_finish, req);
    g_object_unref(dialog);
    return promise;
}

#else
static JSValueRef
workspace_import(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                 size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    (void) argument_count;
    (void) arguments;
    return capability_rejected(context, this_object, "Workspace editor is not in this build.", exception);
}
#endif

#if MARINO_CAP_WORKSPACE_TRANSPORT
struct _BuildJob {
    WorkspaceClient *client;
    WorkspaceRequest *req;
    JSContextRef context;
    JSObjectRef on_output;
    char *platform;
    char *repo;
    char *build_output;
    GString *live;
    gboolean abandoned;
    gboolean then_run;
    gboolean is_run;
    gboolean is_stop;
    gboolean is_preview;
    gboolean stdout_done;
    gboolean stderr_done;
    gboolean exited;
    gboolean exit_ok;
    gboolean settled;
};

typedef struct {
    BuildJob *job;
    GInputStream *stream;
    gboolean is_stderr;
    char buffer[4096];
} PipeReader;

static gboolean build_running = FALSE;

static char *
tail_dup(const char *text, gsize limit)
{
    gsize length;
    if (text == NULL) return g_strdup("");
    length = strlen(text);
    if (length <= limit) return g_strdup(text);
    return g_strdup(text + (length - limit));
}

static char *
command_failure_message(const char *label, const char *output)
{
    char *owned = g_strdup(output != NULL ? output : "");
    char *trimmed = g_strstrip(owned);
    char *tail;
    char *message;
    if (trimmed[0] == '\0') {
        g_free(owned);
        return g_strdup(label);
    }
    tail = tail_dup(trimmed, 1500);
    message = g_strdup_printf("%s\n%s", label, tail);
    g_free(tail);
    g_free(owned);
    return message;
}



static gboolean regular_script(const char *repo, const char *name);
static GSubprocess *spawn_repo_script(const char *repo, const char *action, const char *platform,
                                      const char *project, const char *flag, GError **error);
static void start_command_io(BuildJob *job, GSubprocess *process);
static gboolean continue_with_run(BuildJob *job, const char *build_log);
static void maybe_finish(BuildJob *job);

static gboolean
regular_script(const char *repo, const char *name)
{
    char *script = g_build_filename(repo, name, NULL);
    gboolean found = g_file_test(script, G_FILE_TEST_IS_REGULAR);
    g_free(script);
    return found;
}

static GSubprocess *
spawn_repo_script(const char *repo, const char *action, const char *platform,
                  const char *project, const char *flag, GError **error)
{
    char *script;
    GSubprocessLauncher *launcher;
    GSubprocess *process;
    const char *home;
    char *dotnet = NULL;

    script = g_build_filename(repo, "bin", "marino", NULL);
    launcher = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE);
    g_subprocess_launcher_set_cwd(launcher, repo);
    home = g_get_home_dir();
    if (home != NULL) {
        dotnet = g_build_filename(home, ".dotnet", NULL);
        if (g_file_test(dotnet, G_FILE_TEST_IS_DIR)) {
            const char *path = g_getenv("PATH");
            char *next = g_strdup_printf("%s%c%s", dotnet, G_SEARCHPATH_SEPARATOR,
                                         path != NULL ? path : "");
            g_subprocess_launcher_setenv(launcher, "PATH", next, TRUE);
            g_free(next);
        }
        g_free(dotnet);
    }
    process = g_subprocess_launcher_spawn(launcher, error, script, action, platform, project, flag, NULL);
    g_object_unref(launcher);
    g_free(script);
    return process;
}

static void
release_job_process(BuildJob *job)
{
    if (job->client == NULL || job->client->build_process == NULL) return;
    g_object_unref(job->client->build_process);
    job->client->build_process = NULL;
}

static void
free_build_job(BuildJob *job)
{
    if (job == NULL) return;
    if (job->on_output != NULL && job->context != NULL) {
        JSValueUnprotect(job->context, job->on_output);
        job->on_output = NULL;
    }
    g_free(job->platform);
    g_free(job->repo);
    g_free(job->build_output);
    if (job->live != NULL) g_string_free(job->live, TRUE);
    g_free(job);
}

static void
detach_job(BuildJob *job)
{
    release_job_process(job);
    if (job->client != NULL) {
        if (job->client->build_job == job) job->client->build_job = NULL;
        job->client = NULL;
    }
}

/* Build succeeded and this job should launch. Keep the lock and the promise. */
static gboolean
continue_with_run(BuildJob *job, const char *build_log)
{
    GError *spawn_error = NULL;
    GSubprocess *process;
    char *stored;

    if (job->client == NULL || job->req == NULL || job->repo == NULL) return FALSE;
    stored = tail_dup(build_log, 8000);
    g_free(job->build_output);
    job->build_output = stored;
    job->is_run = TRUE;
    process = spawn_repo_script(job->repo, "run", job->platform, job->req->project,
                                "--detach", &spawn_error);
    if (process == NULL) {
        if (spawn_error != NULL) g_error_free(spawn_error);
        return FALSE;
    }
    job->client->build_process = g_object_ref(process);
    start_command_io(job, process);
    g_object_unref(process);
    return TRUE;
}

static char *
merged_output(const char *build_output, const char *run_output)
{
    const char *second = run_output != NULL ? run_output : "";
    if (build_output == NULL || build_output[0] == '\0') return g_strdup(second);
    if (second[0] == '\0') return g_strdup(build_output);
    if (build_output[strlen(build_output) - 1] == '\n') {
        return g_strconcat(build_output, second, NULL);
    }
    return g_strdup_printf("%s\n%s", build_output, second);
}

static void
append_live(GString *buffer, const char *text)
{
    if (buffer == NULL || text == NULL || text[0] == '\0') return;
    g_string_append(buffer, text);
    if (buffer->len > 200000) {
        g_string_erase(buffer, 0, buffer->len - 200000);
    }
}

static void
emit_output(BuildJob *job, const char *text)
{
    JSValueRef args[1];
    JSValueRef exception = NULL;
    JSStringRef string;
    if (job->abandoned || job->on_output == NULL || job->context == NULL) return;
    if (text == NULL || text[0] == '\0') return;
    string = JSStringCreateWithUTF8CString(text);
    args[0] = JSValueMakeString(job->context, string);
    JSObjectCallAsFunction(job->context, job->on_output, NULL, 1, args, &exception);
    JSStringRelease(string);
}

static void read_pipe(PipeReader *reader);

static void
on_pipe_read(GObject *source, GAsyncResult *result, gpointer user_data)
{
    PipeReader *reader = user_data;
    BuildJob *job = reader->job;
    GError *error = NULL;
    gssize count = g_input_stream_read_finish(G_INPUT_STREAM(source), result, &error);
    if (count > 0) {
        char *valid = g_utf8_make_valid(reader->buffer, (gssize) count);
        append_live(job->live, valid);
        emit_output(job, valid);
        g_free(valid);
        if (error != NULL) g_error_free(error);
        read_pipe(reader);
        return;
    }
    if (error != NULL) {
        if (job->live != NULL && job->live->len == 0 && error->message != NULL) {
            append_live(job->live, error->message);
        }
        g_error_free(error);
    }
    if (reader->is_stderr) job->stderr_done = TRUE;
    else job->stdout_done = TRUE;
    g_free(reader);
    maybe_finish(job);
}

static void
read_pipe(PipeReader *reader)
{
    g_input_stream_read_async(reader->stream, reader->buffer,
                              sizeof reader->buffer - 1,
                              G_PRIORITY_DEFAULT, NULL, on_pipe_read, reader);
}

static void
on_process_wait(GObject *source, GAsyncResult *result, gpointer user_data)
{
    BuildJob *job = user_data;
    GError *error = NULL;
    gboolean waited = g_subprocess_wait_finish(G_SUBPROCESS(source), result, &error);
    if (!waited) {
        if (error != NULL) {
            if (job->live != NULL && job->live->len == 0 && error->message != NULL) {
                append_live(job->live, error->message);
            }
            g_error_free(error);
        }
        job->exit_ok = FALSE;
    } else {
        job->exit_ok = g_subprocess_get_successful(G_SUBPROCESS(source));
    }
    job->exited = TRUE;
    maybe_finish(job);
}

static void
start_reader(BuildJob *job, GInputStream *stream, gboolean is_stderr)
{
    PipeReader *reader;
    if (stream == NULL) {
        if (is_stderr) job->stderr_done = TRUE;
        else job->stdout_done = TRUE;
        return;
    }
    reader = g_new0(PipeReader, 1);
    reader->job = job;
    reader->stream = stream;
    reader->is_stderr = is_stderr;
    read_pipe(reader);
}

static void
start_command_io(BuildJob *job, GSubprocess *process)
{
    job->stdout_done = FALSE;
    job->stderr_done = FALSE;
    job->exited = FALSE;
    job->exit_ok = FALSE;
    start_reader(job, g_subprocess_get_stdout_pipe(process), FALSE);
    start_reader(job, g_subprocess_get_stderr_pipe(process), TRUE);
    g_subprocess_wait_async(process, NULL, on_process_wait, job);
}

static void
maybe_finish(BuildJob *job)
{
    char *output;
    char *stored = NULL;
    char *shown = NULL;
    char *message = NULL;
    gboolean success;
    const char *label;

    if (job->settled || !job->stdout_done || !job->stderr_done || !job->exited) return;
    output = g_strdup(job->live != NULL ? job->live->str : "");
    success = job->exit_ok;

    if (job->then_run && !job->is_run && !job->abandoned && success) {
        release_job_process(job);
        if (job->live != NULL) g_string_truncate(job->live, 0);
        if (continue_with_run(job, output)) {
            g_free(output);
            return;
        }
        job->settled = TRUE;
        if (!job->abandoned) build_running = FALSE;
        detach_job(job);
        if (job->req != NULL) {
            reject_with(job->req, "Run is unavailable.");
            job->req = NULL;
        }
        g_free(output);
        free_build_job(job);
        return;
    }

    job->settled = TRUE;
    if (!job->abandoned) build_running = FALSE;
    detach_job(job);
    if (!job->abandoned && job->req != NULL) {
        if (success) {
            JSObjectRef obj = JSObjectMake(job->req->client->context, NULL, NULL);
            shown = merged_output(job->build_output, output);
            stored = tail_dup(shown, 8000);
            set_js_property(job->req->client->context, obj, "ok",
                            JSValueMakeBoolean(job->req->client->context, TRUE));
            set_js_property(job->req->client->context, obj, "project",
                            js_utf8(job->req->client->context, job->req->project));
            set_js_property(job->req->client->context, obj, "platform",
                            js_utf8(job->req->client->context, job->platform));
            set_js_property(job->req->client->context, obj, "output",
                            js_utf8(job->req->client->context, stored));
            g_free(stored);
            g_free(shown);
            resolve_with(job->req, obj);
        } else {
            if (job->is_stop) label = "Stop failed.";
            else if (job->is_preview) label = "Preview failed.";
            else if (job->is_run) label = "Run failed.";
            else label = "Build failed.";
            message = command_failure_message(label, output);
            reject_with(job->req, message);
            g_free(message);
        }
        job->req = NULL;
    }
    g_free(output);
    free_build_job(job);
}

#endif

static gboolean
valid_platform_name(const char *platform)
{
    return g_strcmp0(platform, "linux") == 0 ||
           g_strcmp0(platform, "windows") == 0 ||
           g_strcmp0(platform, "android") == 0 ||
           g_strcmp0(platform, "web") == 0;
}

#if MARINO_CAP_WORKSPACE_EDITOR
static gboolean
ui_file_path(const char *path)
{
    gsize length;
    if (path == NULL || path[0] == '\0' || g_path_is_absolute(path) || strstr(path, "..") != NULL) {
        return FALSE;
    }
    length = strlen(path);
    return length >= 3 && g_ascii_strcasecmp(path + length - 3, ".ui") == 0;
}

static JSValueRef
workspace_command(JSContextRef context, JSObjectRef this_object,
                  size_t argument_count, const JSValueRef arguments[], JSValueRef *exception,
                  gboolean then_run, gboolean stop_only, gboolean preview)
{
    WorkspaceClient *client = JSObjectGetPrivate(this_object);
    WorkspaceRequest *req = NULL;
    JSObjectRef promise;
    char *project;
    char *platform;
    char *ui_path = NULL;
    char *checked;
    char *error = NULL;
    promise = make_promise(client, exception, &req);
    if (promise == NULL) return JSValueMakeUndefined(context);
    project = trimmed_arg(context, argument_count, arguments, 0);
    if (preview) {
        ui_path = trimmed_arg(context, argument_count, arguments, 1);
        platform = g_strdup("linux");
    } else {
        platform = trimmed_arg(context, argument_count, arguments, 1);
    }
    checked = project_dir(client, project, &error);
    if (checked == NULL) {
        g_free(project);
        g_free(platform);
        g_free(ui_path);
        reject_with(req, error);
        g_free(error);
        return promise;
    }
    g_free(project);
    req->project = checked;
    if (preview && !ui_file_path(ui_path)) {
        g_free(platform);
        g_free(ui_path);
        reject_with(req, "Select an interface.");
        return promise;
    }
    if (platform[0] == '\0') {
        g_free(platform);
        g_free(ui_path);
        reject_with(req, "A platform is required.");
        return promise;
    }
    if (!valid_platform_name(platform)) {
        g_free(platform);
        g_free(ui_path);
        reject_with(req, "Platform must be linux, windows, android, or web.");
        return promise;
    }
    if (client->framework_root == NULL) {
        g_free(platform);
        g_free(ui_path);
        reject_with(req, "Marino Framework is unavailable. Set MARINO_FRAMEWORK_HOME.");
        return promise;
    }
#if !MARINO_CAP_WORKSPACE_TRANSPORT
    g_free(platform);
    g_free(ui_path);
    reject_with(req, "Workspace transport is not in this build.");
    return promise;
#else
    {
    char *repo;
    GSubprocess *process = NULL;
    GError *spawn_error = NULL;
    BuildJob *job;
    repo = g_strdup(client->framework_root);
    if (!regular_script(repo, "bin/marino")) {
        const char *message = "Build is unavailable.";
        g_free(repo);
        g_free(platform);
        g_free(ui_path);
        if (preview) message = "Preview is unavailable.";
        else if (stop_only) message = "Run is unavailable.";
        reject_with(req, message);
        return promise;
    }
    if (build_running) {
        g_free(repo);
        g_free(platform);
        g_free(ui_path);
        reject_with(req, "A build is already running.");
        return promise;
    }

    if (preview) {
        process = spawn_repo_script(repo, "preview", platform, req->project, ui_path, &spawn_error);
    } else if (stop_only) {
        process = spawn_repo_script(repo, "run", platform, req->project, "--stop", &spawn_error);
    } else {
        process = spawn_repo_script(repo, "build", platform, req->project, "--no-serve", &spawn_error);
    }
    g_free(ui_path);
    if (process == NULL) {
        g_free(repo);
        g_free(platform);
        if (preview) reject_with(req, "Preview is unavailable.");
        else reject_with(req, stop_only ? "Run is unavailable." : "Build is unavailable.");
        if (spawn_error != NULL) g_error_free(spawn_error);
        return promise;
    }

    job = g_new0(BuildJob, 1);
    job->client = client;
    job->req = req;
    job->context = context;
    job->platform = platform;
    job->repo = repo;
    job->then_run = then_run;
    job->is_stop = stop_only;
    job->is_preview = preview;
    job->abandoned = FALSE;
    job->live = g_string_new("");
    if (argument_count >= 3 &&
        !JSValueIsUndefined(context, arguments[2]) &&
        !JSValueIsNull(context, arguments[2]) &&
        JSValueIsObject(context, arguments[2])) {
        JSObjectRef callback = JSValueToObject(context, arguments[2], NULL);
        if (callback != NULL && JSObjectIsFunction(context, callback)) {
            JSValueProtect(context, callback);
            job->on_output = callback;
        }
    }
    client->build_job = job;
    client->build_process = g_object_ref(process);
    build_running = TRUE;
    start_command_io(job, process);
    g_object_unref(process);
    return promise;
    }
#endif
}

static JSValueRef
workspace_build(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    return workspace_command(context, this_object, argument_count, arguments, exception, FALSE, FALSE, FALSE);
}

static JSValueRef
workspace_run(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
              size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    return workspace_command(context, this_object, argument_count, arguments, exception, TRUE, FALSE, FALSE);
}

static JSValueRef
workspace_stop(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
               size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    return workspace_command(context, this_object, argument_count, arguments, exception, FALSE, TRUE, FALSE);
}

static JSValueRef
workspace_preview(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                  size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    return workspace_command(context, this_object, argument_count, arguments, exception, FALSE, FALSE, TRUE);
}

#else
static JSValueRef
workspace_build(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    (void) argument_count;
    (void) arguments;
    return capability_rejected(context, this_object, "Workspace editor is not in this build.", exception);
}

static JSValueRef
workspace_run(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
              size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    (void) argument_count;
    (void) arguments;
    return capability_rejected(context, this_object, "Workspace editor is not in this build.", exception);
}

static JSValueRef
workspace_stop(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
               size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    (void) argument_count;
    (void) arguments;
    return capability_rejected(context, this_object, "Workspace editor is not in this build.", exception);
}

static JSValueRef
workspace_preview(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                  size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    (void) argument_count;
    (void) arguments;
    return capability_rejected(context, this_object, "Workspace editor is not in this build.", exception);
}
#endif

static JSStaticFunction workspace_functions[] = {
    { "projects", workspace_projects, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "list", workspace_list, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "read", workspace_read, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "readBytes", workspace_read_bytes, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "write", workspace_write, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "writeBytes", workspace_write_bytes, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "remove", workspace_remove, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "mkdir", workspace_mkdir, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "rename", workspace_rename, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "create", workspace_create, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "importFile", workspace_import, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "build", workspace_build, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "run", workspace_run, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "stop", workspace_stop, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "preview", workspace_preview, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};

WorkspaceClient *
workspace_client_new(JSGlobalContextRef context)
{
    WorkspaceClient *client = g_new0(WorkspaceClient, 1);
    JSClassDefinition definition = kJSClassDefinitionEmpty;
    JSClassRef klass;

    client->context = context;
    client->apps_root = find_apps_root();
    client->framework_root = find_framework_root();
    definition.className = "MarinoWorkspace";
    definition.staticFunctions = workspace_functions;
    klass = JSClassCreate(&definition);
    client->object = JSObjectMake(context, klass, client);
    JSClassRelease(klass);
    return client;
}

void
workspace_client_set_window(WorkspaceClient *client, GtkWindow *window)
{
    if (client != NULL) client->window = window;
}

JSObjectRef
workspace_client_js_object(WorkspaceClient *client)
{
    return client != NULL ? client->object : NULL;
}

void
workspace_client_free(WorkspaceClient *client)
{
    if (client == NULL) return;
#if MARINO_CAP_WORKSPACE_TRANSPORT
    if (client->build_job != NULL) {
        BuildJob *job = client->build_job;
        job->abandoned = TRUE;
        if (job->on_output != NULL && job->context != NULL) {
            JSValueUnprotect(job->context, job->on_output);
            job->on_output = NULL;
        }
        job->client = NULL;
        if (job->req != NULL) {
            finish_request(job->req);
            job->req = NULL;
        }
        client->build_job = NULL;
        build_running = FALSE;
    }
    if (client->build_process != NULL) {
        g_subprocess_force_exit(client->build_process);
        g_object_unref(client->build_process);
        client->build_process = NULL;
    }
#endif
    g_free(client->apps_root);
    g_free(client->framework_root);
    g_free(client);
}
