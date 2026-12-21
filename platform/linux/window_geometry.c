#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Saved geometry is one file per project, next to the file storage directory:
 *
 *   1
 *   x y width height maximized
 *   <wayland session id or ->
 *
 * x and y are the outer top-left. Both are -1 when the position is unknown.
 * width and height are the unmaximized size. maximized is 0 or 1.
 * A title-bar strip that does not meet a current monitor is not restored;
 * the platform's default placement is used instead. The size is still restored
 * when it is sane. A maximized window is maximized even when its normal
 * position is off screen.
 */

#define GEOMETRY_MIN_WIDTH 200
#define GEOMETRY_MIN_HEIGHT 120
#define GEOMETRY_MAX_EDGE 16000
#define GEOMETRY_TITLE_STRIP 32
#define GEOMETRY_MIN_OVERLAP_WIDTH 80
#define GEOMETRY_MIN_OVERLAP_HEIGHT 8

typedef struct {
    int x;
    int y;
    int width;
    int height;
} MonitorRect;

typedef struct {
    int x;
    int y;
    int width;
    int height;
    int maximized;
    int has_position;
} Placement;

static int
dimension_cap(const MonitorRect *monitors, int count, int use_width)
{
    long sum = 0;
    int index;
    if (count <= 0) {
        return GEOMETRY_MAX_EDGE;
    }
    for (index = 0; index < count; index++) {
        int length = use_width ? monitors[index].width : monitors[index].height;
        if (length > 0) {
            sum += length;
        }
    }
    if (sum <= 0 || sum > GEOMETRY_MAX_EDGE) {
        return GEOMETRY_MAX_EDGE;
    }
    return (int)sum;
}

static int
rect_overlap(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh,
             int *overlap_width, int *overlap_height)
{
    long ax2 = (long)ax + aw;
    long ay2 = (long)ay + ah;
    long bx2 = (long)bx + bw;
    long by2 = (long)by + bh;
    long x1 = ax > bx ? ax : bx;
    long y1 = ay > by ? ay : by;
    long x2 = ax2 < bx2 ? ax2 : bx2;
    long y2 = ay2 < by2 ? ay2 : by2;
    if (aw <= 0 || ah <= 0 || bw <= 0 || bh <= 0 || x2 <= x1 || y2 <= y1) {
        *overlap_width = 0;
        *overlap_height = 0;
        return 0;
    }
    *overlap_width = (int)(x2 - x1);
    *overlap_height = (int)(y2 - y1);
    return 1;
}

static void
fit_on_monitor(int *origin, int *length, int monitor_origin, int monitor_length)
{
    if (*length > monitor_length) {
        *origin = monitor_origin;
        *length = monitor_length;
        return;
    }
    if (*origin < monitor_origin) {
        *origin = monitor_origin;
    } else if ((long)*origin + *length > (long)monitor_origin + monitor_length) {
        *origin = monitor_origin + monitor_length - *length;
    }
}

static void
place_window(int saved_x, int saved_y, int saved_width, int saved_height,
             int saved_maximized, const MonitorRect *monitors, int monitor_count,
             int fallback_width, int fallback_height, Placement *out)
{
    int cap_width = dimension_cap(monitors, monitor_count, 1);
    int cap_height = dimension_cap(monitors, monitor_count, 0);
    int known = !(saved_x == -1 && saved_y == -1);
    int strip = GEOMETRY_TITLE_STRIP;
    int best = -1;
    long best_area = -1;
    int index;
    memset(out, 0, sizeof *out);
    out->maximized = saved_maximized ? 1 : 0;
    if (saved_width >= GEOMETRY_MIN_WIDTH && saved_height >= GEOMETRY_MIN_HEIGHT &&
        saved_width <= cap_width && saved_height <= cap_height) {
        out->width = saved_width;
        out->height = saved_height;
    } else {
        out->width = fallback_width;
        out->height = fallback_height;
    }
    if (!known) {
        return;
    }
    if (monitor_count <= 0) {
        out->x = saved_x;
        out->y = saved_y;
        out->has_position = 1;
        return;
    }
    if (out->height < strip) {
        strip = out->height;
    }
    for (index = 0; index < monitor_count; index++) {
        int overlap_width = 0;
        int overlap_height = 0;
        long area;
        if (monitors[index].width <= 0 || monitors[index].height <= 0) {
            continue;
        }
        if (!rect_overlap(saved_x, saved_y, out->width, strip,
                          monitors[index].x, monitors[index].y,
                          monitors[index].width, monitors[index].height,
                          &overlap_width, &overlap_height)) {
            continue;
        }
        if (overlap_width < GEOMETRY_MIN_OVERLAP_WIDTH ||
            overlap_height < GEOMETRY_MIN_OVERLAP_HEIGHT) {
            continue;
        }
        area = (long)overlap_width * overlap_height;
        if (area > best_area) {
            best_area = area;
            best = index;
        }
    }
    if (best < 0) {
        return;
    }
    out->x = saved_x;
    out->y = saved_y;
    fit_on_monitor(&out->x, &out->width, monitors[best].x, monitors[best].width);
    fit_on_monitor(&out->y, &out->height, monitors[best].y, monitors[best].height);
    out->has_position = 1;
}

