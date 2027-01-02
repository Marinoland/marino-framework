#include "sound_mixer.h"

#include <gio/gio.h>
#include <math.h>
#include <string.h>

#define SOUND_MIXER_RATE 44100
#define SOUND_VOICE_COUNT 32

struct _SoundClip {
    float *samples;
    int frames;
    int channels;
    int rate;
};

typedef struct {
    char *id;
    SoundClip *clip;
    double cursor;
    SoundVoiceSettings settings;
} MixerVoice;

struct _SoundMixer {
    MixerVoice voices[SOUND_VOICE_COUNT];
    MixerVoice legacy;
    double master;
    double music;
    double sfx;
    double *mixed;
    int mixed_length;
};

static gboolean read_u16(const guint8 *data, gsize length, gsize offset, guint16 *out)
{
    if (offset + 2 > length) return FALSE;
    *out = (guint16) data[offset] | ((guint16) data[offset + 1] << 8);
    return TRUE;
}

static gboolean read_u32(const guint8 *data, gsize length, gsize offset, guint32 *out)
{
    if (offset + 4 > length) return FALSE;
    *out = (guint32) data[offset] | ((guint32) data[offset + 1] << 8) |
        ((guint32) data[offset + 2] << 16) | ((guint32) data[offset + 3] << 24);
    return TRUE;
}

SoundClip *sound_clip_new(const float *samples, int frames, int channels, int rate)
{
    SoundClip *clip;
    if (frames < 0 || rate <= 0 || (channels != 1 && channels != 2)) return NULL;
    clip = g_new0(SoundClip, 1);
    clip->frames = frames;
    clip->channels = channels;
    clip->rate = rate;
    clip->samples = g_new(float, (gsize) frames * (gsize) channels + 1);
    if (samples != NULL && frames > 0) {
        memcpy(clip->samples, samples, sizeof(float) * (gsize) frames * (gsize) channels);
    } else if (frames > 0) {
        memset(clip->samples, 0, sizeof(float) * (gsize) frames * (gsize) channels);
    }
    return clip;
}

void sound_clip_free(SoundClip *clip)
{
    if (clip == NULL) return;
    g_free(clip->samples);
    g_free(clip);
}

int sound_clip_frames(const SoundClip *clip)
{
    return clip != NULL ? clip->frames : 0;
}

SoundClip *sound_clip_from_wav(const guint8 *data, gsize length, GError **error)
{
    GError *failure = NULL;
    guint32 size;
    gsize offset;
    int channels = 0, bits = 0;
    guint32 rate = 0;
    const guint8 *samples = NULL;
    gsize sample_bytes = 0;
    gboolean have_format = FALSE, have_samples = FALSE;
    SoundClip *clip;
    gsize count, index;
    if (data == NULL || length < 12 || memcmp(data, "RIFF", 4) != 0 ||
        memcmp(data + 8, "WAVE", 4) != 0) {
        g_set_error(&failure, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "Audio must be PCM WAV.");
        goto fail;
    }
    for (offset = 12; offset + 8 <= length;) {
        const guint8 *header = data + offset;
        guint16 format_tag;
        if (!read_u32(data, length, offset + 4, &size) ||
            (gsize) size > length - offset - 8) {
            g_set_error(&failure, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                        "Audio must be PCM WAV.");
            goto fail;
        }
        if (memcmp(header, "fmt ", 4) == 0) {
            if (size < 16 || !read_u16(data, length, offset + 8, &format_tag) ||
                format_tag != 1) {
                g_set_error(&failure, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                            "Audio must be PCM WAV.");
                goto fail;
            }
            read_u16(data, length, offset + 10, (guint16 *) &channels);
            read_u32(data, length, offset + 12, &rate);
            read_u16(data, length, offset + 22, (guint16 *) &bits);
            if ((channels != 1 && channels != 2) || rate == 0 ||
                (bits != 8 && bits != 16)) {
                g_set_error(&failure, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                            "Audio must be 8-bit or 16-bit mono or stereo PCM WAV.");
                goto fail;
            }
            have_format = TRUE;
        } else if (memcmp(header, "data", 4) == 0) {
            samples = data + offset + 8;
            sample_bytes = size;
            have_samples = TRUE;
        }
        {
            gsize next = offset + 8 + (gsize) size + ((gsize) size & 1u);
            if (next > length) {
                g_set_error(&failure, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                            "Audio must be PCM WAV.");
                goto fail;
            }
            offset = next;
        }
    }
    if (!have_format || !have_samples || channels <= 0 || bits <= 0 ||
        sample_bytes % ((gsize) channels * (gsize) (bits / 8)) != 0) {
        g_set_error(&failure, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "Audio must be PCM WAV.");
        goto fail;
    }
    count = sample_bytes / (gsize) (bits / 8);
    clip = g_new0(SoundClip, 1);
    clip->samples = g_new(float, count > 0 ? count : 1);
    for (index = 0; index < count; index++) {
        if (bits == 8) {
            clip->samples[index] = ((int) samples[index] - 128) / 128.0f;
        } else {
            gint16 value = (gint16) ((guint16) samples[index * 2] |
                ((guint16) samples[index * 2 + 1] << 8));
            clip->samples[index] = value / 32768.0f;
        }
    }
    clip->channels = channels;
    clip->frames = (int) (count / (gsize) channels);
    clip->rate = (int) rate;
    return clip;

fail:
    if (error != NULL) *error = failure;
    else g_clear_error(&failure);
    return NULL;
}

