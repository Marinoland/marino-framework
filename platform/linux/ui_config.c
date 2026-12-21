#include "ui_config.h"

#include "marino_capabilities.h"
#include "button_icons.h"
#include "embedded_resources.h"

#include <math.h>
#include <string.h>

gboolean
ui_read_string_value(JsonObject *object, const char *member, const char **value)
{
    if (!json_object_has_member(object, member)) {
        return FALSE;
    }
    JsonNode *node = json_object_get_member(object, member);
    if (!JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_STRING) {
        return FALSE;
    }
    *value = json_node_get_string(node);
    return *value != NULL;
}

gboolean
ui_read_string(JsonObject *object, const char *member, const char **value)
{
    return ui_read_string_value(object, member, value) && **value != '\0';
}

gboolean
ui_read_integer(JsonObject *object, const char *member, int *value)
{
    if (!json_object_has_member(object, member)) {
        return FALSE;
    }
    JsonNode *node = json_object_get_member(object, member);
    if (!JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_INT64) {
        return FALSE;
    }
    gint64 number = json_node_get_int(node);
    if (number < G_MININT || number > G_MAXINT) {
        return FALSE;
    }
    *value = (int) number;
    return TRUE;
}

gboolean
ui_read_boolean(JsonObject *object, const char *member, gboolean *value)
{
    if (!json_object_has_member(object, member)) {
        return FALSE;
    }
    JsonNode *node = json_object_get_member(object, member);
    if (!JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_BOOLEAN) {
        return FALSE;
    }
    *value = json_node_get_boolean(node);
    return TRUE;
}

gboolean
ui_read_array(JsonObject *object, const char *member, JsonArray **array)
{
    if (!json_object_has_member(object, member)) {
        return FALSE;
    }
    JsonNode *node = json_object_get_member(object, member);
    if (!JSON_NODE_HOLDS_ARRAY(node)) {
        return FALSE;
    }
    *array = json_node_get_array(node);
    return TRUE;
}

gboolean
ui_read_dimension(JsonObject *object,
                  const char *member,
                  gboolean *is_percent,
                  double *value)
{
    if (!json_object_has_member(object, member)) {
        return FALSE;
    }
    JsonNode *node = json_object_get_member(object, member);
    if (JSON_NODE_HOLDS_VALUE(node) &&
        json_node_get_value_type(node) == G_TYPE_INT64) {
        gint64 number = json_node_get_int(node);
        if (number <= 0 || number > G_MAXINT) {
            return FALSE;
        }
        *is_percent = FALSE;
        *value = (double) number;
        return TRUE;
    }
    if (!JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_STRING) {
        return FALSE;
    }
    const char *text = json_node_get_string(node);
    if (text == NULL || *text == '\0') {
        return FALSE;
    }
    const char *cursor = text;
    while (g_ascii_isdigit(*cursor)) cursor++;
    if (cursor == text) return FALSE;
    if (*cursor == '.') {
        cursor++;
        const char *fraction = cursor;
        while (g_ascii_isdigit(*cursor)) cursor++;
        if (cursor == fraction) return FALSE;
    }
    if (*cursor != '%' || cursor[1] != '\0') return FALSE;
    char *end = NULL;
    double percent = g_ascii_strtod(text, &end);
    if (end == text || end == NULL || *end != '%' || end[1] != '\0' ||
        !isfinite(percent) || percent <= 0.0 || percent > 100.0) {
        return FALSE;
    }
    *is_percent = TRUE;
    *value = percent;
    return TRUE;
}

gboolean
ui_read_font_size(JsonObject *object,
                  const char *member,
                  double *value,
                  gboolean *points)
{
    if (!json_object_has_member(object, member)) {
        return FALSE;
    }
    JsonNode *node = json_object_get_member(object, member);
    if (JSON_NODE_HOLDS_VALUE(node) &&
        json_node_get_value_type(node) == G_TYPE_INT64) {
        gint64 number = json_node_get_int(node);
        if (number <= 0 || number > G_MAXINT) {
            return FALSE;
        }
        *value = (double) number;
        *points = FALSE;
        return TRUE;
    }
    if (!JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_STRING) {
        return FALSE;
    }
    const char *text = json_node_get_string(node);
    if (text == NULL || *text == '\0') {
        return FALSE;
    }
    const char *cursor = text;
    while (g_ascii_isdigit(*cursor)) cursor++;
    if (cursor == text) {
        return FALSE;
    }
    if (*cursor == '.') {
        cursor++;
        const char *fraction = cursor;
        while (g_ascii_isdigit(*cursor)) cursor++;
        if (cursor == fraction) {
            return FALSE;
        }
    }
    gboolean is_points = g_str_equal(cursor, "pt");
    if (!is_points && !g_str_equal(cursor, "px")) {
        return FALSE;
    }
    char *end = NULL;
    double size = g_ascii_strtod(text, &end);
    if (end == NULL || end == text ||
        !g_str_equal(end, is_points ? "pt" : "px") ||
        !isfinite(size) || size <= 0.0) {
        return FALSE;
    }
    *value = size;
    *points = is_points;
    return TRUE;
}

gboolean
ui_layout_validate(JsonObject *layout, gboolean allow_center)
{
    const char *type;
    if (layout == NULL || !ui_read_string(layout, "type", &type) ||
        !(g_str_equal(type, "vertical") || g_str_equal(type, "horizontal") ||
          (allow_center && g_str_equal(type, "center")))) {
        return FALSE;
    }
    if (json_object_has_member(layout, "spread")) {
        gboolean spread;
        if (!ui_read_boolean(layout, "spread", &spread)) {
            return FALSE;
        }
    }
    if (json_object_has_member(layout, "align")) {
        const char *align;
        if (!ui_read_string(layout, "align", &align) ||
            !(g_str_equal(align, "start") || g_str_equal(align, "center") ||
              g_str_equal(align, "end"))) {
            return FALSE;
        }
    }
    if (!json_object_has_member(layout, "media")) {
        return TRUE;
    }
    JsonArray *media;
    if (g_str_equal(type, "center") || !ui_read_array(layout, "media", &media)) {
        return FALSE;
    }
    for (guint index = 0; index < json_array_get_length(media); index++) {
        JsonNode *node = json_array_get_element(media, index);
        if (!JSON_NODE_HOLDS_OBJECT(node)) {
            return FALSE;
        }
        JsonObject *rule = json_node_get_object(node);
        const char *rule_type;
        int limit;
        gboolean has_min = json_object_has_member(rule, "minWidth");
        gboolean has_max = json_object_has_member(rule, "maxWidth");
        if (!ui_read_string(rule, "type", &rule_type) ||
            !(g_str_equal(rule_type, "vertical") || g_str_equal(rule_type, "horizontal")) ||
            (!has_min && !has_max) ||
            (has_min && (!ui_read_integer(rule, "minWidth", &limit) || limit < 0)) ||
            (has_max && (!ui_read_integer(rule, "maxWidth", &limit) || limit < 0))) {
            return FALSE;
        }
    }
    return TRUE;
}