static int
parse_five(const char *line, int out[5])
{
    const char *cursor = line;
    int index;
    for (index = 0; index < 5; index++) {
        char *end = NULL;
        long value;
        errno = 0;
        while (*cursor == ' ' || *cursor == '\t') {
            cursor++;
        }
        if (*cursor == '\0') {
            return 0;
        }
        value = strtol(cursor, &end, 10);
        if (end == cursor || errno == ERANGE || value > INT_MAX || value < INT_MIN) {
            return 0;
        }
        out[index] = (int)value;
        cursor = end;
    }
    while (*cursor == ' ' || *cursor == '\t') {
        cursor++;
    }
    return *cursor == '\0';
}

static int
utf8_text_ok(const char *text, size_t length)
{
    size_t index = 0;
    if (length == 0 || length > 256) {
        return 0;
    }
    while (index < length) {
        unsigned char byte = (unsigned char)text[index];
        int need;
        int extra;
        if (byte < 0x20 || byte == 0x7f) {
            return 0;
        }
        if (byte < 0x80) {
            need = 1;
        } else if ((byte & 0xe0) == 0xc0 && byte >= 0xc2) {
            need = 2;
        } else if ((byte & 0xf0) == 0xe0) {
            need = 3;
        } else if ((byte & 0xf8) == 0xf0 && byte <= 0xf4) {
            need = 4;
        } else {
            return 0;
        }
        if (index + (size_t)need > length) {
            return 0;
        }
        for (extra = 1; extra < need; extra++) {
            if (((unsigned char)text[index + extra] & 0xc0) != 0x80) {
                return 0;
            }
        }
        index += (size_t)need;
    }
    return 1;
}

static int
read_line(const char **cursor, char *buffer, size_t buffer_size)
{
    const char *start = *cursor;
    const char *newline;
    size_t length;
    if (*start == '\0') {
        return 0;
    }
    newline = strchr(start, '\n');
    length = newline != NULL ? (size_t)(newline - start) : strlen(start);
    if (length > 0 && start[length - 1] == '\r') {
        length--;
    }
    if (length >= buffer_size) {
        return -1;
    }
    memcpy(buffer, start, length);
    buffer[length] = '\0';
    *cursor = newline != NULL ? newline + 1 : start + length;
    return 1;
}

static char *
trim_inplace(char *text)
{
    char *end;
    while (*text == ' ' || *text == '\t') {
        text++;
    }
    end = text + strlen(text);
    while (end > text && (end[-1] == ' ' || end[-1] == '\t')) {
        *--end = '\0';
    }
    return text;
}

/* session_id is malloc'd when the file names one. "-" and a missing line
 * mean there is no session. A bad session id is ignored; bad numbers reject
 * the whole file. */
static int
parse_geometry_text(const char *text, int *x, int *y, int *width, int *height,
                    int *maximized, char **session_id)
{
    const char *cursor = text;
    char line[512];
    int numbers[5];
    int status;
    if (session_id != NULL) {
        *session_id = NULL;
    }
    if (text == NULL) {
        return 0;
    }
    status = read_line(&cursor, line, sizeof line);
    if (status != 1 || strcmp(line, "1") != 0) {
        return 0;
    }
    status = read_line(&cursor, line, sizeof line);
    if (status != 1 || !parse_five(line, numbers) || (numbers[4] != 0 && numbers[4] != 1)) {
        return 0;
    }
    *x = numbers[0];
    *y = numbers[1];
    *width = numbers[2];
    *height = numbers[3];
    *maximized = numbers[4];
    status = read_line(&cursor, line, sizeof line);
    if (status == 1 && session_id != NULL) {
        char *trimmed = trim_inplace(line);
        size_t length = strlen(trimmed);
        if (length > 0 && strcmp(trimmed, "-") != 0 && utf8_text_ok(trimmed, length)) {
            *session_id = malloc(length + 1);
            if (*session_id != NULL) {
                memcpy(*session_id, trimmed, length + 1);
            }
        }
    }
    return 1;
}

#ifdef WINDOW_GEOMETRY_TEST

static int failures = 0;

static void
expect_int(const char *name, int actual, int expected)
{
    if (actual != expected) {
        fprintf(stderr, "%s: got %d, expected %d\n", name, actual, expected);
        failures++;
    }
}

static void
expect_place(const char *name, const Placement *actual, int x, int y,
             int width, int height, int maximized, int has_position)
{
    char label[128];
    snprintf(label, sizeof label, "%s.x", name);
    expect_int(label, actual->x, x);
    snprintf(label, sizeof label, "%s.y", name);
    expect_int(label, actual->y, y);
    snprintf(label, sizeof label, "%s.width", name);
    expect_int(label, actual->width, width);
    snprintf(label, sizeof label, "%s.height", name);
    expect_int(label, actual->height, height);
    snprintf(label, sizeof label, "%s.maximized", name);
    expect_int(label, actual->maximized, maximized);
    snprintf(label, sizeof label, "%s.position", name);
    expect_int(label, actual->has_position, has_position);
}

