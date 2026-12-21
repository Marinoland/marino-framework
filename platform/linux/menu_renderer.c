#include "menu_renderer.h"

#include "control_renderer.h"

typedef struct {
    GtkWidget *status;
    ActionRuntime *runtime;
    char *message;
    char *function;
} MenuBinding;

typedef struct {
    char *message;
    char *function;
} MenuLeaf;

typedef struct {
    ActionRuntime *runtime;
    GtkWidget *status;
    GHashTable *items;
    char *detailed_action;
} MenuGroup;

typedef struct {
    GtkApplication *application;
    ActionRuntime *runtime;
    GtkWidget *status;
    guint item_count;
    guint group_count;
    GHashTable *groups;
} MenuBuild;

static void
free_menu_binding(gpointer user_data, GClosure *closure)
{
    (void) closure;
    MenuBinding *binding = user_data;
    g_free(binding->message);
    g_free(binding->function);
    g_free(binding);
}

static void
free_menu_leaf(gpointer data)
{
    MenuLeaf *leaf = data;
    g_free(leaf->message);
    g_free(leaf->function);
    g_free(leaf);
}

static void
free_menu_group(gpointer data)
{
    MenuGroup *group = data;
    g_hash_table_unref(group->items);
    g_free(group->detailed_action);
    g_free(group);
}

static void
run_menu_action(GtkWidget *status, ActionRuntime *runtime,
                const char *message, const char *function)
{
    if (message != NULL) {
        control_renderer_set_status(status, message);
    }
    if (function != NULL && function[0] != '\0') {
        action_runtime_invoke_action(runtime, function);
    }
}

static void
on_menu_activated(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    (void) action;
    (void) parameter;
    MenuBinding *binding = user_data;
    run_menu_action(binding->status, binding->runtime, binding->message, binding->function);
}

static void
on_group_activated(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    MenuGroup *group = user_data;
    const char *text = parameter != NULL ? g_variant_get_string(parameter, NULL) : "";
    MenuLeaf *leaf;
    if (parameter != NULL) {
        g_simple_action_set_state(action, parameter);
    }
    leaf = g_hash_table_lookup(group->items, text);
    if (leaf == NULL) return;
    run_menu_action(group->status, group->runtime, leaf->message, leaf->function);
}

static MenuGroup *
menu_group_get(MenuBuild *build, const char *name)
{
    MenuGroup *group = g_hash_table_lookup(build->groups, name);
    char *action_name;
    GSimpleAction *action;
    if (group != NULL) return group;
    group = g_new0(MenuGroup, 1);
    group->runtime = build->runtime;
    group->status = build->status;
    group->items = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, free_menu_leaf);
    action_name = g_strdup_printf("menu-group-%u", build->group_count++);
    group->detailed_action = g_strdup_printf("app.%s", action_name);
    action = g_simple_action_new_stateful(
        action_name, G_VARIANT_TYPE_STRING, g_variant_new_string(""));
    g_signal_connect(action, "activate", G_CALLBACK(on_group_activated), group);
    g_action_map_add_action(G_ACTION_MAP(build->application), G_ACTION(action));
    g_object_set_data_full(G_OBJECT(action), "marino-menu-group", group, free_menu_group);
    action_runtime_register_menu_group(build->runtime, name, action);
    g_hash_table_insert(build->groups, g_strdup(name), group);
    g_object_unref(action);
    g_free(action_name);
    return group;
}