const char *
ui_layout_resolve(JsonObject *layout, int width)
{
    const char *type = json_object_get_string_member(layout, "type");
    if (!json_object_has_member(layout, "media")) {
        return type;
    }
    JsonArray *media = json_object_get_array_member(layout, "media");
    for (guint index = 0; index < json_array_get_length(media); index++) {
        JsonObject *rule = json_array_get_object_element(media, index);
        if ((!json_object_has_member(rule, "minWidth") ||
             width >= json_object_get_int_member(rule, "minWidth")) &&
            (!json_object_has_member(rule, "maxWidth") ||
             width <= json_object_get_int_member(rule, "maxWidth"))) {
            type = json_object_get_string_member(rule, "type");
        }
    }
    return type;
}

gboolean
ui_control_media_validate(JsonArray *media)
{
    if (media == NULL) {
        return FALSE;
    }
    for (guint index = 0; index < json_array_get_length(media); index++) {
        JsonNode *node = json_array_get_element(media, index);
        if (!JSON_NODE_HOLDS_OBJECT(node)) {
            return FALSE;
        }
        JsonObject *rule = json_node_get_object(node);
        gboolean visible;
        int limit;
        gboolean has_min = json_object_has_member(rule, "minWidth");
        gboolean has_max = json_object_has_member(rule, "maxWidth");
        if ((!has_min && !has_max) ||
            !ui_read_boolean(rule, "visible", &visible) ||
            (has_min && (!ui_read_integer(rule, "minWidth", &limit) || limit < 0)) ||
            (has_max && (!ui_read_integer(rule, "maxWidth", &limit) || limit < 0))) {
            return FALSE;
        }
    }
    return TRUE;
}

gboolean
ui_control_media_visible(JsonArray *media, int width)
{
    gboolean visible = TRUE;
    for (guint index = 0; media != NULL && index < json_array_get_length(media); index++) {
        JsonObject *rule = json_array_get_object_element(media, index);
        if ((!json_object_has_member(rule, "minWidth") ||
             width >= json_object_get_int_member(rule, "minWidth")) &&
            (!json_object_has_member(rule, "maxWidth") ||
             width <= json_object_get_int_member(rule, "maxWidth"))) {
            visible = json_object_get_boolean_member(rule, "visible");
        }
    }
    return visible;
}

static gboolean
has_string_array(JsonArray *array)
{
    if (array == NULL || json_array_get_length(array) == 0) {
        return FALSE;
    }
    for (guint index = 0; index < json_array_get_length(array); index++) {
        JsonNode *node = json_array_get_element(array, index);
        if (!JSON_NODE_HOLDS_VALUE(node) ||
            json_node_get_value_type(node) != G_TYPE_STRING ||
            json_node_get_string(node) == NULL ||
            *json_node_get_string(node) == '\0') {
            return FALSE;
        }
    }
    return TRUE;
}

static gboolean
is_valid_hex_color(const char *color)
{
    if (color == NULL || color[0] != '#' || strlen(color) != 7) {
        return FALSE;
    }
    for (guint index = 1; index < 7; index++) {
        if (!g_ascii_isxdigit(color[index])) {
            return FALSE;
        }
    }
    return TRUE;
}

static gboolean color_member_is_valid(JsonObject *object, const char *member);

static gboolean
splash_image_type(const char *path)
{
    const char *dot = strrchr(path, '.');
    return dot != NULL &&
        (g_ascii_strcasecmp(dot, ".jpg") == 0 ||
         g_ascii_strcasecmp(dot, ".jpeg") == 0 ||
         g_ascii_strcasecmp(dot, ".png") == 0 ||
         g_ascii_strcasecmp(dot, ".gif") == 0);
}

static gboolean
splash_is_valid(JsonObject *ui)
{
    if (!json_object_has_member(ui, "splash")) {
        return TRUE;
    }
    JsonNode *node = json_object_get_member(ui, "splash");
    if (!JSON_NODE_HOLDS_OBJECT(node)) {
        return FALSE;
    }
    JsonObject *splash = json_node_get_object(node);
    const char *image;
    if (!ui_read_string(splash, "image", &image)) {
        return FALSE;
    }
    char *trimmed = g_strstrip(g_strdup(image));
    GError *error = NULL;
    char *normalized = marino_resource_normalize(trimmed, &error);
    g_free(trimmed);
    if (normalized == NULL) {
        g_clear_error(&error);
        return FALSE;
    }
    gboolean image_type = splash_image_type(normalized);
    g_free(normalized);
    if (!image_type) {
        return FALSE;
    }
    if (json_object_has_member(splash, "duration")) {
        int duration;
        if (!ui_read_integer(splash, "duration", &duration) || duration <= 0) {
            return FALSE;
        }
    }
    return color_member_is_valid(splash, "backgroundColor");
}

static gboolean
color_member_is_valid(JsonObject *object, const char *member)
{
    if (!json_object_has_member(object, member)) {
        return TRUE;
    }
    const char *color;
    return ui_read_string(object, member, &color) && is_valid_hex_color(color);
}