int
main(void)
{
    MonitorRect desktop = { 0, 0, 1920, 1080 };
    MonitorRect pair[2] = {
        { 0, 0, 1920, 1080 },
        { 1920, 0, 1920, 1080 }
    };
    MonitorRect left = { -1920, 0, 1920, 1080 };
    Placement placed;
    int x, y, width, height, maximized;
    char *session = NULL;

    place_window(100, 80, 900, 640, 0, &desktop, 1, 1180, 760, &placed);
    expect_place("on-screen", &placed, 100, 80, 900, 640, 0, 1);

    place_window(-40, 40, 900, 600, 0, &desktop, 1, 1180, 760, &placed);
    expect_place("nudge", &placed, 0, 40, 900, 600, 0, 1);

    place_window(-4000, -4000, 800, 600, 0, &desktop, 1, 1180, 760, &placed);
    expect_place("off-screen", &placed, 0, 0, 800, 600, 0, 0);

    place_window(100, 80, 10, 10, 0, &desktop, 1, 1180, 760, &placed);
    expect_place("tiny", &placed, 100, 80, 1180, 760, 0, 1);

    place_window(100, 80, 50000, 50000, 0, &desktop, 1, 1180, 760, &placed);
    expect_place("huge", &placed, 100, 80, 1180, 760, 0, 1);

    place_window(-4000, -4000, 900, 640, 1, &desktop, 1, 1180, 760, &placed);
    expect_place("maximized-off", &placed, 0, 0, 900, 640, 1, 0);

    place_window(100, 80, 900, 640, 1, &desktop, 1, 1180, 760, &placed);
    expect_place("maximized-on", &placed, 100, 80, 900, 640, 1, 1);

    place_window(-4000, -4000, 800, 600, 0, NULL, 0, 1180, 760, &placed);
    expect_place("no-monitors", &placed, -4000, -4000, 800, 600, 0, 1);

    place_window(100, 100, 2500, 800, 0, pair, 2, 1180, 760, &placed);
    expect_place("shrink", &placed, 0, 100, 1920, 800, 0, 1);

    place_window(-1, -1, 900, 640, 0, &desktop, 1, 1180, 760, &placed);
    expect_place("unknown", &placed, 0, 0, 900, 640, 0, 0);

    place_window(-721, 10, 800, 600, 0, &desktop, 1, 1180, 760, &placed);
    expect_place("overlap-79", &placed, 0, 0, 800, 600, 0, 0);

    place_window(-720, 10, 800, 600, 0, &desktop, 1, 1180, 760, &placed);
    expect_place("overlap-80", &placed, 0, 10, 800, 600, 0, 1);

    place_window(10, -25, 800, 600, 0, &desktop, 1, 1180, 760, &placed);
    expect_place("strip-7", &placed, 0, 0, 800, 600, 0, 0);

    place_window(10, -24, 800, 600, 0, &desktop, 1, 1180, 760, &placed);
    expect_place("strip-8", &placed, 10, 0, 800, 600, 0, 1);

    place_window(-1000, 100, 800, 600, 0, &left, 1, 1180, 760, &placed);
    expect_place("left-monitor", &placed, -1000, 100, 800, 600, 0, 1);

    place_window(10, 10, 199, 120, 0, &desktop, 1, 1180, 760, &placed);
    expect_place("min-width", &placed, 10, 10, 1180, 760, 0, 1);

    place_window(10, 10, 200, 120, 0, &desktop, 1, 1180, 760, &placed);
    expect_place("min-ok", &placed, 10, 10, 200, 120, 0, 1);

    place_window(10, 10, 1921, 400, 0, &desktop, 1, 1180, 760, &placed);
    expect_place("over-cap", &placed, 10, 10, 1180, 760, 0, 1);

    if (!parse_geometry_text("1\n10 20 800 600 0\n", &x, &y, &width, &height, &maximized, &session) ||
        session != NULL || x != 10 || y != 20 || width != 800 || height != 600 || maximized != 0) {
        fprintf(stderr, "parse plain failed\n");
        failures++;
    }
    free(session);
    session = NULL;
    if (!parse_geometry_text("1\n-1 -1 800 600 1\nabc\n", &x, &y, &width, &height, &maximized, &session) ||
        session == NULL || strcmp(session, "abc") != 0 || maximized != 1 || x != -1) {
        fprintf(stderr, "parse session failed\n");
        failures++;
    }
    free(session);
    session = NULL;
    if (!parse_geometry_text("1\n4 5 800 600 0\n-\n", &x, &y, &width, &height, &maximized, &session) ||
        session != NULL || x != 4) {
        fprintf(stderr, "parse dash failed\n");
        failures++;
    }
    free(session);
    if (parse_geometry_text("2\n1 2 800 600 0\n", &x, &y, &width, &height, &maximized, &session) ||
        parse_geometry_text("1\n1 2 800 600 2\n", &x, &y, &width, &height, &maximized, &session) ||
        parse_geometry_text("1\n1 2 800\n", &x, &y, &width, &height, &maximized, &session) ||
        parse_geometry_text("1\n1 2 800 600 0 extra\n", &x, &y, &width, &height, &maximized, &session)) {
        fprintf(stderr, "parse accepted a corrupt file\n");
        failures++;
    }
    if (failures != 0) {
        fprintf(stderr, "%d placement checks failed\n", failures);
        return 1;
    }
    return 0;
}

