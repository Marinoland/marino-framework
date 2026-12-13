#ifndef MARINO_WORKSPACE_CLIENT_H
#define MARINO_WORKSPACE_CLIENT_H

#include <gtk/gtk.h>
#include <JavaScriptCore/JavaScript.h>

typedef struct _WorkspaceClient WorkspaceClient;

WorkspaceClient *workspace_client_new(JSGlobalContextRef context);
void workspace_client_set_window(WorkspaceClient *client, GtkWindow *window);
JSObjectRef workspace_client_js_object(WorkspaceClient *client);
void workspace_client_free(WorkspaceClient *client);

#endif