static gboolean
action_file_is_valid(const char *file)
{
    char *normalized = g_strdup(file);
    char *extension;
    char **segments;
    gboolean valid;
    guint index;
    for (char *character = normalized; *character != '\0'; character++) {
        if (*character == '\\') *character = '/';
    }
    extension = strrchr(normalized, '.');
    valid = extension != NULL &&
        g_ascii_strcasecmp(extension, ".js") == 0 &&
        !g_path_is_absolute(normalized) &&
        !(normalized[0] != '\0' && g_ascii_isalpha(normalized[0]) && normalized[1] == ':');
    segments = g_strsplit(normalized, "/", -1);
    for (index = 0; valid && segments[index] != NULL; index++) {
        valid = !g_str_equal(segments[index], "..");
    }
    g_strfreev(segments);
    g_free(normalized);
    return valid;
}

static gboolean
validate_action_object(JsonObject *action)
{
    const char *function;
    if (action == NULL ||
        !ui_read_string(action, "function", &function)) {
        return FALSE;
    }
    return TRUE;
}

static gboolean
remember_group_text(GHashTable *group_texts, const char *group, const char *text)
{
    GHashTable *seen = g_hash_table_lookup(group_texts, group);
    if (seen == NULL) {
        seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
        g_hash_table_insert(group_texts, g_strdup(group), seen);
    }
    if (g_hash_table_contains(seen, text)) {
        return FALSE;
    }
    g_hash_table_insert(seen, g_strdup(text), GINT_TO_POINTER(1));
    return TRUE;
}

static gboolean
validate_menu_items(JsonArray *items, GHashTable *group_texts)
{
    guint index;
    if (items == NULL || json_array_get_length(items) == 0) {
        return FALSE;
    }
    for (index = 0; index < json_array_get_length(items); index++) {
        JsonNode *item_node = json_array_get_element(items, index);
        JsonObject *item;
        const char *text;
        if (!JSON_NODE_HOLDS_OBJECT(item_node)) {
            return FALSE;
        }
        item = json_node_get_object(item_node);
        if (!ui_read_string(item, "text", &text)) {
            return FALSE;
        }
        if (json_object_has_member(item, "items")) {
            JsonArray *children;
            const char *message;
            if (json_object_has_member(item, "action") ||
                json_object_has_member(item, "group")) {
                return FALSE;
            }
            if (json_object_has_member(item, "message") &&
                !ui_read_string(item, "message", &message)) {
                return FALSE;
            }
            if (!ui_read_array(item, "items", &children) ||
                !validate_menu_items(children, group_texts)) {
                return FALSE;
            }
            continue;
        }
        {
            const char *message;
            const char *group;
            if (!ui_read_string(item, "message", &message)) {
                return FALSE;
            }
            if (json_object_has_member(item, "action")) {
                JsonNode *action_node = json_object_get_member(item, "action");
                if (!JSON_NODE_HOLDS_OBJECT(action_node) ||
                    !validate_action_object(json_node_get_object(action_node))) {
                    return FALSE;
                }
            }
            if (json_object_has_member(item, "group") &&
                (!ui_read_string(item, "group", &group) ||
                 !remember_group_text(group_texts, group, text))) {
                return FALSE;
            }
        }
    }
    return TRUE;
}

static gboolean
validate_actions(JsonObject *control, const char *type)
{
    if (!json_object_has_member(control, "actions")) {
        return TRUE;
    }
    JsonNode *actions_node = json_object_get_member(control, "actions");
    if (!JSON_NODE_HOLDS_OBJECT(actions_node)) {
        return FALSE;
    }
    JsonObject *actions = json_node_get_object(actions_node);
    GList *events = json_object_get_members(actions);
    gboolean valid = TRUE;
    for (GList *event = events; valid && event != NULL; event = event->next) {
        const char *name = event->data;
        gboolean supported =
            ((g_str_equal(type, "button") || g_str_equal(type, "group")) &&
             g_str_equal(name, "click")) ||
            ((g_str_equal(type, "comboBox") || g_str_equal(type, "checkbox") ||
              g_str_equal(type, "radioGroup") || g_str_equal(type, "list")) &&
             g_str_equal(name, "change")) ||
            ((g_str_equal(type, "textField") || g_str_equal(type, "textArea") ||
              g_str_equal(type, "slider")) && g_str_equal(name, "input"));
        supported = supported ||
            (g_str_equal(type, "textField") && g_str_equal(name, "enter"));
        supported = supported ||
            (g_str_equal(type, "list") && g_str_equal(name, "reorder"));
        supported = supported ||
            (g_str_equal(type, "list") && g_str_equal(name, "context"));
        supported = supported ||
            (g_str_equal(type, "tabs") && g_str_equal(name, "change"));
        JsonNode *action_node = json_object_get_member(actions, name);
        if (!supported || !JSON_NODE_HOLDS_OBJECT(action_node) ||
            !validate_action_object(json_node_get_object(action_node))) {
            valid = FALSE;
            break;
        }
    }
    g_list_free(events);
    return valid;
}