#else

#include "window_geometry.h"

#include <gdk/gdk.h>
#include <glib/gstdio.h>

#ifdef MARINO_HAVE_WAYLAND_SESSION
#include <gdk/wayland/gdkwayland.h>
#include "xdg-session-management-v1-client-protocol.h"

/* The session protocol names xdg_toplevel, which lives in xdg-shell and is not
 * exported by GTK. This client never marshals a request that carries one;
 * GTK's own protocol code does. The definition exists so the session protocol
 * object file can link. */
const struct wl_interface xdg_toplevel_interface = {
    "xdg_toplevel", 6, 0, NULL, 0, NULL
};
#endif

#ifdef MARINO_HAVE_X11
#include <gdk/x11/gdkx.h>
#endif

#define WAYLAND_DISPLAY_INSTANCE_SIZE 768
#define WAYLAND_DISPLAY_WL_OFFSET 368
#define WAYLAND_SESSION_POINTER_INDEX 33
#define WAYLAND_SURFACE_INSTANCE_SIZE 456
#define WAYLAND_TOPLEVEL_INSTANCE_SIZE 824
#define WAYLAND_TITLE_OFFSET 728
#define WAYLAND_DECORATED_OFFSET 736
#define WAYLAND_SESSION_ID_OFFSET 744
#define WAYLAND_XDG_TOPLEVEL_OFFSET 464

typedef struct {
    char *id;
    int outcome;
} SessionEvents;

typedef struct {
    GtkWindow *window;
    char *path;
    int x;
    int y;
    int loaded_x;
    int loaded_y;
    int loaded_width;
    int loaded_height;
    int loaded_maximized;
    int saved_x;
    int saved_y;
    int saved_width;
    int saved_height;
    int saved_maximized;
    char *session_id;
    char *saved_session;
    int applying;
    int restore_maximized;
    int apply_waits;
    int move_on_map;
    int move_x;
    int move_y;
    guint poll_source;
    guint save_source;
    guint move_source;
    guint applying_source;
    SessionEvents *events;
} Geometry;

static void read_pointer(const void *base, int offset, void **value)
{
    memcpy(value, (const unsigned char *)base + offset, sizeof *value);
}

static void write_pointer(void *base, int offset, void *value)
{
    memcpy((unsigned char *)base + offset, &value, sizeof value);
}

static int
uuid_text(const char *text)
{
    int index;
    if (text == NULL) {
        return 0;
    }
    for (index = 0; index < 36; index++) {
        char character = text[index];
        int hex = (character >= '0' && character <= '9') ||
                  (character >= 'a' && character <= 'f') ||
                  (character >= 'A' && character <= 'F');
        int dash = index == 8 || index == 13 || index == 18 || index == 23;
        if (dash) {
            if (character != '-') {
                return 0;
            }
        } else if (!hex) {
            return 0;
        }
    }
    return text[36] == '\0';
}

#ifdef MARINO_HAVE_WAYLAND_SESSION

static void
assign_stable_toplevel_name(GtkWidget *widget, gpointer user_data)
{
    GdkSurface *surface;
    GTypeQuery toplevel_query;
    GTypeQuery surface_query;
    const char *expected;
    char *title = NULL;
    char *session_name = NULL;
    char *stable;
    void *xdg_toplevel = NULL;
    int decorated = 0;
    (void)user_data;
    surface = gtk_native_get_surface(GTK_NATIVE(widget));
    if (surface == NULL || !GDK_IS_WAYLAND_TOPLEVEL(surface)) {
        return;
    }
    g_type_query(gdk_wayland_toplevel_get_type(), &toplevel_query);
    g_type_query(gdk_wayland_surface_get_type(), &surface_query);
    if (toplevel_query.instance_size != WAYLAND_TOPLEVEL_INSTANCE_SIZE ||
        surface_query.instance_size != WAYLAND_SURFACE_INSTANCE_SIZE) {
        return;
    }
    read_pointer(surface, WAYLAND_XDG_TOPLEVEL_OFFSET, &xdg_toplevel);
    if (xdg_toplevel != NULL) {
        return;
    }
    expected = gtk_window_get_title(GTK_WINDOW(widget));
    if (expected == NULL) {
        return;
    }
    read_pointer(surface, WAYLAND_TITLE_OFFSET, (void **)&title);
    if (title == NULL || strcmp(title, expected) != 0) {
        return;
    }
    memcpy(&decorated, (unsigned char *)surface + WAYLAND_DECORATED_OFFSET, sizeof decorated);
    if (decorated != 0 && decorated != 1) {
        return;
    }
    read_pointer(surface, WAYLAND_SESSION_ID_OFFSET, (void **)&session_name);
    if (session_name != NULL && !uuid_text(session_name)) {
        return;
    }
    stable = g_strdup("main");
    if (session_name != NULL) {
        g_free(session_name);
    }
    write_pointer(surface, WAYLAND_SESSION_ID_OFFSET, stable);
}

