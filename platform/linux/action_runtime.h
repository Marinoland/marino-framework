#ifndef MARINO_ACTION_RUNTIME_H
#define MARINO_ACTION_RUNTIME_H

#include <gtk/gtk.h>

typedef struct _JsonObject JsonObject;
typedef struct _JsonArray JsonArray;

typedef struct _ActionRuntime ActionRuntime;

ActionRuntime *action_runtime_new(JsonObject *controls,
                                 JsonArray *scripts,
                                 JsonArray *menus,
                                 GtkWidget *status,
                                 GError **error);
void action_runtime_register(ActionRuntime *runtime,
                             const char *control_id,
                             GtkWidget *widget);
void action_runtime_register_menu_group(ActionRuntime *runtime,
                                        const char *group,
                                        GSimpleAction *action);
void action_runtime_register_menu_item(ActionRuntime *runtime,
                                       const char *text,
                                       GSimpleAction *action);
void action_runtime_set_menu_choice(ActionRuntime *runtime,
                                    const char *group,
                                    const char *text);
void action_runtime_set_menu_enabled(ActionRuntime *runtime,
                                     const char *text,
                                     gboolean enabled);
void action_runtime_invoke(ActionRuntime *runtime,
                           const char *control_id,
                           const char *event_type);
/* Reports a list reorder gesture. place "start" returns whether the action
 * allowed the drag. Other places return the action value and ignore it. */
gboolean action_runtime_reorder(ActionRuntime *runtime,
                                const char *control_id,
                                int from_index,
                                int index,
                                const char *place);
/* Reports the row under a context click. index is -1 when the pointer is
 * not on a row, which means the project root for the file list. */
void action_runtime_context(ActionRuntime *runtime,
                            const char *control_id,
                            int index);
void action_runtime_invoke_action(ActionRuntime *runtime,
                                  const char *function);
gboolean action_runtime_is_updating(const ActionRuntime *runtime);
void action_runtime_set_quiet(ActionRuntime *runtime, gboolean quiet);
/* Remember whether a text control receives plain editor keys while vi keys
 * are off. enabled adds the id; FALSE removes it. */
void action_runtime_set_plain_keys(ActionRuntime *runtime,
                                   const char *control_id,
                                   gboolean enabled);
void action_runtime_set_window(ActionRuntime *runtime,
                               GtkWindow *window);
GtkWindow *action_runtime_window(const ActionRuntime *runtime);
void action_runtime_set_container(ActionRuntime *runtime,
                                  GtkWidget *container,
                                  gboolean centered);
void action_runtime_notify_ready(ActionRuntime *runtime);
void action_runtime_deliver_oauth(ActionRuntime *runtime, const char *uri);
void action_runtime_free(gpointer runtime);

#endif
