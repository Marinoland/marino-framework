#ifndef MARINO_INPUT_SNAPSHOT_H
#define MARINO_INPUT_SNAPSHOT_H

#include <glib.h>

void input_snapshot_note_key(const char *code, gboolean down, gboolean visible);
void input_snapshot_note_pointer(int index, double x, double y, gboolean down);
void input_snapshot_note_wheel(double x, double y);
/* Applies queued events once per frame serial. The same serial is a no-op. */
void input_snapshot_begin_frame(gint64 frame_serial);

gboolean input_snapshot_load_json(const char *text, char **error);

gboolean input_snapshot_down(const char *code);
gboolean input_snapshot_pressed(const char *name);
gboolean input_snapshot_released(const char *name);

typedef struct {
    double x;
    double y;
    gboolean down;
} InputSnapshotPointer;

typedef struct {
    double x;
    double y;
} InputSnapshotWheel;

typedef struct {
    gboolean axis;
    double value;
    double x;
    double y;
} InputSnapshotAction;

InputSnapshotPointer input_snapshot_pointer(int index);
InputSnapshotWheel input_snapshot_wheel(void);
gboolean input_snapshot_action(const char *name, InputSnapshotAction *out, char **error);
gboolean input_snapshot_map(const char *name, char **error);
/* connected is false and name is empty when no joystick is open. */
void input_snapshot_gamepad(gboolean *connected, const char **name);

#endif