static gboolean
validate_control(JsonObject *control)
{
    const char *type;
    gboolean dimension_is_percent;
    double dimension_value;
    gboolean center;
    if (control == NULL || !ui_read_string(control, "type", &type)) {
        return FALSE;
    }
    const char *dimension_names[] = { "width", "height" };
    for (guint index = 0; index < G_N_ELEMENTS(dimension_names); index++) {
        if (json_object_has_member(control, dimension_names[index]) &&
            !ui_read_dimension(control, dimension_names[index], &dimension_is_percent,
                               &dimension_value)) {
            return FALSE;
        }
    }
    if (json_object_has_member(control, "center") &&
        !ui_read_boolean(control, "center", &center)) {
        return FALSE;
    }
    if (json_object_has_member(control, "matchField")) {
        gboolean match_field = FALSE;
        if (!ui_read_boolean(control, "matchField", &match_field)) {
            return FALSE;
        }
    }
    if (json_object_has_member(control, "margin")) {
        int margin;
        if (!ui_read_integer(control, "margin", &margin) || margin < 0) {
            return FALSE;
        }
    }
    if (json_object_has_member(control, "padding")) {
        int padding;
        if (!ui_read_integer(control, "padding", &padding) || padding < 0) {
            return FALSE;
        }
    }
    if (json_object_has_member(control, "fontSize")) {
        double font_size;
        gboolean font_points;
        if (!ui_read_font_size(control, "fontSize", &font_size, &font_points)) {
            return FALSE;
        }
    }
    if (json_object_has_member(control, "maxWidth")) {
        int max_width;
        if (!ui_read_integer(control, "maxWidth", &max_width) || max_width <= 0) {
            return FALSE;
        }
    }
    if (json_object_has_member(control, "aspectRatio")) {
        double ratio = 0;
        JsonNode *node = json_object_get_member(control, "aspectRatio");
        if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) {
            return FALSE;
        }
        GType number_type = json_node_get_value_type(node);
        if (number_type == G_TYPE_INT64) {
            ratio = (double) json_node_get_int(node);
        } else if (number_type == G_TYPE_DOUBLE) {
            ratio = json_node_get_double(node);
        } else {
            return FALSE;
        }
        if (!isfinite(ratio) || ratio <= 0.0) {
            return FALSE;
        }
    }
    if (json_object_has_member(control, "media")) {
        JsonArray *media;
        if (!ui_read_array(control, "media", &media) ||
            !ui_control_media_validate(media)) {
            return FALSE;
        }
    }
    if (json_object_has_member(control, "borderStyle")) {
        const char *style;
        if (!ui_read_string(control, "borderStyle", &style) ||
            !(g_str_equal(style, "solid") ||
              g_str_equal(style, "dashed") ||
              g_str_equal(style, "dotted") ||
              g_str_equal(style, "none"))) {
            return FALSE;
        }
    }
    if (json_object_has_member(control, "borderWidth")) {
        int width;
        if (!ui_read_integer(control, "borderWidth", &width) || width < 0) {
            return FALSE;
        }
    }
    if (!color_member_is_valid(control, "backgroundColor") ||
        !color_member_is_valid(control, "foregroundColor") ||
        !color_member_is_valid(control, "borderColor")) {
        return FALSE;
    }
    if (!validate_actions(control, type)) {
        return FALSE;
    }
    if (json_object_has_member(control, "title")) {
        const char *title;
        if (!ui_read_string(control, "title", &title)) {
            return FALSE;
        }
    }
    if (json_object_has_member(control, "contextMenu")) {
        JsonArray *context_items;
        GHashTable *group_texts;
        gboolean context_valid;
        if (!g_str_equal(type, "list") ||
            !ui_read_array(control, "contextMenu", &context_items)) {
            return FALSE;
        }
        group_texts = g_hash_table_new_full(
            g_str_hash, g_str_equal, g_free, (GDestroyNotify) g_hash_table_unref);
        context_valid = validate_menu_items(context_items, group_texts);
        g_hash_table_unref(group_texts);
        if (!context_valid) return FALSE;
    }

    if (g_str_equal(type, "label")) {
        const char *text;
        return ui_read_string(control, "text", &text);
    }
    if (g_str_equal(type, "button")) {
        const char *text;
        const char *clicked_text;
        const char *icon;
        if (json_object_has_member(control, "icon") &&
            (!ui_read_string(control, "icon", &icon) ||
             button_icon_gtk_name(icon) == NULL)) {
            return FALSE;
        }
        return ui_read_string(control, "text", &text) &&
               ui_read_string(control, "clickedText", &clicked_text);
    }
    if (g_str_equal(type, "comboBox") ||
        g_str_equal(type, "radioGroup") ||
        g_str_equal(type, "list")) {
        const char *label;
        JsonArray *options;
        int selected_index;
        if (g_str_equal(type, "comboBox")) {
            if (json_object_has_member(control, "label") &&
                !ui_read_string(control, "label", &label)) {
                return FALSE;
            }
        } else if (!ui_read_string(control, "label", &label)) {
            return FALSE;
        }
        return ui_read_array(control, "options", &options) &&
               has_string_array(options) &&
               ui_read_integer(control, "selectedIndex", &selected_index) &&
               selected_index >= 0 &&
               (guint) selected_index < json_array_get_length(options);
    }
    if (g_str_equal(type, "textField")) {
        const char *value;
        const char *placeholder;
        const char *autocomplete;
        if (json_object_has_member(control, "label")) {
            const char *label = NULL;
            if (!ui_read_string(control, "label", &label) || label == NULL) {
                return FALSE;
            }
        }
        if (json_object_has_member(control, "plainKeys")) {
            gboolean plain_keys = FALSE;
            if (!ui_read_boolean(control, "plainKeys", &plain_keys)) return FALSE;
        }
        return ui_read_string_value(control, "value", &value) &&
               (!json_object_has_member(control, "placeholder") ||
                ui_read_string_value(control, "placeholder", &placeholder)) &&
               (!json_object_has_member(control, "autocomplete") ||
                ui_read_string_value(control, "autocomplete", &autocomplete));
    }
    if (g_str_equal(type, "textArea")) {
        const char *label;
        const char *value;
        const char *highlight;
        if (!ui_read_string(control, "label", &label) ||
            !ui_read_string_value(control, "value", &value)) {
            return FALSE;
        }
        if (json_object_has_member(control, "highlight") &&
            (!ui_read_string(control, "highlight", &highlight) ||
             !g_str_equal(highlight, "javascript"))) {
            return FALSE;
        }
        if (json_object_has_member(control, "readOnly")) {
            gboolean read_only = FALSE;
            if (!ui_read_boolean(control, "readOnly", &read_only)) return FALSE;
        }
        if (json_object_has_member(control, "followEnd")) {
            gboolean follow_end = FALSE;
            if (!ui_read_boolean(control, "followEnd", &follow_end)) return FALSE;
        }
        if (json_object_has_member(control, "plainKeys")) {
            gboolean plain_keys = FALSE;
            if (!ui_read_boolean(control, "plainKeys", &plain_keys)) return FALSE;
        }
        return TRUE;
    }
    if (g_str_equal(type, "checkbox")) {
        const char *label;
        gboolean checked;
        return ui_read_string(control, "label", &label) &&
               ui_read_boolean(control, "checked", &checked);
    }
    if (g_str_equal(type, "slider")) {
        const char *label;
        int minimum;
        int maximum;
        int value;
        return ui_read_string(control, "label", &label) &&
               ui_read_integer(control, "min", &minimum) &&
               ui_read_integer(control, "max", &maximum) &&
               ui_read_integer(control, "value", &value) &&
               minimum < maximum && value >= minimum && value <= maximum;
    }
    if (g_str_equal(type, "scrollPanel")) {
        const char *label;
        JsonArray *children;
        if (!ui_read_string(control, "label", &label) ||
            !ui_read_dimension(control, "height", &dimension_is_percent,
                               &dimension_value) ||
            !ui_read_array(control, "children", &children)) {
            return FALSE;
        }
        for (guint index = 0; index < json_array_get_length(children); index++) {
            JsonNode *child = json_array_get_element(children, index);
            if (!JSON_NODE_HOLDS_VALUE(child) ||
                json_node_get_value_type(child) != G_TYPE_STRING ||
                json_node_get_string(child) == NULL ||
                *json_node_get_string(child) == '\0') {
                return FALSE;
            }
        }
        return TRUE;
    }
    if (g_str_equal(type, "dialog")) {
        const char *label;
        JsonArray *children;
        if (!ui_read_string(control, "label", &label) ||
            !ui_read_array(control, "children", &children)) {
            return FALSE;
        }
        for (guint index = 0; index < json_array_get_length(children); index++) {
            JsonNode *child = json_array_get_element(children, index);
            if (!JSON_NODE_HOLDS_VALUE(child) ||
                json_node_get_value_type(child) != G_TYPE_STRING ||
                json_node_get_string(child) == NULL ||
                *json_node_get_string(child) == '\0') {
                return FALSE;
            }
        }
        return TRUE;
    }
    if (g_str_equal(type, "panel") || g_str_equal(type, "group")) {
        JsonArray *children;
        gboolean is_group = g_str_equal(type, "group");
        if (!ui_read_array(control, "children", &children)) {
            return FALSE;
        }
        if (is_group && json_object_has_member(control, "layout") &&
            (!JSON_NODE_HOLDS_OBJECT(json_object_get_member(control, "layout")) ||
             !ui_layout_validate(json_object_get_object_member(control, "layout"), FALSE))) {
            return FALSE;
        }
        for (guint index = 0; index < json_array_get_length(children); index++) {
            JsonNode *child = json_array_get_element(children, index);
            if (!JSON_NODE_HOLDS_VALUE(child) ||
                json_node_get_value_type(child) != G_TYPE_STRING ||
                json_node_get_string(child) == NULL ||
                *json_node_get_string(child) == '\0') {
                return FALSE;
            }
        }
        return TRUE;
    }
    if (g_str_equal(type, "tabs")) {
        JsonArray *children;
        int selected_index;
        if (!ui_read_array(control, "children", &children)) {
            return FALSE;
        }
        guint length = json_array_get_length(children);
        if (length == 0 ||
            !ui_read_integer(control, "selectedIndex", &selected_index) ||
            selected_index < 0 || (guint) selected_index >= length) {
            return FALSE;
        }
        for (guint index = 0; index < length; index++) {
            JsonNode *child = json_array_get_element(children, index);
            if (!JSON_NODE_HOLDS_VALUE(child) ||
                json_node_get_value_type(child) != G_TYPE_STRING ||
                json_node_get_string(child) == NULL ||
                *json_node_get_string(child) == '\0') {
                return FALSE;
            }
        }
        if (json_object_has_member(control, "leading")) {
            JsonArray *leading;
            if (!ui_read_array(control, "leading", &leading)) {
                return FALSE;
            }
            for (guint index = 0; index < json_array_get_length(leading); index++) {
                JsonNode *child = json_array_get_element(leading, index);
                if (!JSON_NODE_HOLDS_VALUE(child) ||
                    json_node_get_value_type(child) != G_TYPE_STRING ||
                    json_node_get_string(child) == NULL ||
                    *json_node_get_string(child) == '\0') {
                    return FALSE;
                }
            }
        }
        return TRUE;
    }
    if (g_str_equal(type, "image") || g_str_equal(type, "wireframe")) {
        return TRUE;
    }
