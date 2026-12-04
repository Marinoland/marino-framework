#include "application_desktop.h"

#include "allwhither_icon.h"

#include <errno.h>
#include <gtk/gtk.h>

/* example and helloworld share this id, so one desktop file would rename both. */
static const char SHARED_APPLICATION_ID[] = "org.allwhither.starter";

static char *
desktop_text(const char *value)
{
    GString *escaped = g_string_new(NULL);
    for (const char *cursor = value; *cursor != '\0'; cursor++) {
        if (*cursor == '\\') {
            g_string_append(escaped, "\\\\");
        } else if (*cursor == '\n') {
            g_string_append_c(escaped, ' ');
        } else if (*cursor != '\r') {
            g_string_append_c(escaped, *cursor);
        }
    }
    return g_string_free(escaped, FALSE);
}

static char *
desktop_path(const char *value)
{
    char *text = desktop_text(value);
    GString *escaped = g_string_new(NULL);
    for (const char *cursor = text; *cursor != '\0'; cursor++) {
        if (*cursor == ' ') {
            g_string_append(escaped, "\\ ");
        } else {
            g_string_append_c(escaped, *cursor);
        }
    }
    g_free(text);
    return g_string_free(escaped, FALSE);
}

static gboolean
scheme_is_safe(const char *scheme)
{
    if (scheme == NULL || scheme[0] == '\0') return FALSE;
    for (const char *cursor = scheme; *cursor != '\0'; cursor++) {
        char character = *cursor;
        gboolean ok = (character >= 'a' && character <= 'z') ||
            (character >= '0' && character <= '9') ||
            character == '.' || character == '+' || character == '-';
        if (!ok) return FALSE;
    }
    return TRUE;
}

static char *
desktop_entry(const char *executable, const char *scheme)
{
    char *directory = g_path_get_dirname(executable);
    char *icon_name = g_strconcat(allwhither_application_id, ".png", NULL);
    char *icon_path = g_build_filename(
        directory, "share", "icons", "hicolor", "256x256", "apps", icon_name, NULL);
    gboolean has_icon = g_file_test(icon_path, G_FILE_TEST_IS_REGULAR);
    char *name = desktop_text(allwhither_application_description);
    char *command = desktop_path(executable);
    char *icon = has_icon ? desktop_path(icon_path) : NULL;
    GString *body = g_string_new(NULL);

    g_string_append(body, "[Desktop Entry]\n");
    g_string_append(body, "Type=Application\n");
    g_string_append(body, "Version=1.0\n");
    g_string_append_printf(body, "Name=%s\n", name);
    if (scheme != NULL && scheme[0] != '\0') {
        g_string_append_printf(body, "Exec=%s %%u\n", command);
        g_string_append_printf(body, "MimeType=x-scheme-handler/%s;\n", scheme);
    } else {
        g_string_append_printf(body, "Exec=%s\n", command);
    }
    if (icon != NULL) {
        g_string_append_printf(body, "Icon=%s\n", icon);
    }
    g_string_append_printf(body, "StartupWMClass=%s\n", allwhither_application_id);
    g_string_append(body, "Terminal=false\n");
    g_string_append(body, "Categories=Utility;\n");

    g_free(icon);
    g_free(command);
    g_free(name);
    g_free(icon_path);
    g_free(icon_name);
    g_free(directory);
    return g_string_free(body, FALSE);
}

void
application_desktop_publish(void)
{
    if (allwhither_application_id[0] == '\0' ||
        g_str_equal(allwhither_application_id, SHARED_APPLICATION_ID) ||
        allwhither_application_description[0] == '\0') {
        return;
    }

    GError *error = NULL;
    char *executable = g_file_read_link("/proc/self/exe", &error);
    if (executable == NULL) {
        g_warning("Could not resolve the application path: %s", error->message);
        g_clear_error(&error);
        return;
    }

    char *body = desktop_entry(executable, NULL);
    char *desktop_name = g_strconcat(allwhither_application_id, ".desktop", NULL);
    char *destination_dir = g_build_filename(g_get_user_data_dir(), "applications", NULL);
    char *destination = g_build_filename(destination_dir, desktop_name, NULL);
    char *existing = NULL;
    gboolean unchanged = FALSE;
    if (g_file_get_contents(destination, &existing, NULL, &error)) {
        unchanged = g_strcmp0(existing, body) == 0;
    } else {
        g_clear_error(&error);
    }
    if (!unchanged &&
        (g_mkdir_with_parents(destination_dir, 0755) != 0 ||
         !g_file_set_contents(destination, body, -1, &error))) {
        g_warning("Could not publish the application name: %s",
                  error != NULL ? error->message : g_strerror(errno));
        g_clear_error(&error);
    }

    g_free(existing);
    g_free(destination);
    g_free(destination_dir);
    g_free(desktop_name);
    g_free(body);
    g_free(executable);
}