void sound_voice_settings_clear(SoundVoiceSettings *settings)
{
    if (settings == NULL) return;
    g_free(settings->group);
    memset(settings, 0, sizeof *settings);
}

void sound_voice_settings_copy(SoundVoiceSettings *to, const SoundVoiceSettings *from)
{
    if (to == NULL || from == NULL) return;
    sound_voice_settings_clear(to);
    *to = *from;
    to->group = g_strdup(from->group);
}

static void clear_voice(MixerVoice *voice)
{
    g_free(voice->id);
    voice->id = NULL;
    voice->clip = NULL;
    voice->cursor = 0.0;
    sound_voice_settings_clear(&voice->settings);
}

static SoundMixer *shared_mixer = NULL;

SoundMixer *sound_mixer_shared(void)
{
    if (shared_mixer == NULL) shared_mixer = sound_mixer_new();
    return shared_mixer;
}

void sound_mixer_release_clip(SoundMixer *mixer, SoundClip *clip)
{
    int index;
    if (mixer == NULL || clip == NULL) return;
    for (index = 0; index < SOUND_VOICE_COUNT; index++) {
        if (mixer->voices[index].clip == clip) clear_voice(&mixer->voices[index]);
    }
    if (mixer->legacy.clip == clip) clear_voice(&mixer->legacy);
}

SoundMixer *sound_mixer_new(void)
{
    SoundMixer *mixer = g_new0(SoundMixer, 1);
    int index;
    mixer->master = 1.0;
    mixer->music = 1.0;
    mixer->sfx = 1.0;
    for (index = 0; index < SOUND_VOICE_COUNT; index++) {
        mixer->voices[index].settings.group = g_strdup("sfx");
    }
    mixer->legacy.settings.group = g_strdup("master");
    return mixer;
}

void sound_mixer_free(SoundMixer *mixer)
{
    int index;
    if (mixer == NULL) return;
    for (index = 0; index < SOUND_VOICE_COUNT; index++) clear_voice(&mixer->voices[index]);
    clear_voice(&mixer->legacy);
    g_free(mixer->mixed);
    g_free(mixer);
}

gboolean sound_mixer_mix(SoundMixer *mixer, const char *group, double volume,
                         const char **error)
{
    if (mixer == NULL) return FALSE;
    if (group == NULL ||
        (strcmp(group, "master") != 0 && strcmp(group, "music") != 0 &&
         strcmp(group, "sfx") != 0)) {
        if (error != NULL) *error = g_strdup_printf("Unknown mix group '%s'.",
                                                    group != NULL ? group : "");
        return FALSE;
    }
    if (!isfinite(volume) || volume < 0.0 || volume > 1.0) {
        if (error != NULL) *error = g_strdup("volume must be from 0 through 1.");
        return FALSE;
    }
    if (strcmp(group, "master") == 0) mixer->master = volume;
    else if (strcmp(group, "music") == 0) mixer->music = volume;
    else mixer->sfx = volume;
    return TRUE;
}