#if MARINO_CAP_GRAPHICS
    if (g_str_equal(type, "graphics")) {
        if (json_object_has_member(control, "scene")) {
            const char *scene = NULL;
            GError *path_error = NULL;
            char *normalized;
            if (!ui_read_string(control, "scene", &scene)) return FALSE;
            normalized = marino_resource_normalize(scene, &path_error);
            g_clear_error(&path_error);
            if (normalized == NULL) return FALSE;
            g_free(normalized);
        }
        return TRUE;
    }
#endif
    return FALSE;
}

static gboolean
visit_control(const char *id,
              JsonObject *controls,
              GHashTable *visited,
              GHashTable *visiting)
{
    if (id == NULL || *id == '\0' ||
        !json_object_has_member(controls, id) ||
        g_hash_table_contains(visiting, id) ||
        g_hash_table_contains(visited, id)) {
        return FALSE;
    }
    JsonNode *node = json_object_get_member(controls, id);
    if (!JSON_NODE_HOLDS_OBJECT(node)) {
        return FALSE;
    }
    JsonObject *control = json_node_get_object(node);
    if (!validate_control(control)) {
        return FALSE;
    }

    g_hash_table_add(visiting, (gpointer) id);
    const char *type;
    ui_read_string(control, "type", &type);
    if (g_str_equal(type, "scrollPanel") || g_str_equal(type, "panel") ||
        g_str_equal(type, "group") || g_str_equal(type, "dialog") ||
        g_str_equal(type, "tabs")) {
        JsonArray *children;
        ui_read_array(control, "children", &children);
        for (guint index = 0; index < json_array_get_length(children); index++) {
            const char *child_id = json_node_get_string(json_array_get_element(children, index));
            if (!visit_control(child_id, controls, visited, visiting)) {
                g_hash_table_remove(visiting, id);
                return FALSE;
            }
        }
        if (g_str_equal(type, "tabs") && json_object_has_member(control, "leading")) {
            JsonArray *leading;
            ui_read_array(control, "leading", &leading);
            for (guint index = 0; index < json_array_get_length(leading); index++) {
                const char *child_id =
                    json_node_get_string(json_array_get_element(leading, index));
                if (!visit_control(child_id, controls, visited, visiting)) {
                    g_hash_table_remove(visiting, id);
                    return FALSE;
                }
            }
        }
    }
    g_hash_table_remove(visiting, id);
    g_hash_table_add(visited, (gpointer) id);
    return TRUE;
}