static gboolean
set_scheme_handler(const char *desktop_name, const char *scheme)
{
    char *path = g_build_filename(g_get_user_config_dir(), "mimeapps.list", NULL);
    char *existing = NULL;
    g_file_get_contents(path, &existing, NULL, NULL);
    char *key = g_strdup_printf("x-scheme-handler/%s=", scheme);
    char *entry = g_strdup_printf("%s%s\n", key, desktop_name);
    GString *body = g_string_new(NULL);
    gboolean replaced = FALSE;
    gboolean in_default = FALSE;
    gboolean saw_default = FALSE;
    if (existing != NULL) {
        char *cursor = existing;
        while (*cursor != '\0') {
            char *newline = strchr(cursor, '\n');
            gsize length = newline != NULL ? (gsize) (newline - cursor) : strlen(cursor);
            char *line = g_strndup(cursor, length);
            gboolean header = line[0] == '[';
            if (header && in_default && !replaced) {
                g_string_append(body, entry);
                replaced = TRUE;
            }
            if (header) {
                in_default = g_strcmp0(line, "[Default Applications]") == 0;
                if (in_default) saw_default = TRUE;
            }
            if (in_default && g_str_has_prefix(line, key)) {
                if (!replaced) {
                    g_string_append(body, entry);
                    replaced = TRUE;
                }
            } else {
                g_string_append(body, line);
                g_string_append_c(body, '\n');
            }
            g_free(line);
            if (newline == NULL) break;
            cursor = newline + 1;
        }
    }
    if (!saw_default) {
        if (body->len > 0 && body->str[body->len - 1] != '\n') g_string_append_c(body, '\n');
        g_string_append(body, "[Default Applications]\n");
    }
    if (!replaced) g_string_append(body, entry);
    GError *error = NULL;
    gboolean wrote = g_file_set_contents(path, body->str, (gssize) body->len, &error);
    if (!wrote) {
        g_warning("Could not select the Google sign-in handler: %s",
                  error != NULL ? error->message : g_strerror(errno));
        g_clear_error(&error);
    }
    g_string_free(body, TRUE);
    g_free(entry);
    g_free(key);
    g_free(existing);
    g_free(path);
    return wrote;
}

gboolean
application_desktop_claim_scheme(const char *scheme)
{
    if (!scheme_is_safe(scheme) ||
        allwhither_application_id[0] == '\0' ||
        g_str_equal(allwhither_application_id, SHARED_APPLICATION_ID) ||
        allwhither_application_description[0] == '\0') {
        return FALSE;
    }

    GError *error = NULL;
    char *executable = g_file_read_link("/proc/self/exe", &error);
    if (executable == NULL) {
        g_warning("Could not resolve the application path: %s", error->message);
        g_clear_error(&error);
        return FALSE;
    }

    char *body = desktop_entry(executable, scheme);
    char *desktop_name = g_strconcat(allwhither_application_id, ".desktop", NULL);
    char *destination_dir = g_build_filename(g_get_user_data_dir(), "applications", NULL);
    char *destination = g_build_filename(destination_dir, desktop_name, NULL);
    gboolean wrote = g_mkdir_with_parents(destination_dir, 0755) == 0 &&
        g_file_set_contents(destination, body, -1, &error);
    if (!wrote) {
        g_warning("Could not publish the Google sign-in handler: %s",
                  error != NULL ? error->message : g_strerror(errno));
        g_clear_error(&error);
    } else {
        char *update_argv[] = { "update-desktop-database", destination_dir, NULL };
        g_spawn_sync(NULL, update_argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL,
                     NULL, NULL, NULL, NULL);
        wrote = set_scheme_handler(desktop_name, scheme);
    }

    g_free(destination);
    g_free(destination_dir);
    g_free(desktop_name);
    g_free(body);
    g_free(executable);
    return wrote;
}
