#ifndef MARINO_APPLICATION_DESKTOP_H
#define MARINO_APPLICATION_DESKTOP_H

#include <glib.h>

void application_desktop_publish(void);
gboolean application_desktop_claim_scheme(const char *scheme);

#endif