static gboolean
validate_control_tree(JsonObject *controls, JsonArray *order)
{
    if (controls == NULL || order == NULL) {
        return FALSE;
    }
    GHashTable *visited = g_hash_table_new(g_str_hash, g_str_equal);
    GHashTable *visiting = g_hash_table_new(g_str_hash, g_str_equal);
    gboolean valid = TRUE;
    for (guint index = 0; index < json_array_get_length(order); index++) {
        JsonNode *node = json_array_get_element(order, index);
        if (!JSON_NODE_HOLDS_VALUE(node) ||
            json_node_get_value_type(node) != G_TYPE_STRING ||
            !visit_control(json_node_get_string(node), controls, visited, visiting)) {
            valid = FALSE;
            break;
        }
    }
    GList *ids = json_object_get_members(controls);
    for (GList *item = ids; valid && item != NULL; item = item->next) {
        if (g_hash_table_contains(visited, item->data)) {
            continue;
        }
        JsonObject *control = json_object_get_object_member(controls, item->data);
        const char *type = NULL;
        if (control == NULL ||
            !ui_read_string(control, "type", &type) ||
            !g_str_equal(type, "panel")) {
            continue;
        }
        if (!visit_control(item->data, controls, visited, visiting)) {
            valid = FALSE;
        }
    }
    for (GList *item = ids; valid && item != NULL; item = item->next) {
        valid = g_hash_table_contains(visited, item->data);
    }
    g_list_free(ids);
    g_hash_table_unref(visited);
    g_hash_table_unref(visiting);
    return valid;
}

static gboolean
validate_menus(JsonArray *menus)
{
    GHashTable *group_texts;
    gboolean valid = TRUE;
    guint menu_index;
    if (menus == NULL) {
        return FALSE;
    }
    group_texts = g_hash_table_new_full(
        g_str_hash, g_str_equal, g_free, (GDestroyNotify) g_hash_table_unref);
    for (menu_index = 0; valid && menu_index < json_array_get_length(menus); menu_index++) {
        JsonNode *menu_node = json_array_get_element(menus, menu_index);
        JsonObject *menu;
        const char *label;
        JsonArray *items;
        if (!JSON_NODE_HOLDS_OBJECT(menu_node)) {
            valid = FALSE;
            break;
        }
        menu = json_node_get_object(menu_node);
        if (!ui_read_string(menu, "label", &label) ||
            !ui_read_array(menu, "items", &items) ||
            !validate_menu_items(items, group_texts)) {
            valid = FALSE;
        }
    }
    g_hash_table_unref(group_texts);
    return valid;
}

static void
merge_json_object(JsonObject *target, JsonObject *source)
{
    GList *members = json_object_get_members(source);
    for (GList *member = members; member != NULL; member = member->next) {
        const char *key = member->data;
        if (g_str_equal(key, "includes") || g_str_equal(key, "scripts")) {
            continue;
        }
        JsonNode *value = json_object_get_member(source, key);
        JsonNode *existing = json_object_get_member(target, key);
        if (existing != NULL && value != NULL &&
            JSON_NODE_HOLDS_OBJECT(existing) && JSON_NODE_HOLDS_OBJECT(value)) {
            merge_json_object(json_node_get_object(existing), json_node_get_object(value));
            continue;
        }
        json_object_set_member(target, key, json_node_copy(value));
    }
    g_list_free(members);
}

static gboolean
script_listed(JsonArray *scripts, const char *path)
{
    for (guint index = 0; index < json_array_get_length(scripts); index++) {
        const char *existing = json_array_get_string_element(scripts, index);
        if (existing != NULL && g_str_equal(existing, path)) {
            return TRUE;
        }
    }
    return FALSE;
}

static gboolean
collect_merged_scripts(JsonArray *scripts, JsonObject *included)
{
    if (!json_object_has_member(included, "scripts")) {
        return TRUE;
    }
    JsonNode *node = json_object_get_member(included, "scripts");
    if (!JSON_NODE_HOLDS_ARRAY(node)) {
        return TRUE;
    }
    JsonArray *declared = json_node_get_array(node);
    for (guint index = 0; index < json_array_get_length(declared); index++) {
        const char *path = json_array_get_string_element(declared, index);
        if (path != NULL && !script_listed(scripts, path)) {
            json_array_add_string_element(scripts, path);
        }
    }
    return TRUE;
}

static gboolean
collect_declared_scripts(JsonArray *scripts,
                         JsonObject *source,
                         const char *base_path,
                         GError **error)
{
    if (!json_object_has_member(source, "scripts")) {
        return TRUE;
    }
    JsonNode *node = json_object_get_member(source, "scripts");
    if (!JSON_NODE_HOLDS_ARRAY(node)) {
        g_set_error(error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT,
                    "scripts must be an array");
        return FALSE;
    }
    JsonArray *declared = json_node_get_array(node);
    for (guint index = 0; index < json_array_get_length(declared); index++) {
        JsonNode *item = json_array_get_element(declared, index);
        if (!JSON_NODE_HOLDS_VALUE(item) ||
            json_node_get_value_type(item) != G_TYPE_STRING ||
            json_node_get_string(item) == NULL ||
            *json_node_get_string(item) == '\0') {
            g_set_error(error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT,
                        "scripts must contain non-empty paths");
            return FALSE;
        }
        char *resolved = marino_resource_resolve(
            base_path, json_node_get_string(item), error);
        if (resolved == NULL) {
            return FALSE;
        }
        const char *extension = strrchr(resolved, '.');
        if (extension == NULL || g_ascii_strcasecmp(extension, ".js") != 0) {
            g_set_error(error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT,
                        "Script files must be relative .js paths without parent segments.");
            g_free(resolved);
            return FALSE;
        }
        if (!script_listed(scripts, resolved)) {
            json_array_add_string_element(scripts, resolved);
        }
        g_free(resolved);
    }
    return TRUE;
}

