#include "sound_player.h"

#include "embedded_resources.h"
#include "sound_mixer.h"

#include <gio/gio.h>
#include <math.h>
#include <signal.h>
#include <string.h>

#define SOUND_RATE 22050

typedef struct {
    double frequency;
    int milliseconds;
} SoundNote;

static const SoundNote tap_notes[] = { { 740, 50 } };
static const SoundNote place_notes[] = { { 523, 45 }, { 784, 75 } };
static const SoundNote conflict_notes[] = { { 196, 70 }, { 0, 30 }, { 155, 100 } };
static const SoundNote clear_notes[] = { { 440, 40 }, { 294, 70 } };
static const SoundNote solved_notes[] = {
    { 523, 70 }, { 659, 70 }, { 784, 70 }, { 1046, 140 }
};
static const SoundNote new_notes[] = { { 392, 60 }, { 523, 60 }, { 659, 100 } };
static const SoundNote denied_notes[] = { { 140, 110 } };

static const SoundNote *
notes_for(const char *name, gsize *count)
{
    if (g_str_equal(name, "tap")) { *count = G_N_ELEMENTS(tap_notes); return tap_notes; }
    if (g_str_equal(name, "place")) { *count = G_N_ELEMENTS(place_notes); return place_notes; }
    if (g_str_equal(name, "conflict")) { *count = G_N_ELEMENTS(conflict_notes); return conflict_notes; }
    if (g_str_equal(name, "clear")) { *count = G_N_ELEMENTS(clear_notes); return clear_notes; }
    if (g_str_equal(name, "solved")) { *count = G_N_ELEMENTS(solved_notes); return solved_notes; }
    if (g_str_equal(name, "new")) { *count = G_N_ELEMENTS(new_notes); return new_notes; }
    if (g_str_equal(name, "denied")) { *count = G_N_ELEMENTS(denied_notes); return denied_notes; }
    return NULL;
}

static void
append_u16(GByteArray *bytes, guint16 value)
{
    guint8 pair[2] = { (guint8) (value & 0xff), (guint8) (value >> 8) };
    g_byte_array_append(bytes, pair, 2);
}

static void
append_u32(GByteArray *bytes, guint32 value)
{
    guint8 quad[4] = {
        (guint8) (value & 0xff),
        (guint8) ((value >> 8) & 0xff),
        (guint8) ((value >> 16) & 0xff),
        (guint8) ((value >> 24) & 0xff)
    };
    g_byte_array_append(bytes, quad, 4);
}

static GByteArray *
render_wav(const SoundNote *notes, gsize count)
{
    GByteArray *pcm = g_byte_array_new();
    gsize note_index;
    for (note_index = 0; note_index < count; note_index++) {
        int samples = notes[note_index].milliseconds * SOUND_RATE / 1000;
        int sample;
        for (sample = 0; sample < samples; sample++) {
            double envelope = 1.0 - ((double) sample / (double) samples);
            double wave = notes[note_index].frequency == 0
                ? 0
                : sin(2.0 * G_PI * notes[note_index].frequency *
                      ((double) sample / SOUND_RATE));
            double level = wave * envelope * 0.35;
            int value = (int) (level * 32767.0);
            if (value > 32767) value = 32767;
            if (value < -32768) value = -32768;
            append_u16(pcm, (guint16) value);
        }
    }
    guint32 data_size = pcm->len;
    GByteArray *wav = g_byte_array_new();
    g_byte_array_append(wav, (const guint8 *) "RIFF", 4);
    append_u32(wav, 36 + data_size);
    g_byte_array_append(wav, (const guint8 *) "WAVEfmt ", 8);
    append_u32(wav, 16);
    append_u16(wav, 1);
    append_u16(wav, 1);
    append_u32(wav, SOUND_RATE);
    append_u32(wav, SOUND_RATE * 2);
    append_u16(wav, 2);
    append_u16(wav, 16);
    g_byte_array_append(wav, (const guint8 *) "data", 4);
    append_u32(wav, data_size);
    g_byte_array_append(wav, pcm->data, pcm->len);
    g_byte_array_unref(pcm);
    return wav;
}

static char *
cached_wav(const char *name, const SoundNote *notes, gsize count, GError **error)
{
    char *dir = g_build_filename(g_get_user_cache_dir(), "marino", "sounds", NULL);
    if (g_mkdir_with_parents(dir, 0700) != 0) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Could not create the sound cache.");
        g_free(dir);
        return NULL;
    }
    char *filename = g_strconcat(name, ".wav", NULL);
    char *path = g_build_filename(dir, filename, NULL);
    g_free(filename);
    g_free(dir);
    if (g_file_test(path, G_FILE_TEST_IS_REGULAR)) {
        return path;
    }
    GByteArray *wav = render_wav(notes, count);
    if (!g_file_set_contents(path, (const char *) wav->data, wav->len, error)) {
        g_byte_array_unref(wav);
        g_free(path);
        return NULL;
    }
    g_byte_array_unref(wav);
    return path;
}

