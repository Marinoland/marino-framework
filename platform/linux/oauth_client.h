#ifndef ALLWHITHER_OAUTH_CLIENT_H
#define ALLWHITHER_OAUTH_CLIENT_H

#include <JavaScriptCore/JavaScript.h>

typedef struct _OauthClient OauthClient;

OauthClient *oauth_client_new(JSGlobalContextRef context);
JSObjectRef oauth_client_js_object(OauthClient *client);
void oauth_client_free(OauthClient *client);
void oauth_client_deliver(OauthClient *client, const char *uri);

#endif
