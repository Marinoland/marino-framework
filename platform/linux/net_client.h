#ifndef MARINO_NET_CLIENT_H
#define MARINO_NET_CLIENT_H

#include <glib.h>

gboolean marino_net_send(const char *text, GError **error);

#endif