static int
install_wayland_session(GdkDisplay *display, struct xdg_session_v1 *session)
{
    GTypeQuery query;
    struct wl_display *wayland_display;
    struct wl_compositor *compositor;
    void *found_display = NULL;
    void *found_compositor = NULL;
    void *manager = NULL;
    void *existing = NULL;
    const char *manager_class;
    g_type_query(gdk_wayland_display_get_type(), &query);
    if (query.instance_size != WAYLAND_DISPLAY_INSTANCE_SIZE) {
        return 0;
    }
    if (!GDK_IS_WAYLAND_DISPLAY(display)) {
        return 0;
    }
    wayland_display = gdk_wayland_display_get_wl_display(display);
    compositor = gdk_wayland_display_get_wl_compositor(display);
    read_pointer(display, WAYLAND_DISPLAY_WL_OFFSET, &found_display);
    read_pointer(display, WAYLAND_DISPLAY_WL_OFFSET + 3 * (int)sizeof(void *), &found_compositor);
    if (found_display != wayland_display || found_compositor != compositor) {
        return 0;
    }
    read_pointer(display,
                 WAYLAND_DISPLAY_WL_OFFSET + (WAYLAND_SESSION_POINTER_INDEX - 1) * (int)sizeof(void *),
                 &manager);
    if (manager == NULL) {
        return 0;
    }
    manager_class = wl_proxy_get_class((struct wl_proxy *)manager);
    if (manager_class == NULL || strcmp(manager_class, "xdg_session_manager_v1") != 0) {
        return 0;
    }
    read_pointer(display,
                 WAYLAND_DISPLAY_WL_OFFSET + WAYLAND_SESSION_POINTER_INDEX * (int)sizeof(void *),
                 &existing);
    if (existing != NULL) {
        return 0;
    }
    write_pointer(display,
                  WAYLAND_DISPLAY_WL_OFFSET + WAYLAND_SESSION_POINTER_INDEX * (int)sizeof(void *),
                  session);
    return 1;
}

static void
session_created(void *data, struct xdg_session_v1 *session, const char *id)
{
    SessionEvents *events = data;
    (void)session;
    events->outcome = 1;
    free(events->id);
    events->id = NULL;
    if (id != NULL && utf8_text_ok(id, strlen(id))) {
        events->id = malloc(strlen(id) + 1);
        if (events->id != NULL) {
            memcpy(events->id, id, strlen(id) + 1);
        }
    }
}

static void
session_restored(void *data, struct xdg_session_v1 *session)
{
    SessionEvents *events = data;
    (void)session;
    events->outcome = 2;
}

static void
session_replaced(void *data, struct xdg_session_v1 *session)
{
    SessionEvents *events = data;
    (void)session;
    events->outcome = 3;
}

static const struct xdg_session_v1_listener session_listener = {
    session_created,
    session_restored,
    session_replaced
};

static void
registry_global(void *data, struct wl_registry *registry, uint32_t name,
                const char *interface, uint32_t version)
{
    struct xdg_session_manager_v1 **manager = data;
    if (*manager == NULL && strcmp(interface, xdg_session_manager_v1_interface.name) == 0 &&
        version >= 1) {
        *manager = wl_registry_bind(registry, name, &xdg_session_manager_v1_interface, 1);
    }
}

static void
registry_global_remove(void *data, struct wl_registry *registry, uint32_t name)
{
    (void)data;
    (void)registry;
    (void)name;
}

static const struct wl_registry_listener registry_listener = {
    registry_global,
    registry_global_remove
};