static double group_gain(const SoundMixer *mixer, const char *group)
{
    if (group == NULL || strcmp(group, "sfx") == 0) return mixer->sfx;
    if (strcmp(group, "music") == 0) return mixer->music;
    if (strcmp(group, "master") == 0) return mixer->master;
    return 1.0;
}

static double spatial_value(const SoundVoiceSettings *settings)
{
    double amount = settings->spatial;
    if (amount < 0.0) amount = 0.0;
    if (amount > 1.0) amount = 1.0;
    {
        double span = settings->reference > 0.0 ? settings->reference : 5.0;
        double distance = settings->distance;
        double attenuated = span / (distance > span ? distance : span);
        if (attenuated > 1.0) attenuated = 1.0;
        return (1.0 - amount) + amount * attenuated;
    }
}

static double voice_gain(const SoundMixer *mixer, const MixerVoice *voice,
                         gboolean legacy)
{
    if (legacy) return mixer->master;
    return voice->settings.volume * group_gain(mixer, voice->settings.group) *
        mixer->master * spatial_value(&voice->settings);
}

static double remaining_time(const MixerVoice *voice)
{
    SoundClip *clip = voice->clip;
    double pitch = voice->settings.pitch > 0.0 ? voice->settings.pitch : 1.0;
    double left;
    if (clip == NULL || clip->frames == 0) return 0.0;
    left = clip->frames - voice->cursor;
    if (left < 0.0) left = 0.0;
    return left / (clip->rate * pitch);
}

void sound_mixer_play(SoundMixer *mixer, const char *id, SoundClip *clip,
                      const SoundVoiceSettings *settings)
{
    int index;
    MixerVoice *chosen = NULL;
    if (mixer == NULL || clip == NULL) return;
    if (id == NULL) id = "";
    for (index = 0; index < SOUND_VOICE_COUNT; index++) {
        MixerVoice *old = &mixer->voices[index];
        if (old->id != NULL && strcmp(old->id, id) == 0) clear_voice(old);
    }
    for (index = 0; index < SOUND_VOICE_COUNT; index++) {
        if (mixer->voices[index].clip == NULL) {
            chosen = &mixer->voices[index];
            break;
        }
    }
    if (chosen == NULL) {
        double best = 0.0;
        gboolean quiet_found = FALSE, any_found = FALSE;
        for (index = 0; index < SOUND_VOICE_COUNT; index++) {
            MixerVoice *voice = &mixer->voices[index];
            if (voice->settings.loop) continue;
            if (!quiet_found || voice_gain(mixer, voice, FALSE) < best) {
                best = voice_gain(mixer, voice, FALSE);
                chosen = voice;
                quiet_found = TRUE;
            }
        }
        if (!quiet_found) {
            for (index = 0; index < SOUND_VOICE_COUNT; index++) {
                MixerVoice *voice = &mixer->voices[index];
                double time = remaining_time(voice);
                if (!any_found || time < best) {
                    best = time;
                    chosen = voice;
                    any_found = TRUE;
                }
            }
        }
    }
    if (chosen == NULL) chosen = &mixer->voices[0];
    clear_voice(chosen);
    chosen->id = g_strdup(id);
    chosen->clip = clip;
    chosen->cursor = 0.0;
    if (settings != NULL) sound_voice_settings_copy(&chosen->settings, settings);
}

void sound_mixer_stop(SoundMixer *mixer, const char *id)
{
    int index;
    if (mixer == NULL) return;
    for (index = 0; index < SOUND_VOICE_COUNT; index++) {
        MixerVoice *voice = &mixer->voices[index];
        if (voice->clip == NULL) continue;
        if (id == NULL || (voice->id != NULL && strcmp(voice->id, id) == 0)) {
            clear_voice(voice);
        }
    }
}

void sound_mixer_stop_all(SoundMixer *mixer)
{
    int index;
    if (mixer == NULL) return;
    for (index = 0; index < SOUND_VOICE_COUNT; index++) clear_voice(&mixer->voices[index]);
    clear_voice(&mixer->legacy);
}

