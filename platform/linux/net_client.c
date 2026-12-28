#include "net_client.h"

#include <string.h>

#define MARINO_NET_LIMIT (64 * 1024)

gboolean marino_net_send(const char *text, GError **error)
{
    if (text == NULL) {
        g_set_error(error, g_quark_from_static_string("marino-net"), 1,
                    "Net message must be a string.");
        return FALSE;
    }
    if (strlen(text) > MARINO_NET_LIMIT) {
        g_set_error(error, g_quark_from_static_string("marino-net"), 1,
                    "Net message exceeds 64 KB.");
        return FALSE;
    }
    return TRUE;
}