static int
wayland_prepare(GtkWindow *window, Geometry *state)
{
    GdkDisplay *display = gtk_widget_get_display(GTK_WIDGET(window));
    struct wl_display *wayland_display;
    struct wl_registry *registry;
    struct xdg_session_manager_v1 *manager = NULL;
    struct xdg_session_v1 *session;
    SessionEvents *events;
    const char *requested = NULL;
    if (!GDK_IS_WAYLAND_DISPLAY(display)) {
        return 0;
    }
    wayland_display = gdk_wayland_display_get_wl_display(display);
    if (wayland_display == NULL) {
        return 0;
    }
    registry = wl_display_get_registry(wayland_display);
    if (registry == NULL) {
        return 0;
    }
    wl_registry_add_listener(registry, &registry_listener, &manager);
    if (wl_display_roundtrip(wayland_display) < 0) {
        g_printerr("Could not restore the window session.\n");
        wl_registry_destroy(registry);
        return 0;
    }
    wl_registry_destroy(registry);
    if (manager == NULL) {
        return 0;
    }
    if (state->session_id != NULL && strcmp(state->session_id, "-") != 0 &&
        utf8_text_ok(state->session_id, strlen(state->session_id))) {
        requested = state->session_id;
    }
    events = calloc(1, sizeof *events);
    if (events == NULL) {
        xdg_session_manager_v1_destroy(manager);
        return 0;
    }
    if (requested != NULL) {
        events->id = malloc(strlen(requested) + 1);
        if (events->id != NULL) {
            memcpy(events->id, requested, strlen(requested) + 1);
        }
    }
    session = xdg_session_manager_v1_get_session(
        manager, XDG_SESSION_MANAGER_V1_REASON_LAUNCH, requested);
    xdg_session_v1_add_listener(session, &session_listener, events);
    xdg_session_manager_v1_destroy(manager);
    if (wl_display_roundtrip(wayland_display) < 0 ||
        (events->outcome != 1 && events->outcome != 2)) {
        g_printerr("Could not restore the window session.\n");
        xdg_session_v1_destroy(session);
        free(events->id);
        free(events);
        return 0;
    }
    if (!install_wayland_session(display, session)) {
        xdg_session_v1_destroy(session);
        free(events->id);
        free(events);
        return 0;
    }
    state->events = events;
    if (events->id != NULL) {
        free(state->session_id);
        state->session_id = malloc(strlen(events->id) + 1);
        if (state->session_id != NULL) {
            memcpy(state->session_id, events->id, strlen(events->id) + 1);
        }
    }
    g_signal_connect_after(window, "realize", G_CALLBACK(assign_stable_toplevel_name), NULL);
    return events->outcome == 2;
}

#endif

#ifdef MARINO_HAVE_X11

static int
read_x11_position(GtkWindow *window, int *x, int *y)
{
    GdkSurface *surface;
    Display *display;
    Window xid;
    Window child = 0;
    int root_x = 0;
    int root_y = 0;
    if (!gtk_widget_get_mapped(GTK_WIDGET(window))) {
        return 0;
    }
    surface = gtk_native_get_surface(GTK_NATIVE(window));
    if (surface == NULL || !GDK_IS_X11_SURFACE(surface)) {
        return 0;
    }
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    display = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
    xid = gdk_x11_surface_get_xid(surface);
G_GNUC_END_IGNORE_DEPRECATIONS
    if (display == NULL || xid == 0) {
        return 0;
    }
    if (!XTranslateCoordinates(display, xid, DefaultRootWindow(display), 0, 0,
                               &root_x, &root_y, &child)) {
        return 0;
    }
    *x = root_x;
    *y = root_y;
    return 1;
}

static void
move_x11_window(GtkWindow *window, int x, int y)
{
    GdkSurface *surface;
    Display *display;
    Window xid;
    Atom message;
    XClientMessageEvent event;
    surface = gtk_native_get_surface(GTK_NATIVE(window));
    if (surface == NULL || !GDK_IS_X11_SURFACE(surface)) {
        return;
    }
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    display = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
    xid = gdk_x11_surface_get_xid(surface);
G_GNUC_END_IGNORE_DEPRECATIONS
    if (display == NULL || xid == 0) {
        return;
    }
    memset(&event, 0, sizeof event);
    event.type = ClientMessage;
    event.window = xid;
    message = XInternAtom(display, "_NET_MOVERESIZE_WINDOW", False);
    event.message_type = message;
    event.format = 32;
    /* NorthWest gravity, application source, move X and Y. */
    event.data.l[0] = 1 | (1 << 8) | (3 << 12);
    event.data.l[1] = x;
    event.data.l[2] = y;
    XSendEvent(display, DefaultRootWindow(display), False,
               SubstructureRedirectMask | SubstructureNotifyMask, (XEvent *)&event);
    XMoveWindow(display, xid, x, y);
    XFlush(display);
}

#endif

static int
read_position(Geometry *state, int *x, int *y)
{
#ifdef MARINO_HAVE_X11
    return read_x11_position(state->window, x, y);
#else
    (void)state;
    (void)x;
    (void)y;
    return 0;
#endif
}

static void
remember_position(Geometry *state)
{
    int x = 0;
    int y = 0;
    if (read_position(state, &x, &y)) {
        state->x = x;
        state->y = y;
    }
}

static char *
geometry_directory_file(const char *project_name)
{
    return g_build_filename(g_get_user_data_dir(), "marino", project_name,
                            "window-geometry", NULL);
}

static int
window_is_maximized(GtkWindow *window)
{
    GdkSurface *surface;
    if (gtk_window_is_maximized(window)) {
        return 1;
    }
    if (!gtk_widget_get_mapped(GTK_WIDGET(window))) {
        return 0;
    }
    surface = gtk_native_get_surface(GTK_NATIVE(window));
    if (surface != NULL && GDK_IS_TOPLEVEL(surface) &&
        (gdk_toplevel_get_state(GDK_TOPLEVEL(surface)) & GDK_TOPLEVEL_STATE_MAXIMIZED) != 0) {
        return 1;
    }
    return 0;
}

