#include "oauth_client.h"

#include "application_desktop.h"

#include <gio/gio.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    OauthClient *client;
    JSObjectRef resolve;
    JSObjectRef reject;
    char *text;
    gboolean settled;
    gboolean resolve_null;
    guint idle_id;
} OauthCall;

struct _OauthClient {
    JSGlobalContextRef context;
    JSObjectRef object;
    GSocket *socket;
    GSource *accept_source;
    guint timeout_id;
    OauthCall *pending;
    GSList *calls;
    char *app_redirect;
    gboolean disposed;
};

static char *
js_copy(JSContextRef context, JSValueRef value)
{
    JSStringRef string = JSValueToStringCopy(context, value, NULL);
    if (string == NULL) return g_strdup("");
    size_t size = JSStringGetMaximumUTF8CStringSize(string);
    char *result = g_malloc(size);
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
set_utf8(JSContextRef context, JSObjectRef object, const char *name, const char *text)
{
    JSStringRef property = JSStringCreateWithUTF8CString(name);
    JSObjectSetProperty(context, object, property, js_utf8(context, text),
                        kJSPropertyAttributeNone, NULL);
    JSStringRelease(property);
}

static void
drop_call(OauthCall *call)
{
    if (call == NULL) return;
    if (call->idle_id != 0) {
        g_source_remove(call->idle_id);
        call->idle_id = 0;
    }
    if (call->client->pending == call) call->client->pending = NULL;
    call->client->calls = g_slist_remove(call->client->calls, call);
    if (call->resolve != NULL) {
        JSValueUnprotect(call->client->context, call->resolve);
    }
    if (call->reject != NULL) {
        JSValueUnprotect(call->client->context, call->reject);
    }
    g_free(call->text);
    g_free(call);
}

static void
finish_call(OauthCall *call, gboolean ok, JSValueRef value, const char *error)
{
    if (call == NULL || call->settled) return;
    call->settled = TRUE;
    if (!call->client->disposed) {
        JSValueRef argument = ok ? value : js_utf8(call->client->context, error);
        JSObjectRef function = ok ? call->resolve : call->reject;
        JSValueRef exception = NULL;
        if (function != NULL) {
            JSObjectCallAsFunction(call->client->context, function, NULL, 1, &argument, &exception);
        }
    }
    drop_call(call);
}

static JSObjectRef
make_call(OauthClient *client, OauthCall **call_out, JSValueRef *exception)
{
    JSObjectRef resolve = NULL;
    JSObjectRef reject = NULL;
    JSObjectRef promise = JSObjectMakeDeferredPromise(client->context, &resolve, &reject, exception);
    if (promise == NULL || resolve == NULL || reject == NULL) return NULL;
    OauthCall *call = g_new0(OauthCall, 1);
    call->client = client;
    call->resolve = resolve;
    call->reject = reject;
    JSValueProtect(client->context, resolve);
    JSValueProtect(client->context, reject);
    client->calls = g_slist_prepend(client->calls, call);
    *call_out = call;
    return promise;
}

static char *
base64url(const unsigned char *bytes, size_t length)
{
    const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t out_length = 4 * ((length + 2) / 3);
    char *out = g_malloc(out_length + 1);
    size_t index = 0;
    size_t cursor = 0;
    while (index + 3 <= length) {
        unsigned value = (bytes[index] << 16) | (bytes[index + 1] << 8) | bytes[index + 2];
        out[cursor++] = table[(value >> 18) & 63];
        out[cursor++] = table[(value >> 12) & 63];
        out[cursor++] = table[(value >> 6) & 63];
        out[cursor++] = table[value & 63];
        index += 3;
    }
    if (index < length) {
        unsigned value = bytes[index] << 16;
        if (index + 1 < length) value |= bytes[index + 1] << 8;
        out[cursor++] = table[(value >> 18) & 63];
        out[cursor++] = table[(value >> 12) & 63];
        if (index + 1 < length) out[cursor++] = table[(value >> 6) & 63];
    }
    while (cursor > 0 && out[cursor - 1] == '=') cursor -= 1;
    for (index = 0; index < cursor; index++) {
        if (out[index] == '+') out[index] = '-';
        else if (out[index] == '/') out[index] = '_';
    }
    out[cursor] = '\0';
    return out;
}

static void
close_listener(OauthClient *client)
{
    if (client->timeout_id != 0) {
        g_source_remove(client->timeout_id);
        client->timeout_id = 0;
    }
    if (client->accept_source != NULL) {
        g_source_destroy(client->accept_source);
        g_source_unref(client->accept_source);
        client->accept_source = NULL;
    }
    if (client->socket != NULL) {
        g_socket_close(client->socket, NULL);
        g_object_unref(client->socket);
        client->socket = NULL;
    }
}

static char *query_value(const char *request, const char *key);

static char *
parameter_value(const char *uri, const char *key)
{
    if (uri == NULL) return NULL;
    char *value = query_value(uri, key);
    if (value != NULL && value[0] != '\0') return value;
    g_free(value);
    const char *hash = uri != NULL ? strchr(uri, '#') : NULL;
    if (hash == NULL || hash[1] == '\0') return NULL;
    char *synthetic = g_strconcat("?", hash + 1, NULL);
    value = query_value(synthetic, key);
    g_free(synthetic);
    return value;
}

static char *
query_value(const char *request, const char *key)
{
    const char *line_end = strstr(request, "\r\n");
    size_t line_length = line_end != NULL ? (size_t) (line_end - request) : strlen(request);
    char *line = g_strndup(request, line_length);
    char *question = strchr(line, '?');
    char *value = NULL;
    if (question != NULL) {
        char *query = question + 1;
        char *space = strchr(query, ' ');
        if (space != NULL) *space = '\0';
        char *cursor = query;
        size_t key_length = strlen(key);
        while (cursor != NULL && *cursor != '\0') {
            char *amp = strchr(cursor, '&');
            if (amp != NULL) *amp = '\0';
            if (strncmp(cursor, key, key_length) == 0 && cursor[key_length] == '=') {
                value = g_uri_unescape_string(cursor + key_length + 1, NULL);
                break;
            }
            cursor = amp != NULL ? amp + 1 : NULL;
        }
    }
    g_free(line);
    return value;
}

static void
reject_pending(OauthClient *client, const char *message)
{
    OauthCall *call = client->pending;
    client->pending = NULL;
    close_listener(client);
    if (call != NULL) finish_call(call, FALSE, NULL, message);
}

static gboolean
on_timeout(gpointer data)
{
    OauthClient *client = data;
    client->timeout_id = 0;
    reject_pending(client, "Google sign-in was canceled or timed out.");
    return G_SOURCE_REMOVE;
}

static gboolean
on_accept(GSocket *socket, GIOCondition condition, gpointer data)
{
    OauthClient *client = data;
    (void) socket;
    (void) condition;
    GError *error = NULL;
    GSocket *accepted = g_socket_accept(client->socket, NULL, &error);
    if (accepted == NULL) {
        g_clear_error(&error);
        reject_pending(client, "Google sign-in was canceled or timed out.");
        return G_SOURCE_REMOVE;
    }
    GSocketAddress *remote = g_socket_get_remote_address(accepted, NULL);
    gboolean loopback = FALSE;
    if (G_IS_INET_SOCKET_ADDRESS(remote)) {
        loopback = g_inet_address_get_is_loopback(
            g_inet_socket_address_get_address(G_INET_SOCKET_ADDRESS(remote)));
    }
    g_clear_object(&remote);
    if (!loopback) {
        g_object_unref(accepted);
        reject_pending(client, "Google sign-in was canceled or timed out.");
        return G_SOURCE_REMOVE;
    }
    char buffer[8192];
    g_socket_set_timeout(accepted, 10);
    gssize count = g_socket_receive(accepted, buffer, sizeof(buffer) - 1, NULL, NULL);
    if (count < 0) count = 0;
    buffer[count] = '\0';
    char *code = parameter_value(buffer, "code");
    char *state = parameter_value(buffer, "state");
    char *oauth_error = parameter_value(buffer, "error");
    char *picked = parameter_value(buffer, "picked_file_ids");
    const char *page = "<!DOCTYPE html><html><body><p>Key Viper is signed in. You can close this window.</p></body></html>";
    char *response = g_strdup_printf(
        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: %zu\r\n\r\n%s",
        strlen(page), page);
    g_socket_send(accepted, response, strlen(response), NULL, NULL);
    g_free(response);
    g_socket_close(accepted, NULL);
    g_object_unref(accepted);
    OauthCall *call = client->pending;
    client->pending = NULL;
    close_listener(client);
    if (call != NULL && !client->disposed) {
        JSObjectRef result = JSObjectMake(client->context, NULL, NULL);
        set_utf8(client->context, result, "code", code != NULL ? code : "");
        set_utf8(client->context, result, "state", state != NULL ? state : "");
        set_utf8(client->context, result, "error", oauth_error != NULL ? oauth_error : "");
        set_utf8(client->context, result, "pickedFileIds", picked != NULL ? picked : "");
        finish_call(call, TRUE, result, NULL);
    } else if (call != NULL) {
        drop_call(call);
    }
    g_free(code);
    g_free(state);
    g_free(oauth_error);
    g_free(picked);
    return G_SOURCE_REMOVE;
}

static void
complete_redirect(OauthClient *client, const char *uri)
{
    if (client == NULL || client->pending == NULL || uri == NULL) return;
    char *code = parameter_value(uri, "code");
    char *state = parameter_value(uri, "state");
    char *oauth_error = parameter_value(uri, "error");
    char *picked = parameter_value(uri, "picked_file_ids");
    OauthCall *call = client->pending;
    client->pending = NULL;
    close_listener(client);
    if (call != NULL && !client->disposed) {
        JSObjectRef result = JSObjectMake(client->context, NULL, NULL);
        set_utf8(client->context, result, "code", code != NULL ? code : "");
        set_utf8(client->context, result, "state", state != NULL ? state : "");
        set_utf8(client->context, result, "error", oauth_error != NULL ? oauth_error : "");
        set_utf8(client->context, result, "pickedFileIds", picked != NULL ? picked : "");
        finish_call(call, TRUE, result, NULL);
    } else if (call != NULL) {
        drop_call(call);
    }
    g_free(code);
    g_free(state);
    g_free(oauth_error);
    g_free(picked);
}

void
oauth_client_deliver(OauthClient *client, const char *uri)
{
    if (client == NULL || uri == NULL || client->app_redirect == NULL || client->pending == NULL) {
        return;
    }
    const char *separator = strchr(client->app_redirect, ':');
    if (separator == NULL) return;
    size_t scheme_length = (size_t) (separator - client->app_redirect);
    if (strncmp(uri, client->app_redirect, scheme_length) != 0 || uri[scheme_length] != ':') {
        return;
    }
    complete_redirect(client, uri);
}

static gboolean
resolve_text(gpointer data)
{
    OauthCall *call = data;
    call->idle_id = 0;
    if (call->client->disposed) {
        drop_call(call);
        return G_SOURCE_REMOVE;
    }
    JSValueRef value = call->resolve_null
        ? JSValueMakeNull(call->client->context)
        : js_utf8(call->client->context, call->text != NULL ? call->text : "");
    finish_call(call, TRUE, value, NULL);
    return G_SOURCE_REMOVE;
}

static gboolean
reject_text(gpointer data)
{
    OauthCall *call = data;
    call->idle_id = 0;
    if (call->client->disposed) {
        drop_call(call);
        return G_SOURCE_REMOVE;
    }
    finish_call(call, FALSE, NULL, call->text != NULL ? call->text : "Google sign-in failed.");
    return G_SOURCE_REMOVE;
}

static void
reject_later(OauthCall *call, const char *message)
{
    if (call == NULL || call->settled) return;
    g_free(call->text);
    call->text = g_strdup(message != NULL ? message : "Google sign-in failed.");
    if (call->idle_id != 0) g_source_remove(call->idle_id);
    call->idle_id = g_idle_add(reject_text, call);
}

static JSValueRef
oauth_random(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
             size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    (void) exception;
    OauthClient *client = JSObjectGetPrivate(this_object);
    (void) client;
    int count = 32;
    if (argument_count > 0 && JSValueIsNumber(context, arguments[0])) {
        count = (int) JSValueToNumber(context, arguments[0], NULL);
    }
    if (count < 32) count = 32;
    if (count > 64) count = 64;
    unsigned char bytes[64];
    FILE *file = fopen("/dev/urandom", "rb");
    if (file == NULL || fread(bytes, 1, (size_t) count, file) != (size_t) count) {
        if (file != NULL) fclose(file);
        return JSValueMakeUndefined(context);
    }
    fclose(file);
    char *encoded = base64url(bytes, (size_t) count);
    JSValueRef value = js_utf8(context, encoded);
    g_free(encoded);
    return value;
}

static JSValueRef
oauth_begin(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
            size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    (void) argument_count;
    (void) arguments;
    OauthClient *client = JSObjectGetPrivate(this_object);
    OauthCall *call = NULL;
    JSObjectRef promise = make_call(client, &call, exception);
    if (promise == NULL) return JSValueMakeUndefined(context);
    if (client->pending != NULL) {
        reject_later(client->pending, "Google sign-in was canceled or timed out.");
        client->pending = NULL;
    }
    close_listener(client);
    char *requested = NULL;
    if (argument_count > 0 && JSValueIsString(context, arguments[0])) {
        requested = js_copy(context, arguments[0]);
    }
    gboolean custom_scheme = requested != NULL && requested[0] != '\0' &&
        strncmp(requested, "http://", 7) != 0 &&
        strncmp(requested, "https://", 8) != 0;
    if (custom_scheme) {
        const char *separator = strchr(requested, ':');
        char *scheme = separator != NULL ? g_strndup(requested, (gsize) (separator - requested)) : NULL;
        if (scheme == NULL || !application_desktop_claim_scheme(scheme)) {
            reject_later(call, "Could not register the Google sign-in return address.");
            g_free(scheme);
            g_free(requested);
            return promise;
        }
        g_free(scheme);
        g_free(client->app_redirect);
        client->app_redirect = requested;
        call->text = g_strdup(requested);
        call->idle_id = g_idle_add(resolve_text, call);
        return promise;
    }
    g_free(requested);
    g_clear_pointer(&client->app_redirect, g_free);
    GError *error = NULL;
    GSocket *socket = g_socket_new(G_SOCKET_FAMILY_IPV4, G_SOCKET_TYPE_STREAM, G_SOCKET_PROTOCOL_TCP, &error);
    GInetAddress *loopback = g_inet_address_new_loopback(G_SOCKET_FAMILY_IPV4);
    GSocketAddress *address = g_inet_socket_address_new(loopback, 0);
    if (socket == NULL ||
        !g_socket_bind(socket, address, TRUE, &error) ||
        !g_socket_listen(socket, &error)) {
        const char *message = error != NULL ? error->message : "Could not wait for Google sign-in.";
        reject_later(call, message);
        g_clear_error(&error);
        g_clear_object(&socket);
        g_object_unref(address);
        g_object_unref(loopback);
        return promise;
    }
    GSocketAddress *bound = g_socket_get_local_address(socket, &error);
    if (!G_IS_INET_SOCKET_ADDRESS(bound)) {
        const char *message = error != NULL ? error->message : "Could not wait for Google sign-in.";
        reject_later(call, message);
        g_clear_error(&error);
        g_clear_object(&bound);
        g_object_unref(socket);
        g_object_unref(address);
        g_object_unref(loopback);
        return promise;
    }
    guint16 port = g_inet_socket_address_get_port(G_INET_SOCKET_ADDRESS(bound));
    client->socket = socket;
    call->text = g_strdup_printf("http://127.0.0.1:%u/", port);
    call->idle_id = g_idle_add(resolve_text, call);
    g_object_unref(bound);
    g_object_unref(address);
    g_object_unref(loopback);
    return promise;
}

static JSValueRef
oauth_finish(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
             size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    OauthClient *client = JSObjectGetPrivate(this_object);
    OauthCall *call = NULL;
    JSObjectRef promise = make_call(client, &call, exception);
    if (promise == NULL) return JSValueMakeUndefined(context);
    if (argument_count < 1 || client->pending != NULL ||
        (client->socket == NULL && client->app_redirect == NULL)) {
        reject_later(call, "Google sign-in is not ready.");
        return promise;
    }
    char *url = js_copy(context, arguments[0]);
    GError *error = NULL;
    if (!g_app_info_launch_default_for_uri(url, NULL, &error)) {
        const char *message = error != NULL ? error->message : "Could not open the browser for Google sign-in.";
        reject_later(call, message);
        g_clear_error(&error);
        g_free(url);
        return promise;
    }
    g_free(url);
    client->pending = call;
    if (client->socket != NULL) {
        client->accept_source = g_socket_create_source(client->socket, G_IO_IN, NULL);
        g_source_set_callback(client->accept_source, (GSourceFunc) on_accept, client, NULL);
        g_source_attach(client->accept_source, NULL);
    }
    client->timeout_id = g_timeout_add_seconds(180, on_timeout, client);
    return promise;
}

static JSValueRef
oauth_take_result(JSContextRef context, JSObjectRef function, JSObjectRef this_object,
                  size_t argument_count, const JSValueRef arguments[], JSValueRef *exception)
{
    (void) function;
    (void) argument_count;
    (void) arguments;
    OauthClient *client = JSObjectGetPrivate(this_object);
    OauthCall *call = NULL;
    JSObjectRef promise = make_call(client, &call, exception);
    if (promise == NULL) return JSValueMakeUndefined(context);
    call->resolve_null = TRUE;
    call->idle_id = g_idle_add(resolve_text, call);
    return promise;
}

static JSStaticFunction oauth_functions[] = {
    { "random", oauth_random, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "begin", oauth_begin, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "finish", oauth_finish, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { "takeResult", oauth_take_result, kJSPropertyAttributeReadOnly | kJSPropertyAttributeDontDelete },
    { NULL, NULL, 0 }
};

OauthClient *
oauth_client_new(JSGlobalContextRef context)
{
    OauthClient *client = g_new0(OauthClient, 1);
    client->context = context;
    JSClassDefinition definition = kJSClassDefinitionEmpty;
    definition.className = "AllwhitherOauth";
    definition.staticFunctions = oauth_functions;
    JSClassRef klass = JSClassCreate(&definition);
    client->object = JSObjectMake(context, klass, client);
    JSClassRelease(klass);
    JSValueProtect(context, client->object);
    return client;
}

JSObjectRef
oauth_client_js_object(OauthClient *client)
{
    return client->object;
}

void
oauth_client_free(OauthClient *client)
{
    if (client == NULL) return;
    client->disposed = TRUE;
    close_listener(client);
    g_clear_pointer(&client->app_redirect, g_free);
    while (client->calls != NULL) {
        drop_call(client->calls->data);
    }
    JSValueUnprotect(client->context, client->object);
    g_free(client);
}