static JsonObject *
load_configuration_file(const char *path, GHashTable *include_stack, GError **error)
{
    char *full_path = marino_resource_normalize(path, error);
    if (full_path == NULL) {
        return NULL;
    }
    if (g_hash_table_contains(include_stack, full_path)) {
        g_set_error(error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT,
                    "Configuration include cycle at %s", full_path);
        g_free(full_path);
        return NULL;
    }
    g_hash_table_add(include_stack, g_strdup(full_path));

    char *text = NULL;
    gsize length = 0;
    JsonParser *parser = NULL;
    JsonObject *merged = NULL;
    JsonArray *scripts = NULL;
    text = marino_resource_read(full_path, &length, error);
    if (text == NULL) {
        goto fail;
    }
    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, text, (gssize)length, error)) {
        goto fail;
    }
    g_clear_pointer(&text, g_free);

    JsonNode *root_node = json_parser_get_root(parser);
    if (!JSON_NODE_HOLDS_OBJECT(root_node)) {
        g_set_error(error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT,
                    "Configuration %s must contain a JSON object", full_path);
        goto fail;
    }

    JsonObject *source = json_node_get_object(root_node);
    merged = json_object_new();
    scripts = json_array_new();
    if (!collect_declared_scripts(scripts, source, full_path, error)) {
        goto fail;
    }
    if (json_object_has_member(source, "includes")) {
        JsonNode *includes_node = json_object_get_member(source, "includes");
        if (!JSON_NODE_HOLDS_ARRAY(includes_node)) {
            g_set_error(error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT,
                        "includes must be an array");
            goto fail;
        }
        JsonArray *includes = json_node_get_array(includes_node);
        for (guint index = 0; index < json_array_get_length(includes); index++) {
            JsonNode *include_node = json_array_get_element(includes, index);
            if (!JSON_NODE_HOLDS_VALUE(include_node) ||
                json_node_get_value_type(include_node) != G_TYPE_STRING ||
                json_node_get_string(include_node) == NULL ||
                *json_node_get_string(include_node) == '\0') {
                g_set_error(error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT,
                            "includes must contain non-empty paths");
                goto fail;
            }
            char *include_path = marino_resource_resolve(
                full_path, json_node_get_string(include_node), error);
            if (include_path == NULL) {
                goto fail;
            }
            JsonObject *included = load_configuration_file(include_path, include_stack, error);
            g_free(include_path);
            if (included == NULL) {
                goto fail;
            }
            collect_merged_scripts(scripts, included);
            merge_json_object(merged, included);
            json_object_unref(included);
        }
    }

    merge_json_object(merged, source);
    json_object_set_array_member(merged, "scripts", scripts);
    scripts = NULL;
    g_hash_table_remove(include_stack, full_path);
    g_free(full_path);
    g_object_unref(parser);
    return merged;

fail:
    g_hash_table_remove(include_stack, full_path);
    g_free(full_path);
    g_free(text);
    if (parser != NULL) {
        g_object_unref(parser);
    }
    if (scripts != NULL) {
        g_object_ref_sink(scripts);
        json_array_unref(scripts);
    }
    if (merged != NULL) {
        json_object_unref(merged);
    }
    return NULL;
}

static JsonObject *
clone_json_object(JsonObject *source)
{
    JsonNode *node = json_node_new(JSON_NODE_OBJECT);
    json_node_set_object(node, source);
    JsonGenerator *generator = json_generator_new();
    json_generator_set_root(generator, node);
    gsize length = 0;
    char *text = json_generator_to_data(generator, &length);
    g_object_unref(generator);
    json_node_free(node);

    JsonParser *parser = json_parser_new();
    GError *error = NULL;
    if (!json_parser_load_from_data(parser, text, (gssize) length, &error)) {
        g_clear_error(&error);
        g_free(text);
        g_object_unref(parser);
        return NULL;
    }
    g_free(text);
    JsonObject *copy = json_object_ref(json_node_get_object(json_parser_get_root(parser)));
    g_object_unref(parser);
    return copy;
}

static gboolean
json_node_nonempty_string(JsonNode *node, const char **value)
{
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node) ||
        json_node_get_value_type(node) != G_TYPE_STRING) {
        return FALSE;
    }
    const char *text = json_node_get_string(node);
    if (text == NULL || *text == '\0') {
        return FALSE;
    }
    *value = text;
    return TRUE;
}

static gboolean register_control(JsonObject *flat, const char *id, JsonObject *spec);

/* Turn inline child objects into ids. A missing list is left alone. */
static gboolean
flatten_control_list(JsonObject *flat, JsonObject *spec, const char *member)
{
    if (!json_object_has_member(spec, member)) {
        return TRUE;
    }
    JsonNode *children_node = json_object_get_member(spec, member);
    if (!JSON_NODE_HOLDS_ARRAY(children_node)) {
        return FALSE;
    }
    JsonArray *children = json_node_get_array(children_node);
    JsonArray *child_ids = json_array_new();
    for (guint index = 0; index < json_array_get_length(children); index++) {
        JsonNode *child = json_array_get_element(children, index);
        const char *child_id = NULL;
        if (json_node_nonempty_string(child, &child_id)) {
            json_array_add_string_element(child_ids, child_id);
            continue;
        }
        if (!JSON_NODE_HOLDS_OBJECT(child)) {
            json_array_unref(child_ids);
            return FALSE;
        }
        JsonObject *nested = clone_json_object(json_node_get_object(child));
        if (nested == NULL || !ui_read_string(nested, "id", &child_id)) {
            if (nested != NULL) {
                json_object_unref(nested);
            }
            json_array_unref(child_ids);
            return FALSE;
        }
        char *owned_id = g_strdup(child_id);
        if (!register_control(flat, owned_id, nested)) {
            g_free(owned_id);
            json_array_unref(child_ids);
            return FALSE;
        }
        json_array_add_string_element(child_ids, owned_id);
        g_free(owned_id);
    }
    json_object_set_array_member(spec, member, child_ids);
    return TRUE;
}

static gboolean
register_control(JsonObject *flat, const char *id, JsonObject *spec)
{
    if (id == NULL || *id == '\0' || spec == NULL) {
        if (spec != NULL) {
            json_object_unref(spec);
        }
        return FALSE;
    }
    if (json_object_has_member(spec, "id")) {
        const char *declared = NULL;
        if (!ui_read_string(spec, "id", &declared) || !g_str_equal(declared, id)) {
            json_object_unref(spec);
            return FALSE;
        }
        json_object_remove_member(spec, "id");
    }
    if (!flatten_control_list(flat, spec, "children") ||
        !flatten_control_list(flat, spec, "leading")) {
        json_object_unref(spec);
        return FALSE;
    }
    if (json_object_has_member(flat, id)) {
        json_object_unref(spec);
        return FALSE;
    }
    json_object_set_object_member(flat, id, spec);
    return TRUE;
}

