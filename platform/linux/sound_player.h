#ifndef MARINO_SOUND_PLAYER_H
#define MARINO_SOUND_PLAYER_H

#include <glib.h>

gboolean marino_sound_play(const char *name, GError **error);
void marino_sound_stop(void);

#endif