void sound_mixer_update(SoundMixer *mixer, const char *id,
                        const SoundVoiceSettings *settings)
{
    int index;
    if (mixer == NULL || id == NULL || settings == NULL) return;
    for (index = 0; index < SOUND_VOICE_COUNT; index++) {
        MixerVoice *voice = &mixer->voices[index];
        if (voice->clip != NULL && voice->id != NULL && strcmp(voice->id, id) == 0) {
            sound_voice_settings_copy(&voice->settings, settings);
        }
    }
}

void sound_mixer_play_legacy(SoundMixer *mixer, SoundClip *clip)
{
    if (mixer == NULL || clip == NULL) return;
    clear_voice(&mixer->legacy);
    mixer->legacy.clip = clip;
    mixer->legacy.cursor = 0.0;
    mixer->legacy.settings.volume = 1.0;
    mixer->legacy.settings.pitch = 1.0;
    mixer->legacy.settings.loop = FALSE;
    mixer->legacy.settings.group = g_strdup("master");
    mixer->legacy.settings.spatial = 0.0;
    mixer->legacy.settings.reference = 5.0;
}

void sound_mixer_stop_legacy(SoundMixer *mixer)
{
    if (mixer == NULL) return;
    clear_voice(&mixer->legacy);
}

gboolean sound_mixer_active(const SoundMixer *mixer)
{
    int index;
    if (mixer == NULL) return FALSE;
    if (mixer->legacy.clip != NULL) return TRUE;
    for (index = 0; index < SOUND_VOICE_COUNT; index++) {
        if (mixer->voices[index].clip != NULL) return TRUE;
    }
    return FALSE;
}

static double sample_channel(const SoundClip *clip, int frame, int next, double fraction,
                             int channel)
{
    int ch = clip->channels == 1 ? 0 : channel;
    double a = clip->samples[(gsize) frame * clip->channels + ch];
    double b = clip->samples[(gsize) next * clip->channels + ch];
    return a + (b - a) * fraction;
}

gboolean sound_mixer_render(SoundMixer *mixer, int frames, gint16 *output)
{
    int index;
    int length;
    if (mixer == NULL || frames <= 0 || output == NULL) return FALSE;
    length = frames * 2;
    if (mixer->mixed_length != length) {
        g_free(mixer->mixed);
        mixer->mixed = g_new0(double, length);
        mixer->mixed_length = length;
    } else {
        memset(mixer->mixed, 0, sizeof(double) * (gsize) length);
    }
    for (index = 0; index <= SOUND_VOICE_COUNT; index++) {
        gboolean legacy = index == SOUND_VOICE_COUNT;
        MixerVoice *voice = legacy ? &mixer->legacy : &mixer->voices[index];
        SoundClip *clip = voice->clip;
        double gain, pan, left_gain, right_gain;
        int frame;
        if (clip == NULL || clip->frames == 0) {
            if (clip != NULL) clear_voice(voice);
            continue;
        }
        gain = voice_gain(mixer, voice, legacy);
        pan = voice->settings.pan;
        if (pan < -1.0) pan = -1.0;
        if (pan > 1.0) pan = 1.0;
        pan *= voice->settings.spatial;
        left_gain = gain * (pan > 0.0 ? 1.0 - pan : 1.0);
        right_gain = gain * (pan < 0.0 ? 1.0 + pan : 1.0);
        for (frame = 0; frame < frames; frame++) {
            int at, next;
            double fraction;
            if (voice->cursor >= clip->frames) {
                if (!voice->settings.loop) {
                    clear_voice(voice);
                    break;
                }
                voice->cursor = fmod(voice->cursor, (double) clip->frames);
            }
            at = (int) voice->cursor;
            next = at + 1 < clip->frames ? at + 1 : clip->frames - 1;
            fraction = voice->cursor - at;
            mixer->mixed[frame * 2] += sample_channel(clip, at, next, fraction, 0) * left_gain;
            mixer->mixed[frame * 2 + 1] += sample_channel(clip, at, next, fraction, 1) * right_gain;
            voice->cursor += ((double) clip->rate / SOUND_MIXER_RATE) *
                voice->settings.pitch;
        }
    }
    for (index = 0; index < length; index++) {
        double value = mixer->mixed[index];
        if (value > 1.0) value = 1.0;
        if (value < -1.0) value = -1.0;
        output[index] = (gint16) (value * 32767.0);
    }
    return sound_mixer_active(mixer);
}