static void
append_leaf(GMenu *menu, MenuBuild *build, const char *text,
            const char *message, const char *function, const char *group_name)
{
    if (group_name != NULL && group_name[0] != '\0') {
        MenuGroup *group = menu_group_get(build, group_name);
        MenuLeaf *leaf = g_new0(MenuLeaf, 1);
        GMenuItem *menu_item;
        leaf->message = g_strdup(message);
        leaf->function = function != NULL ? g_strdup(function) : NULL;
        g_hash_table_insert(group->items, g_strdup(text), leaf);
        menu_item = g_menu_item_new(text, NULL);
        g_menu_item_set_action_and_target_value(
            menu_item, group->detailed_action, g_variant_new_string(text));
        g_menu_append_item(menu, menu_item);
        g_object_unref(menu_item);
        return;
    }

    {
        char *action_name = g_strdup_printf("menu-item-%u", build->item_count++);
        char *detailed_action = g_strdup_printf("app.%s", action_name);
        GSimpleAction *action = g_simple_action_new(action_name, NULL);
        MenuBinding *binding = g_new0(MenuBinding, 1);
        GMenuItem *menu_item = g_menu_item_new(text, detailed_action);
        binding->status = build->status;
        binding->runtime = build->runtime;
        binding->message = g_strdup(message);
        binding->function = function != NULL ? g_strdup(function) : NULL;
        g_signal_connect_data(action, "activate", G_CALLBACK(on_menu_activated),
                              binding, free_menu_binding, 0);
        g_action_map_add_action(G_ACTION_MAP(build->application), G_ACTION(action));
        action_runtime_register_menu_item(build->runtime, text, action);
        g_menu_append_item(menu, menu_item);
        g_object_unref(menu_item);
        g_object_unref(action);
        g_free(action_name);
        g_free(detailed_action);
    }
}

static void
append_items(GMenu *menu, JsonArray *items, MenuBuild *build)
{
    guint index;
    for (index = 0; index < json_array_get_length(items); index++) {
        JsonObject *item = json_node_get_object(json_array_get_element(items, index));
        const char *text = json_object_get_string_member(item, "text");
        if (json_object_has_member(item, "items")) {
            JsonArray *children = json_object_get_array_member(item, "items");
            GMenu *submenu = g_menu_new();
            GMenuItem *parent = g_menu_item_new(text, NULL);
            append_items(submenu, children, build);
            g_menu_item_set_submenu(parent, G_MENU_MODEL(submenu));
            g_menu_append_item(menu, parent);
            g_object_unref(parent);
            g_object_unref(submenu);
            continue;
        }
        {
            const char *message = json_object_get_string_member(item, "message");
            const char *function = NULL;
            const char *group_name = NULL;
            if (json_object_has_member(item, "action")) {
                JsonObject *action = json_object_get_object_member(item, "action");
                function = json_object_get_string_member(action, "function");
            }
            if (json_object_has_member(item, "group")) {
                group_name = json_object_get_string_member(item, "group");
            }
            append_leaf(menu, build, text, message, function, group_name);
        }
    }
}

GtkWidget *
menu_renderer_create(GtkApplication *application, JsonArray *menus,
                     GtkWidget *status, ActionRuntime *runtime)
{
    MenuBuild build;
    GMenu *menu_bar = g_menu_new();
    guint menu_index;
    GtkWidget *widget;
    build.application = application;
    build.runtime = runtime;
    build.status = status;
    build.item_count = 0;
    build.group_count = 0;
    build.groups = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    for (menu_index = 0; menu_index < json_array_get_length(menus); menu_index++) {
        JsonObject *menu = json_node_get_object(json_array_get_element(menus, menu_index));
        const char *label = json_object_get_string_member(menu, "label");
        JsonArray *items = json_object_get_array_member(menu, "items");
        GMenu *submenu = g_menu_new();
        GMenuItem *top_level = g_menu_item_new(label, NULL);
        append_items(submenu, items, &build);
        g_menu_item_set_submenu(top_level, G_MENU_MODEL(submenu));
        g_menu_append_item(menu_bar, top_level);
        g_object_unref(top_level);
        g_object_unref(submenu);
    }
    g_hash_table_unref(build.groups);
    widget = gtk_popover_menu_bar_new_from_model(G_MENU_MODEL(menu_bar));
    g_object_unref(menu_bar);
    return widget;
}