static int
geometry_record(Geometry *state, int *x, int *y, int *width, int *height, int *maximized)
{
    int live_width = 0;
    int live_height = 0;
    int live_maximized;
    gtk_window_get_default_size(state->window, &live_width, &live_height);
    live_maximized = window_is_maximized(state->window);
    remember_position(state);
    /* The compositor confirms maximize after the window is shown. Until then,
     * keep the restored flag so the small initial size is not saved over it. */
    if (state->restore_maximized) {
        if (live_maximized) {
            state->restore_maximized = 0;
        } else {
            live_maximized = 1;
        }
    }
    *x = state->x;
    *y = state->y;
    *width = live_width;
    *height = live_height;
    *maximized = live_maximized;
    return *width >= GEOMETRY_MIN_WIDTH && *height >= GEOMETRY_MIN_HEIGHT;
}

static void
geometry_write(Geometry *state)
{
    int width = 0;
    int height = 0;
    int maximized = 0;
    int x = 0;
    int y = 0;
    const char *session;
    char *text;
    char *temporary;
    char *directory;
    GError *error = NULL;
    if (state->path == NULL || !geometry_record(state, &x, &y, &width, &height, &maximized)) {
        return;
    }
    session = state->session_id != NULL && state->session_id[0] != '\0' ? state->session_id : "-";
    if (x == state->saved_x && y == state->saved_y && width == state->saved_width &&
        height == state->saved_height && maximized == state->saved_maximized &&
        g_strcmp0(session, state->saved_session != NULL ? state->saved_session : "-") == 0) {
        return;
    }
    directory = g_path_get_dirname(state->path);
    g_mkdir_with_parents(directory, 0700);
    g_free(directory);
    text = g_strdup_printf("1\n%d %d %d %d %d\n%s\n", x, y, width, height, maximized, session);
    temporary = g_strconcat(state->path, ".tmp", NULL);
    if (!g_file_set_contents(temporary, text, -1, &error)) {
        g_clear_error(&error);
        g_free(text);
        g_free(temporary);
        return;
    }
    if (g_rename(temporary, state->path) != 0) {
        g_unlink(temporary);
        g_free(text);
        g_free(temporary);
        return;
    }
    g_free(temporary);
    g_free(text);
    state->saved_x = x;
    state->saved_y = y;
    state->saved_width = width;
    state->saved_height = height;
    state->saved_maximized = maximized;
    g_free(state->saved_session);
    state->saved_session = g_strdup(session);
}

static gboolean
save_later(gpointer user_data)
{
    Geometry *state = user_data;
    state->save_source = 0;
    if (!state->applying) {
        geometry_write(state);
    }
    return G_SOURCE_REMOVE;
}

static int
geometry_differs(Geometry *state)
{
    int width = 0;
    int height = 0;
    int maximized = 0;
    int x = 0;
    int y = 0;
    const char *session;
    if (!geometry_record(state, &x, &y, &width, &height, &maximized)) {
        return 0;
    }
    session = state->session_id != NULL && state->session_id[0] != '\0' ? state->session_id : "-";
    return x != state->saved_x || y != state->saved_y || width != state->saved_width ||
           height != state->saved_height || maximized != state->saved_maximized ||
           g_strcmp0(session, state->saved_session != NULL ? state->saved_session : "-") != 0;
}

static void
schedule_save(Geometry *state)
{
    if (state->applying || state->save_source != 0) {
        return;
    }
    state->save_source = g_timeout_add(400, save_later, state);
}

static gboolean
poll_geometry(gpointer user_data)
{
    Geometry *state = user_data;
    if (!state->applying && geometry_differs(state)) {
        schedule_save(state);
    }
    return G_SOURCE_CONTINUE;
}

static gboolean
end_applying(gpointer user_data)
{
    Geometry *state = user_data;
    state->apply_waits++;
    if (state->restore_maximized && !window_is_maximized(state->window) &&
        state->apply_waits < 5) {
        return G_SOURCE_CONTINUE;
    }
    state->restore_maximized = 0;
    state->applying_source = 0;
    state->applying = FALSE;
    schedule_save(state);
    return G_SOURCE_REMOVE;
}

static gboolean
on_close_request(GtkWindow *window, gpointer user_data)
{
    Geometry *state = user_data;
    (void)window;
    state->applying = FALSE;
    if (state->save_source != 0) {
        g_source_remove(state->save_source);
        state->save_source = 0;
    }
    geometry_write(state);
    return FALSE;
}

static void
clear_sources(Geometry *state)
{
    if (state->poll_source != 0) {
        g_source_remove(state->poll_source);
        state->poll_source = 0;
    }
    if (state->save_source != 0) {
        g_source_remove(state->save_source);
        state->save_source = 0;
    }
    if (state->move_source != 0) {
        g_source_remove(state->move_source);
        state->move_source = 0;
    }
    if (state->applying_source != 0) {
        g_source_remove(state->applying_source);
        state->applying_source = 0;
    }
}