static gboolean
normalize_control_tree(JsonObject *ui)
{
    if (!json_object_has_member(ui, "window") ||
        !JSON_NODE_HOLDS_OBJECT(json_object_get_member(ui, "window"))) {
        return FALSE;
    }
    JsonObject *window = json_object_get_object_member(ui, "window");
    if (!json_object_has_member(window, "layout") ||
        !JSON_NODE_HOLDS_OBJECT(json_object_get_member(window, "layout"))) {
        return FALSE;
    }
    JsonObject *layout = json_object_get_object_member(window, "layout");
    JsonArray *order = NULL;
    if (!ui_read_array(layout, "children", &order)) {
        return FALSE;
    }
    if (json_object_has_member(ui, "controls") &&
        !JSON_NODE_HOLDS_OBJECT(json_object_get_member(ui, "controls"))) {
        return FALSE;
    }

    JsonObject *flat = json_object_new();
    if (json_object_has_member(ui, "controls")) {
        JsonObject *controls = json_object_get_object_member(ui, "controls");
        GList *ids = json_object_get_members(controls);
        gboolean registered = TRUE;
        for (GList *item = ids; registered && item != NULL; item = item->next) {
            JsonNode *node = json_object_get_member(controls, item->data);
            if (!JSON_NODE_HOLDS_OBJECT(node)) {
                registered = FALSE;
                break;
            }
            JsonObject *spec = clone_json_object(json_node_get_object(node));
            if (spec == NULL || !register_control(flat, item->data, spec)) {
                registered = FALSE;
            }
        }
        g_list_free(ids);
        if (!registered) {
            json_object_unref(flat);
            return FALSE;
        }
    }

    JsonArray *normalized = json_array_new();
    for (guint index = 0; index < json_array_get_length(order); index++) {
        JsonNode *child = json_array_get_element(order, index);
        const char *id = NULL;
        if (json_node_nonempty_string(child, &id)) {
            json_array_add_string_element(normalized, id);
            continue;
        }
        if (!JSON_NODE_HOLDS_OBJECT(child)) {
            json_array_unref(normalized);
            json_object_unref(flat);
            return FALSE;
        }
        JsonObject *spec = clone_json_object(json_node_get_object(child));
        if (spec == NULL || !ui_read_string(spec, "id", &id)) {
            if (spec != NULL) {
                json_object_unref(spec);
            }
            json_array_unref(normalized);
            json_object_unref(flat);
            return FALSE;
        }
        char *owned_id = g_strdup(id);
        if (!register_control(flat, owned_id, spec)) {
            g_free(owned_id);
            json_array_unref(normalized);
            json_object_unref(flat);
            return FALSE;
        }
        json_array_add_string_element(normalized, owned_id);
        g_free(owned_id);
    }
    json_object_set_array_member(layout, "children", normalized);
    json_object_set_object_member(ui, "controls", flat);
    return TRUE;
}

JsonObject *
ui_config_load(const char *path, GError **error)
{
    GHashTable *include_stack = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    JsonObject *root = load_configuration_file(path, include_stack, error);
    g_hash_table_unref(include_stack);
    return root;
}

static gboolean
ui_orientation_is_valid(JsonObject *window)
{
    const char *value;
    if (!json_object_has_member(window, "orientation")) {
        return TRUE;
    }
    if (!ui_read_string(window, "orientation", &value)) {
        return FALSE;
    }
    return strcmp(value, "landscape") == 0 || strcmp(value, "portrait") == 0;
}

gboolean
ui_config_validate(JsonObject *root,
                   const char **title,
                   int *width,
                   int *height,
                   JsonArray **menus,
                   JsonObject **controls,
                   JsonArray **order)
{
    if (root == NULL || !json_object_has_member(root, "ui")) {
        return FALSE;
    }
    JsonNode *ui_node = json_object_get_member(root, "ui");
    if (!JSON_NODE_HOLDS_OBJECT(ui_node)) {
        return FALSE;
    }
    JsonObject *ui = json_node_get_object(ui_node);
    if (!json_object_has_member(ui, "window") ||
        !JSON_NODE_HOLDS_OBJECT(json_object_get_member(ui, "window"))) {
        return FALSE;
    }
    JsonObject *window = json_object_get_object_member(ui, "window");
    if (!json_object_has_member(window, "layout") ||
        !JSON_NODE_HOLDS_OBJECT(json_object_get_member(window, "layout"))) {
        return FALSE;
    }
    JsonObject *layout = json_object_get_object_member(window, "layout");
    const char *layout_type;
    gboolean fullscreen;
    gboolean status_bar;
    if (!ui_read_string(layout, "type", &layout_type) ||
        !ui_layout_validate(layout, TRUE) ||
        !ui_read_string(window, "title", title) ||
        !ui_read_integer(window, "width", width) || *width <= 0 ||
        !ui_read_integer(window, "height", height) || *height <= 0 ||
        (json_object_has_member(window, "fullscreen") &&
         !ui_read_boolean(window, "fullscreen", &fullscreen)) ||
        (json_object_has_member(window, "status") &&
         !ui_read_boolean(window, "status", &status_bar)) ||
        !ui_orientation_is_valid(window) ||
        !ui_read_array(ui, "menus", menus) ||
        !normalize_control_tree(ui) ||
        !ui_read_array(layout, "children", order)) {
        return FALSE;
    }
    if (!color_member_is_valid(window, "backgroundColor") ||
        !color_member_is_valid(window, "foregroundColor") ||
        !splash_is_valid(ui)) {
        return FALSE;
    }
    if (json_object_has_member(ui, "theme")) {
        JsonNode *theme_node = json_object_get_member(ui, "theme");
        if (!JSON_NODE_HOLDS_OBJECT(theme_node)) {
            return FALSE;
        }
        JsonObject *theme = json_node_get_object(theme_node);
        if (!color_member_is_valid(theme, "backgroundColor") ||
            !color_member_is_valid(theme, "foregroundColor")) {
            return FALSE;
        }
    }
    *controls = json_object_get_object_member(ui, "controls");
    return validate_menus(*menus) && validate_control_tree(*controls, *order);
}