static GPid legacy_pid = 0;
static SoundClip *legacy_shared_clip = NULL;

static void
share_legacy_path(const char *path)
{
    gchar *contents = NULL;
    gsize length = 0;
    GError *error = NULL;
    SoundClip *clip;
    SoundMixer *mixer = sound_mixer_shared();
    if (path == NULL || !g_file_get_contents(path, &contents, &length, NULL)) {
        sound_mixer_stop_legacy(mixer);
        sound_clip_free(legacy_shared_clip);
        legacy_shared_clip = NULL;
        return;
    }
    clip = sound_clip_from_wav((const guint8 *) contents, length, &error);
    g_free(contents);
    if (clip == NULL) {
        g_clear_error(&error);
        sound_mixer_stop_legacy(mixer);
        sound_clip_free(legacy_shared_clip);
        legacy_shared_clip = NULL;
        return;
    }
    sound_clip_free(legacy_shared_clip);
    legacy_shared_clip = clip;
    sound_mixer_play_legacy(mixer, clip);
}

static void
stop_legacy_player(void)
{
    if (legacy_pid == 0) return;
    kill((pid_t) legacy_pid, SIGTERM);
    g_spawn_close_pid(legacy_pid);
    legacy_pid = 0;
}

static gboolean
spawn_player(const char *path)
{
    const char *players[] = { "pw-play", "paplay", "aplay", NULL };
    guint index;
    stop_legacy_player();
    for (index = 0; players[index] != NULL; index++) {
        char *program = g_find_program_in_path(players[index]);
        if (program == NULL) continue;
        char *argv[] = { program, (char *) path, NULL };
        GPid pid = 0;
        gboolean spawned = g_spawn_async(
            NULL, argv, NULL,
            G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
            NULL, NULL, &pid, NULL);
        g_free(program);
        if (spawned) {
            legacy_pid = pid;
            return TRUE;
        }
    }
    return FALSE;
}

static gboolean
name_is_clip(const char *name)
{
    gsize length = strlen(name);
    return length >= 4 && g_ascii_strcasecmp(name + length - 4, ".wav") == 0;
}

static char *
clip_cache(const char *name, GError **error)
{
    char *bytes;
    gsize length = 0;
    char *dir;
    char *safe;
    char *path;
    bytes = marino_resource_read(name, &length, error);
    if (bytes == NULL) return NULL;
    dir = g_build_filename(g_get_user_cache_dir(), "marino", "sounds", NULL);
    if (g_mkdir_with_parents(dir, 0700) != 0) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Could not create the sound cache.");
        g_free(bytes);
        g_free(dir);
        return NULL;
    }
    safe = g_strdelimit(g_strdup(name), "/", '_');
    path = g_build_filename(dir, safe, NULL);
    g_free(safe);
    g_free(dir);
    if (!g_file_set_contents(path, bytes, (gssize) length, error)) {
        g_free(bytes);
        g_free(path);
        return NULL;
    }
    g_free(bytes);
    return path;
}

gboolean
marino_sound_play(const char *name, GError **error)
{
    static gboolean warned = FALSE;
    gsize count = 0;
    const SoundNote *notes;
    char *path;
    if (name == NULL || name[0] == '\0') {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                    "sound.play requires a sound name.");
        return FALSE;
    }
    if (name_is_clip(name)) {
        path = clip_cache(name, error);
        if (path == NULL) return FALSE;
        if (!spawn_player(path) && !warned) {
            g_warning("No WAV player is available. Sounds will be silent.");
            warned = TRUE;
        }
        share_legacy_path(path);
        g_free(path);
        return TRUE;
    }
    notes = notes_for(name, &count);
    if (notes == NULL) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                    "Unknown sound '%s'.", name);
        return FALSE;
    }
    {
        GError *cache_error = NULL;
        path = cached_wav(name, notes, count, &cache_error);
        if (path == NULL) {
            if (!warned) {
                g_warning("Sounds will be silent: %s",
                          cache_error != NULL ? cache_error->message : "the sound cache failed");
                warned = TRUE;
            }
            g_clear_error(&cache_error);
            return TRUE;
        }
        g_clear_error(&cache_error);
    }
    if (!spawn_player(path) && !warned) {
        g_warning("No WAV player is available. Sounds will be silent.");
        warned = TRUE;
    }
    share_legacy_path(path);
    g_free(path);
    return TRUE;
}

void
marino_sound_stop(void)
{
    stop_legacy_player();
    sound_mixer_stop_legacy(sound_mixer_shared());
    sound_clip_free(legacy_shared_clip);
    legacy_shared_clip = NULL;
}
