#ifndef MARINO_BUTTON_ICONS_H
#define MARINO_BUTTON_ICONS_H

#include <string.h>

/* Logical button.icon names and the GTK symbolic icon for each.
   An unknown name returns NULL. */
static inline const char *
button_icon_gtk_name(const char *icon)
{
    if (icon == NULL) {
        return NULL;
    }
    if (strcmp(icon, "add") == 0) return "list-add-symbolic";
    if (strcmp(icon, "apply") == 0) return "object-select-symbolic";
    if (strcmp(icon, "assets") == 0) return "image-x-generic-symbolic";
    if (strcmp(icon, "back") == 0) return "go-previous-symbolic";
    if (strcmp(icon, "forward") == 0) return "go-next-symbolic";
    if (strcmp(icon, "delete") == 0) return "user-trash-symbolic";
    if (strcmp(icon, "design") == 0) return "view-grid-symbolic";
    if (strcmp(icon, "down") == 0) return "go-down-symbolic";
    if (strcmp(icon, "edit") == 0) return "document-edit-symbolic";
    if (strcmp(icon, "embed") == 0) return "mail-attachment-symbolic";
    if (strcmp(icon, "import") == 0) return "insert-object-symbolic";
    if (strcmp(icon, "open") == 0) return "document-open-symbolic";
    if (strcmp(icon, "preview") == 0) return "view-reveal-symbolic";
    if (strcmp(icon, "save") == 0) return "document-save-symbolic";
    if (strcmp(icon, "script") == 0) return "accessories-text-editor-symbolic";
    if (strcmp(icon, "settings") == 0) return "preferences-system-symbolic";
    if (strcmp(icon, "up") == 0) return "go-up-symbolic";
    return NULL;
}

#endif
