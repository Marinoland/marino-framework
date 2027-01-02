#ifndef MARINO_SOUND_MIXER_H
#define MARINO_SOUND_MIXER_H

#include <glib.h>

/* 32 component voices plus one legacy voice. */

typedef struct _SoundClip SoundClip;
typedef struct _SoundMixer SoundMixer;

typedef struct {
    double volume;
    double pitch;
    gboolean loop;
    char *group;
    double spatial;
    double reference;
    double distance;
    double pan;
} SoundVoiceSettings;

void sound_voice_settings_clear(SoundVoiceSettings *settings);
void sound_voice_settings_copy(SoundVoiceSettings *to, const SoundVoiceSettings *from);

SoundClip *sound_clip_new(const float *samples, int frames, int channels, int rate);
SoundClip *sound_clip_from_wav(const guint8 *data, gsize length, GError **error);
void sound_clip_free(SoundClip *clip);
int sound_clip_frames(const SoundClip *clip);

SoundMixer *sound_mixer_new(void);
SoundMixer *sound_mixer_shared(void);
void sound_mixer_free(SoundMixer *mixer);
void sound_mixer_release_clip(SoundMixer *mixer, SoundClip *clip);
gboolean sound_mixer_mix(SoundMixer *mixer, const char *group, double volume,
                         const char **error);
void sound_mixer_play(SoundMixer *mixer, const char *id, SoundClip *clip,
                      const SoundVoiceSettings *settings);
void sound_mixer_stop(SoundMixer *mixer, const char *id);
void sound_mixer_stop_all(SoundMixer *mixer);
void sound_mixer_update(SoundMixer *mixer, const char *id,
                        const SoundVoiceSettings *settings);
void sound_mixer_play_legacy(SoundMixer *mixer, SoundClip *clip);
void sound_mixer_stop_legacy(SoundMixer *mixer);
gboolean sound_mixer_render(SoundMixer *mixer, int frames, gint16 *output);
gboolean sound_mixer_active(const SoundMixer *mixer);

#endif