static void
on_destroy(GtkWidget *widget, gpointer user_data)
{
    Geometry *state = user_data;
    (void)widget;
    state->applying = FALSE;
    clear_sources(state);
    geometry_write(state);
    g_free(state->path);
    g_free(state->session_id);
    g_free(state->saved_session);
    g_free(state);
}

#ifdef MARINO_HAVE_X11

static gboolean
move_again(gpointer user_data)
{
    Geometry *state = user_data;
    state->move_source = 0;
    if (state->move_on_map) {
        move_x11_window(state->window, state->move_x, state->move_y);
        state->move_on_map = FALSE;
    }
    return G_SOURCE_REMOVE;
}

static void
on_map_move(GtkWidget *widget, gpointer user_data)
{
    Geometry *state = user_data;
    (void)widget;
    if (!state->move_on_map) {
        return;
    }
    move_x11_window(state->window, state->move_x, state->move_y);
    if (state->move_source == 0) {
        state->move_source = g_timeout_add(100, move_again, state);
    }
}

#endif

static void
load_monitors(GdkDisplay *display, MonitorRect **monitors, int *count)
{
    GListModel *model = gdk_display_get_monitors(display);
    guint n = model != NULL ? g_list_model_get_n_items(model) : 0;
    guint index;
    *count = (int)n;
    *monitors = n > 0 ? g_new(MonitorRect, n) : NULL;
    for (index = 0; index < n; index++) {
        GdkMonitor *monitor = g_list_model_get_item(model, index);
        GdkRectangle geometry;
        gdk_monitor_get_geometry(monitor, &geometry);
        (*monitors)[index].x = geometry.x;
        (*monitors)[index].y = geometry.y;
        (*monitors)[index].width = geometry.width;
        (*monitors)[index].height = geometry.height;
        g_object_unref(monitor);
    }
}

static void
load_file(Geometry *state, int fallback_width, int fallback_height)
{
    char *text = NULL;
    int x = -1;
    int y = -1;
    int width = fallback_width;
    int height = fallback_height;
    int maximized = 0;
    char *session = NULL;
    state->x = -1;
    state->y = -1;
    state->loaded_x = -1;
    state->loaded_y = -1;
    state->loaded_width = fallback_width;
    state->loaded_height = fallback_height;
    state->loaded_maximized = 0;
    if (state->path == NULL || !g_file_get_contents(state->path, &text, NULL, NULL)) {
        return;
    }
    if (!parse_geometry_text(text, &x, &y, &width, &height, &maximized, &session)) {
        g_free(text);
        return;
    }
    g_free(text);
    state->x = x;
    state->y = y;
    state->loaded_x = x;
    state->loaded_y = y;
    state->loaded_width = width;
    state->loaded_height = height;
    state->loaded_maximized = maximized;
    state->session_id = session;
}

void
window_geometry_attach(GtkWindow *window, const char *project_name,
                       int default_width, int default_height)
{
    Geometry *state = g_new0(Geometry, 1);
    MonitorRect *monitors = NULL;
    int monitor_count = 0;
    Placement placement;
    state->window = window;
    state->path = geometry_directory_file(project_name);
    load_file(state, default_width, default_height);
    load_monitors(gtk_widget_get_display(GTK_WIDGET(window)), &monitors, &monitor_count);
    place_window(state->loaded_x, state->loaded_y, state->loaded_width, state->loaded_height,
                 state->loaded_maximized, monitors, monitor_count,
                 default_width, default_height, &placement);
    g_free(monitors);
    state->saved_x = state->loaded_x;
    state->saved_y = state->loaded_y;
    state->saved_width = state->loaded_width;
    state->saved_height = state->loaded_height;
    state->saved_maximized = state->loaded_maximized;
    state->saved_session = g_strdup(state->session_id != NULL ? state->session_id : "-");
#ifdef MARINO_HAVE_WAYLAND_SESSION
    /* The session id is recorded for the compositor. A restored session object
     * does not mean this window came back maximized, so the saved placement is
     * applied either way. */
    wayland_prepare(window, state);
#endif
    state->applying = TRUE;
    state->restore_maximized = placement.maximized;
    gtk_window_set_default_size(window, placement.width, placement.height);
    if (placement.maximized) {
        gtk_window_maximize(window);
    }
#ifdef MARINO_HAVE_X11
    if (placement.has_position && !placement.maximized &&
        GDK_IS_X11_DISPLAY(gtk_widget_get_display(GTK_WIDGET(window)))) {
        state->move_on_map = TRUE;
        state->move_x = placement.x;
        state->move_y = placement.y;
        g_signal_connect(window, "map", G_CALLBACK(on_map_move), state);
    }
#endif
    g_signal_connect(window, "close-request", G_CALLBACK(on_close_request), state);
    g_signal_connect(window, "destroy", G_CALLBACK(on_destroy), state);
    state->poll_source = g_timeout_add(500, poll_geometry, state);
    state->applying_source = g_timeout_add(1000, end_applying, state);
}

#endif
