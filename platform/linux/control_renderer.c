#include "control_renderer.h"
#include "button_icons.h"
#include "javascript_highlight.h"

#include "marino_capabilities.h"
#include "ui_config.h"
#if MARINO_CAP_GRAPHICS
#include "graphics_view.h"
#endif

#include <math.h>
#include <string.h>

typedef struct {
    GtkWidget *status;
    char *label;
    ActionRuntime *runtime;
    char *control_id;
    const char *event_type;
} StatusBinding;

typedef struct {
    GtkWidget *status;
    char *clicked_text;
    ActionRuntime *runtime;
    char *control_id;
    gboolean keep_icon;
} ButtonBinding;

typedef struct {
    ActionRuntime *runtime;
    char *control_id;
    char *event_type;
} DeferredAction;

typedef struct {
    StatusBinding *binding;
    char *option;
} RadioBinding;

/* GTK size requests are minimums, so maxWidth needs a container that caps allocation. */
typedef struct {
    GtkWidget parent_instance;
    GtkWidget *child;
    int max_width;
    gboolean centered;
} MaxWidthContainer;

typedef struct {
    GtkWidgetClass parent_class;
} MaxWidthContainerClass;

G_DEFINE_TYPE(MaxWidthContainer, max_width_container, GTK_TYPE_WIDGET)

static int
max_width_container_total_width(MaxWidthContainer *container)
{
    return container->max_width +
        gtk_widget_get_margin_start(container->child) +
        gtk_widget_get_margin_end(container->child);
}

static void
max_width_container_measure(GtkWidget *widget,
                            GtkOrientation orientation,
                            int for_size,
                            int *minimum,
                            int *natural,
                            int *minimum_baseline,
                            int *natural_baseline)
{
    MaxWidthContainer *container = (MaxWidthContainer *) widget;
    int child_for_size = for_size;
    if (orientation == GTK_ORIENTATION_VERTICAL && for_size >= 0) {
        child_for_size = MIN(for_size, max_width_container_total_width(container));
    }
    gtk_widget_measure(container->child, orientation, child_for_size,
                       minimum, natural, minimum_baseline, natural_baseline);
    if (orientation == GTK_ORIENTATION_HORIZONTAL) {
        /* The cap is the width the column asks for. A horizontal parent then
         * keeps a non-expanding column at that width instead of the text's
         * narrower natural size, and still cannot give it more than the cap. */
        int limit = max_width_container_total_width(container);
        if (minimum != NULL) *minimum = MIN(*minimum, limit);
        if (natural != NULL) *natural = limit;
    }
}

static GtkSizeRequestMode
max_width_container_get_request_mode(GtkWidget *widget)
{
    MaxWidthContainer *container = (MaxWidthContainer *) widget;
    return gtk_widget_get_request_mode(container->child);
}

static void
max_width_container_size_allocate(GtkWidget *widget,
                                  int width,
                                  int height,
                                  int baseline)
{
    MaxWidthContainer *container = (MaxWidthContainer *) widget;
    int child_width = MIN(width, max_width_container_total_width(container));
    int x = container->centered ? (width - child_width) / 2 : 0;
    graphene_point_t point = GRAPHENE_POINT_INIT(x, 0);
    GskTransform *transform = gsk_transform_translate(NULL, &point);
    gtk_widget_allocate(container->child, child_width, height, baseline, transform);
}

static void
max_width_container_snapshot(GtkWidget *widget, GtkSnapshot *snapshot)
{
    MaxWidthContainer *container = (MaxWidthContainer *) widget;
    gtk_widget_snapshot_child(widget, container->child, snapshot);
}

static void
max_width_container_dispose(GObject *object)
{
    MaxWidthContainer *container = (MaxWidthContainer *) object;
    if (container->child != NULL) {
        gtk_widget_unparent(container->child);
        container->child = NULL;
    }
    G_OBJECT_CLASS(max_width_container_parent_class)->dispose(object);
}

static void
max_width_container_class_init(MaxWidthContainerClass *class)
{
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(class);
    G_OBJECT_CLASS(class)->dispose = max_width_container_dispose;
    widget_class->get_request_mode = max_width_container_get_request_mode;
    widget_class->measure = max_width_container_measure;
    widget_class->size_allocate = max_width_container_size_allocate;
    widget_class->snapshot = max_width_container_snapshot;
    gtk_widget_class_set_css_name(widget_class, "maxwidthcontainer");
}

static void
max_width_container_init(MaxWidthContainer *container)
{
    (void) container;
}

static GtkWidget *
max_width_container_new(GtkWidget *child, int max_width, gboolean centered)
{
    MaxWidthContainer *container =
        g_object_new(max_width_container_get_type(), NULL);
    container->child = child;
    container->max_width = max_width;
    container->centered = centered;
    gtk_widget_set_parent(child, GTK_WIDGET(container));
    return GTK_WIDGET(container);
}

static void
max_width_container_set_max_width(GtkWidget *widget, int max_width)
{
    MaxWidthContainer *container = (MaxWidthContainer *) widget;
    if (container->max_width != max_width) {
        container->max_width = max_width;
        gtk_widget_queue_resize(widget);
    }
}

/* A percentage width cannot be a size request. The request is a minimum, and
 * the window copies that minimum while its horizontal scrollbar policy is
 * NEVER, so a width taken from the current parent could never shrink. */
typedef struct {
    GtkWidget parent_instance;
    GtkWidget *child;
    double percent;
    gboolean centered;
} PercentWidth;

typedef struct {
    GtkWidgetClass parent_class;
} PercentWidthClass;

G_DEFINE_TYPE(PercentWidth, percent_width, GTK_TYPE_WIDGET)

static void
percent_width_measure(GtkWidget *widget,
                      GtkOrientation orientation,
                      int for_size,
                      int *minimum,
                      int *natural,
                      int *minimum_baseline,
                      int *natural_baseline)
{
    PercentWidth *self = (PercentWidth *) widget;
    int child_for_size = for_size;
    if (orientation == GTK_ORIENTATION_VERTICAL && for_size >= 0) {
        child_for_size = MAX(1, (int) (for_size * self->percent / 100.0 + 0.5));
    }
    gtk_widget_measure(self->child, orientation, child_for_size,
                       minimum, natural, minimum_baseline, natural_baseline);
    if (orientation == GTK_ORIENTATION_HORIZONTAL) {
        int extra = gtk_widget_get_margin_start(self->child) +
            gtk_widget_get_margin_end(self->child);
        if (minimum != NULL) *minimum += extra;
        if (natural != NULL) *natural += extra;
    } else {
        int extra = gtk_widget_get_margin_top(self->child) +
            gtk_widget_get_margin_bottom(self->child);
        if (minimum != NULL) *minimum += extra;
        if (natural != NULL) *natural += extra;
    }
}

static GtkSizeRequestMode
percent_width_get_request_mode(GtkWidget *widget)
{
    return gtk_widget_get_request_mode(((PercentWidth *) widget)->child);
}

static void
percent_width_compute_expand(GtkWidget *widget,
                             gboolean *hexpand,
                             gboolean *vexpand)
{
    PercentWidth *self = (PercentWidth *) widget;
    *hexpand = FALSE;
    *vexpand = gtk_widget_compute_expand(self->child, GTK_ORIENTATION_VERTICAL);
}

static void
percent_width_size_allocate(GtkWidget *widget,
                            int width,
                            int height,
                            int baseline)
{
    PercentWidth *self = (PercentWidth *) widget;
    int start = gtk_widget_get_margin_start(self->child);
    int end = gtk_widget_get_margin_end(self->child);
    int top = gtk_widget_get_margin_top(self->child);
    int bottom = gtk_widget_get_margin_bottom(self->child);
    int inner_width = MAX(1, width - start - end);
    int child_width = self->percent >= 100.0
        ? inner_width
        : MAX(1, (int) (inner_width * self->percent / 100.0 + 0.5));
    child_width = MIN(child_width, inner_width);
    int x = start;
    if (self->centered) {
        x += (inner_width - child_width) / 2;
    }
    graphene_point_t point = GRAPHENE_POINT_INIT((float) x, (float) top);
    GskTransform *transform = gsk_transform_translate(NULL, &point);
    gtk_widget_allocate(self->child, child_width,
                        MAX(1, height - top - bottom), baseline, transform);
}

static void
percent_width_snapshot(GtkWidget *widget, GtkSnapshot *snapshot)
{
    gtk_widget_snapshot_child(widget, ((PercentWidth *) widget)->child, snapshot);
}

static void
percent_width_dispose(GObject *object)
{
    PercentWidth *self = (PercentWidth *) object;
    if (self->child != NULL) {
        gtk_widget_unparent(self->child);
        self->child = NULL;
    }
    G_OBJECT_CLASS(percent_width_parent_class)->dispose(object);
}

static void
percent_width_class_init(PercentWidthClass *class)
{
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(class);
    G_OBJECT_CLASS(class)->dispose = percent_width_dispose;
    widget_class->get_request_mode = percent_width_get_request_mode;
    widget_class->compute_expand = percent_width_compute_expand;
    widget_class->measure = percent_width_measure;
    widget_class->size_allocate = percent_width_size_allocate;
    widget_class->snapshot = percent_width_snapshot;
    gtk_widget_class_set_css_name(widget_class, "percentwidth");
}

static void
percent_width_init(PercentWidth *self)
{
    (void) self;
}

/* gtk_widget_allocate() shrinks a child to its natural size unless the
 * child fills. These containers pass an explicit rectangle, and the
 * child's own start or center alignment must not undo it. */
static void
fill_explicit_child(GtkWidget *child)
{
    gtk_widget_set_halign(child, GTK_ALIGN_FILL);
    gtk_widget_set_valign(child, GTK_ALIGN_FILL);
}

static GtkWidget *
percent_width_new(GtkWidget *child, double percent, gboolean centered)
{
    PercentWidth *self = g_object_new(percent_width_get_type(), NULL);
    self->child = child;
    self->percent = percent;
    self->centered = centered;
    fill_explicit_child(child);
    gtk_widget_set_parent(child, GTK_WIDGET(self));
    return GTK_WIDGET(self);
}

/* The fitted rectangle is the natural size. Its width minimum stays small so
 * the window can shrink after it has been stretched. */
typedef struct {
    GtkWidget parent_instance;
    GtkWidget *child;
    double ratio;
    int content_width;
    int content_height;
} AspectFitContainer;

typedef struct {
    GtkWidgetClass parent_class;
} AspectFitContainerClass;

G_DEFINE_TYPE(AspectFitContainer, aspect_fit_container, GTK_TYPE_WIDGET)

static void
aspect_fit_container_measure(GtkWidget *widget,
                             GtkOrientation orientation,
                             int for_size,
                             int *minimum,
                             int *natural,
                             int *minimum_baseline,
                             int *natural_baseline)
{
    AspectFitContainer *self = (AspectFitContainer *) widget;
    (void) for_size;
    int width = MAX(1, self->content_width);
    int height = MAX(1, self->content_height);
    if (orientation == GTK_ORIENTATION_HORIZONTAL) {
        if (minimum != NULL) *minimum = 1;
        if (natural != NULL) *natural = width;
    } else {
        if (minimum != NULL) *minimum = height;
        if (natural != NULL) *natural = height;
    }
    if (minimum_baseline != NULL) *minimum_baseline = -1;
    if (natural_baseline != NULL) *natural_baseline = -1;
}

static void
aspect_fit_container_size_allocate(GtkWidget *widget,
                                   int width,
                                   int height,
                                   int baseline)
{
    AspectFitContainer *self = (AspectFitContainer *) widget;
    /* No square is known yet. Allocating the grid at 1px makes GTK measure
     * boxes below their minimum and warn. */
    if (self->content_width <= 0 || self->content_height <= 0 ||
        !gtk_widget_get_child_visible(self->child)) {
        return;
    }
    int fit_width = width;
    int fit_height = height;
    if (self->content_width > 0) {
        fit_width = MIN(fit_width, self->content_width);
    }
    if (self->content_height > 0) {
        fit_height = MIN(fit_height, self->content_height);
    }
    fit_width = MAX(1, fit_width);
    fit_height = MAX(1, fit_height);
    double by_width = fit_width / self->ratio;
    if (by_width <= fit_height) {
        fit_height = MAX(1, (int) (by_width + 0.5));
    } else {
        fit_width = MAX(1, (int) (fit_height * self->ratio + 0.5));
    }
    int x = MAX(0, (width - fit_width) / 2);
    graphene_point_t point = GRAPHENE_POINT_INIT((float) x, 0);
    GskTransform *transform = gsk_transform_translate(NULL, &point);
    gtk_widget_allocate(self->child, fit_width, fit_height, baseline, transform);
}

static void
aspect_fit_container_snapshot(GtkWidget *widget, GtkSnapshot *snapshot)
{
    gtk_widget_snapshot_child(
        widget, ((AspectFitContainer *) widget)->child, snapshot);
}

static void
aspect_fit_container_dispose(GObject *object)
{
    AspectFitContainer *self = (AspectFitContainer *) object;
    if (self->child != NULL) {
        gtk_widget_unparent(self->child);
        self->child = NULL;
    }
    G_OBJECT_CLASS(aspect_fit_container_parent_class)->dispose(object);
}

static void
aspect_fit_container_class_init(AspectFitContainerClass *class)
{
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(class);
    G_OBJECT_CLASS(class)->dispose = aspect_fit_container_dispose;
    widget_class->measure = aspect_fit_container_measure;
    widget_class->size_allocate = aspect_fit_container_size_allocate;
    widget_class->snapshot = aspect_fit_container_snapshot;
    gtk_widget_class_set_css_name(widget_class, "aspectfit");
}

static void
aspect_fit_container_init(AspectFitContainer *self)
{
    (void) self;
}

static GtkWidget *
aspect_fit_container_new(GtkWidget *child, double ratio)
{
    AspectFitContainer *self = g_object_new(aspect_fit_container_get_type(), NULL);
    self->child = child;
    self->ratio = ratio;
    fill_explicit_child(child);
    gtk_widget_set_child_visible(child, FALSE);
    gtk_widget_set_parent(child, GTK_WIDGET(self));
    return GTK_WIDGET(self);
}

static void
aspect_fit_container_set_content_size(GtkWidget *widget, int width, int height)
{
    if (!G_TYPE_CHECK_INSTANCE_TYPE(widget, aspect_fit_container_get_type())) {
        return;
    }
    AspectFitContainer *self = (AspectFitContainer *) widget;
    if (ABS(self->content_width - width) <= 1 &&
        ABS(self->content_height - height) <= 1) {
        return;
    }
    self->content_width = MAX(1, width);
    self->content_height = MAX(1, height);
    if (!gtk_widget_get_child_visible(self->child)) {
        gtk_widget_set_child_visible(self->child, TRUE);
    }
    gtk_widget_queue_resize(widget);
}

static void
free_status_binding(gpointer user_data, GClosure *closure)
{
    (void) closure;
    StatusBinding *binding = user_data;
    g_free(binding->label);
    g_free(binding->control_id);
    g_free(binding);
}

static void
free_button_binding(gpointer user_data, GClosure *closure)
{
    (void) closure;
    ButtonBinding *binding = user_data;
    g_free(binding->clicked_text);
    g_free(binding->control_id);
    g_free(binding);
}

static void defer_action(ActionRuntime *runtime,
                         const char *control_id,
                         const char *event_type);

void
control_renderer_set_status(GtkWidget *status, const char *text)
{
    const char *source = text == NULL ? "" : text;
    const char *end = source;
    char *single;
    char *cursor;
    int chars = 0;
    if (status == NULL) return;
    while (*end != '\0' && chars < 240) {
        end = g_utf8_next_char(end);
        chars++;
    }
    single = g_strndup(source, (gsize) (end - source));
    for (cursor = single; *cursor != '\0'; cursor++) {
        if (*cursor == '\n' || *cursor == '\r' || *cursor == '\t') {
            *cursor = ' ';
        }
    }
    gtk_label_set_text(GTK_LABEL(status), single);
    g_free(single);
}

static void
set_status(StatusBinding *binding, const char *value)
{
    if (binding->status != NULL) {
        char *message = g_strdup_printf("%s: %s", binding->label, value);
        control_renderer_set_status(binding->status, message);
        g_free(message);
    }
    if (binding->event_type != NULL) {
        action_runtime_invoke(binding->runtime, binding->control_id,
                              binding->event_type);
    }
}

static void
on_button_clicked(GtkButton *button, gpointer user_data)
{
    ButtonBinding *binding = user_data;
    (void) button;
    control_renderer_set_status(binding->status, binding->clicked_text);
    defer_action(binding->runtime, binding->control_id, "click");
}

static void
on_combo_changed(GObject *object, GParamSpec *property, gpointer user_data)
{
    (void) property;
    StatusBinding *binding = user_data;
    if (action_runtime_is_updating(binding->runtime)) {
        return;
    }
    GtkStringObject *selected =
        GTK_STRING_OBJECT(gtk_drop_down_get_selected_item(GTK_DROP_DOWN(object)));
    if (selected != NULL) {
        set_status(binding, gtk_string_object_get_string(selected));
    }
}

static void
on_entry_changed(GtkEditable *editable, gpointer user_data)
{
    if (GTK_IS_ENTRY(editable) && !gtk_entry_get_visibility(GTK_ENTRY(editable))) {
        StatusBinding *binding = user_data;
        if (binding->status != NULL) {
            char *message = g_strdup_printf("%s: hidden", binding->label);
            control_renderer_set_status(binding->status, message);
            g_free(message);
        }
        if (binding->event_type != NULL) {
            action_runtime_invoke(binding->runtime, binding->control_id,
                                  binding->event_type);
        }
        return;
    }
    set_status(user_data, gtk_editable_get_text(editable));
}

static gboolean
invoke_deferred_action(gpointer user_data)
{
    DeferredAction *action = user_data;
    action_runtime_invoke(action->runtime, action->control_id, action->event_type);
    return G_SOURCE_REMOVE;
}

static void
free_deferred_action(gpointer user_data)
{
    DeferredAction *action = user_data;
    g_free(action->control_id);
    g_free(action->event_type);
    g_free(action);
}

static void
defer_action(ActionRuntime *runtime, const char *control_id, const char *event_type)
{
    DeferredAction *action = g_new0(DeferredAction, 1);
    action->runtime = runtime;
    action->control_id = g_strdup(control_id);
    action->event_type = g_strdup(event_type);
    g_idle_add_full(G_PRIORITY_DEFAULT, invoke_deferred_action,
                    action, free_deferred_action);
}

static void
on_entry_activated(GtkEntry *entry, gpointer user_data)
{
    (void) entry;
    StatusBinding *binding = user_data;
    defer_action(binding->runtime, binding->control_id, "enter");
}

static void
on_text_buffer_changed(GtkTextBuffer *buffer, gpointer user_data)
{
    if (g_object_get_data(G_OBJECT(buffer), "marino-javascript") != NULL) {
        javascript_highlight_buffer(buffer);
    }
    if (g_object_get_data(G_OBJECT(buffer), "marino-read-only") != NULL) {
        return;
    }
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_bounds(buffer, &start, &end);
    char *text = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
    set_status(user_data, text);
    g_free(text);
}

static void
on_checkbox_toggled(GtkCheckButton *button, gpointer user_data)
{
    StatusBinding *binding = user_data;
    set_status(binding, gtk_check_button_get_active(button) ? "on" : "off");
}

static void
free_radio_binding(gpointer user_data, GClosure *closure)
{
    (void) closure;
    RadioBinding *binding = user_data;
    free_status_binding(binding->binding, NULL);
    g_free(binding->option);
    g_free(binding);
}

static void
on_radio_toggled(GtkCheckButton *button, gpointer user_data)
{
    if (gtk_check_button_get_active(button)) {
        RadioBinding *binding = user_data;
        set_status(binding->binding, binding->option);
    }
}

static void
on_slider_changed(GtkRange *range, gpointer user_data)
{
    StatusBinding *binding = user_data;
    char *value = g_strdup_printf("%d", (int) gtk_range_get_value(range));
    set_status(binding, value);
    g_free(value);
}

/* Hide the dialog instead of destroying it, so it can open again. */
static gboolean
on_dialog_close_request(GtkWindow *window, gpointer user_data)
{
    (void) user_data;
    gtk_widget_set_visible(GTK_WIDGET(window), FALSE);
    return TRUE;
}

static void
on_list_selected(GtkListBox *list_box, GtkListBoxRow *row, gpointer user_data)
{
    (void) list_box;
    StatusBinding *binding = user_data;
    if (row == NULL || action_runtime_is_updating(binding->runtime)) {
        return;
    }
    GtkWidget *label = gtk_list_box_row_get_child(row);
    set_status(binding, gtk_label_get_text(GTK_LABEL(label)));
}

static StatusBinding *
new_status_binding(GtkWidget *status,
                   const char *label,
                   ActionRuntime *runtime,
                   const char *control_id,
                   const char *event_type)
{
    StatusBinding *binding = g_new0(StatusBinding, 1);
    binding->status = status;
    binding->label = g_strdup(label);
    binding->runtime = runtime;
    binding->control_id = g_strdup(control_id);
    binding->event_type = event_type;
    return binding;
}

/* The closed label is created when the dropdown is rooted, after the model
 * is filled. Walking the tree at fill time misses that label, so the combo
 * keeps the full option as its minimum width. The factory ellipsizes every
 * closed label it creates. */
static void
combo_closed_setup(GtkSignalListItemFactory *factory,
                   GtkListItem *item,
                   gpointer user_data)
{
    GtkWidget *label = gtk_label_new(NULL);
    gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_widget_set_hexpand(label, TRUE);
    gtk_widget_set_halign(label, GTK_ALIGN_FILL);
    gtk_list_item_set_child(item, label);
    (void) factory;
    (void) user_data;
}

static void
combo_closed_bind(GtkSignalListItemFactory *factory,
                  GtkListItem *item,
                  gpointer user_data)
{
    GtkWidget *label = gtk_list_item_get_child(item);
    GObject *object = gtk_list_item_get_item(item);
    const char *text = "";
    if (GTK_IS_STRING_OBJECT(object)) {
        const char *value = gtk_string_object_get_string(GTK_STRING_OBJECT(object));
        if (value != NULL) {
            text = value;
        }
    }
    gtk_label_set_text(GTK_LABEL(label), text);
    (void) factory;
    (void) user_data;
}

void
control_renderer_ellipsize_combo(GtkWidget *combo)
{
    GtkDropDown *dropdown;
    GtkListItemFactory *popup_factory;
    GtkListItemFactory *closed_factory;
    if (combo == NULL || !GTK_IS_DROP_DOWN(combo)) {
        return;
    }
    if (g_object_get_data(G_OBJECT(combo), "marino-ellipsize-combo") != NULL) {
        return;
    }
    g_object_set_data(G_OBJECT(combo), "marino-ellipsize-combo",
                      GINT_TO_POINTER(1));
    dropdown = GTK_DROP_DOWN(combo);
    popup_factory = gtk_drop_down_get_factory(dropdown);
    /* The popup keeps the default factory, so it can grow to the full
     * option text. Sharing the closed factory would ellipsize that menu. */
    if (gtk_drop_down_get_list_factory(dropdown) == NULL &&
        popup_factory != NULL) {
        gtk_drop_down_set_list_factory(dropdown, popup_factory);
    }
    closed_factory = gtk_signal_list_item_factory_new();
    g_signal_connect(closed_factory, "setup",
                     G_CALLBACK(combo_closed_setup), NULL);
    g_signal_connect(closed_factory, "bind",
                     G_CALLBACK(combo_closed_bind), NULL);
    gtk_drop_down_set_factory(dropdown, closed_factory);
    g_object_unref(closed_factory);
}

static GtkWidget *
labeled_control(const char *label, GtkWidget *control)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *caption = gtk_label_new(label);
    gtk_widget_set_halign(caption, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(box), caption);
    gtk_box_append(GTK_BOX(box), control);
    return box;
}

static gboolean
in_window_chrome(GtkWidget *widget)
{
    for (GtkWidget *ancestor = widget;
         ancestor != NULL;
         ancestor = gtk_widget_get_parent(ancestor)) {
        if (GTK_IS_HEADER_BAR(ancestor) || GTK_IS_WINDOW_CONTROLS(ancestor)) {
            return TRUE;
        }
    }
    return FALSE;
}

/* "pointer" is the pointing-hand cursor. Title-bar buttons keep the arrow. */
void
control_renderer_use_pointing_hand(GtkWidget *widget)
{
    if (widget == NULL) {
        return;
    }
    if (GTK_IS_BUTTON(widget) && !in_window_chrome(widget)) {
        gtk_widget_set_cursor_from_name(widget, "pointer");
    }
    for (GtkWidget *child = gtk_widget_get_first_child(widget);
         child != NULL;
         child = gtk_widget_get_next_sibling(child)) {
        control_renderer_use_pointing_hand(child);
    }
}

void
control_renderer_use_pointing_hand_on_windows(void)
{
    GListModel *toplevels = gtk_window_get_toplevels();
    guint count = g_list_model_get_n_items(toplevels);
    for (guint index = 0; index < count; index++) {
        GtkWidget *window = g_list_model_get_item(toplevels, index);
        control_renderer_use_pointing_hand(window);
        g_object_unref(window);
    }
}

/* 1 = eye icon, 2 = Show/Hide text when the icon theme has no eye. */
static GtkWidget *
password_toggle_button(GtkWidget *entry)
{
    GtkWidget *parent = gtk_widget_get_parent(entry);
    if (parent == NULL) {
        return NULL;
    }
    for (GtkWidget *child = gtk_widget_get_first_child(parent);
         child != NULL;
         child = gtk_widget_get_next_sibling(child)) {
        if (GTK_IS_BUTTON(child) &&
            g_object_get_data(G_OBJECT(child), "marino-password-toggle") != NULL) {
            return child;
        }
    }
    return NULL;
}

static void
sync_password_toggle(GtkEntry *entry)
{
    GtkWidget *button = password_toggle_button(GTK_WIDGET(entry));
    if (button == NULL) {
        return;
    }
    gboolean shown = gtk_entry_get_visibility(entry);
    gboolean eye = GPOINTER_TO_INT(
        g_object_get_data(G_OBJECT(button), "marino-password-toggle")) == 1;
    if (eye) {
        gtk_button_set_icon_name(
            GTK_BUTTON(button),
            shown ? "view-conceal-symbolic" : "view-reveal-symbolic");
    } else {
        gtk_button_set_label(GTK_BUTTON(button), shown ? "Hide" : "Show");
    }
    const char *name = shown ? "Hide password" : "Show password";
    gtk_widget_set_tooltip_text(button, name);
    gtk_accessible_update_property(
        GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, name, -1);
}

static void
on_password_toggle_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    GtkEntry *entry = GTK_ENTRY(user_data);
    gtk_entry_set_visibility(entry, !gtk_entry_get_visibility(entry));
}

static void
on_password_visibility_changed(GObject *object, GParamSpec *pspec, gpointer user_data)
{
    (void) pspec;
    (void) user_data;
    sync_password_toggle(GTK_ENTRY(object));
}

static GtkWidget *
password_entry_row(GtkWidget *entry)
{
    GtkIconTheme *theme =
        gtk_icon_theme_get_for_display(gtk_widget_get_display(entry));
    gboolean eye = gtk_icon_theme_has_icon(theme, "view-reveal-symbolic") &&
        gtk_icon_theme_has_icon(theme, "view-conceal-symbolic");
    GtkWidget *button = eye
        ? gtk_button_new_from_icon_name("view-reveal-symbolic")
        : gtk_button_new_with_label("Show");
    g_object_set_data(
        G_OBJECT(button), "marino-password-toggle", GINT_TO_POINTER(eye ? 1 : 2));
    control_renderer_use_pointing_hand(button);
    gtk_widget_set_valign(button, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(entry, TRUE);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_hexpand(row, TRUE);
    gtk_box_append(GTK_BOX(row), entry);
    gtk_box_append(GTK_BOX(row), button);
    g_signal_connect(button, "clicked", G_CALLBACK(on_password_toggle_clicked), entry);
    g_signal_connect(entry, "notify::visibility",
                     G_CALLBACK(on_password_visibility_changed), NULL);
    sync_password_toggle(GTK_ENTRY(entry));
    return row;
}

static char *theme_background = NULL;
static char *theme_foreground = NULL;

/* Linearized sRGB channels, scaled by 1,000,000. */
static const unsigned linear_srgb[256] = {
    0, 304, 607, 911, 1214, 1518, 1821, 2125,
    2428, 2732, 3035, 3347, 3677, 4025, 4391, 4777,
    5182, 5605, 6049, 6512, 6995, 7499, 8023, 8568,
    9134, 9721, 10330, 10960, 11612, 12286, 12983, 13702,
    14444, 15209, 15996, 16807, 17642, 18500, 19382, 20289,
    21219, 22174, 23153, 24158, 25187, 26241, 27321, 28426,
    29557, 30713, 31896, 33105, 34340, 35601, 36889, 38204,
    39546, 40915, 42311, 43735, 45186, 46665, 48172, 49707,
    51269, 52861, 54480, 56128, 57805, 59511, 61246, 63010,
    64803, 66626, 68478, 70360, 72272, 74214, 76185, 78187,
    80220, 82283, 84376, 86500, 88656, 90842, 93059, 95307,
    97587, 99899, 102242, 104616, 107023, 109462, 111932, 114435,
    116971, 119538, 122139, 124772, 127438, 130136, 132868, 135633,
    138432, 141263, 144128, 147027, 149960, 152926, 155926, 158961,
    162029, 165132, 168269, 171441, 174647, 177888, 181164, 184475,
    187821, 191202, 194618, 198069, 201556, 205079, 208637, 212231,
    215861, 219526, 223228, 226966, 230740, 234551, 238398, 242281,
    246201, 250158, 254152, 258183, 262251, 266356, 270498, 274677,
    278894, 283149, 287441, 291771, 296138, 300544, 304987, 309469,
    313989, 318547, 323143, 327778, 332452, 337164, 341914, 346704,
    351533, 356400, 361307, 366253, 371238, 376262, 381326, 386429,
    391572, 396755, 401978, 407240, 412543, 417885, 423268, 428690,
    434154, 439657, 445201, 450786, 456411, 462077, 467784, 473531,
    479320, 485150, 491021, 496933, 502886, 508881, 514918, 520996,
    527115, 533276, 539479, 545724, 552011, 558340, 564712, 571125,
    577580, 584078, 590619, 597202, 603827, 610496, 617207, 623960,
    630757, 637597, 644480, 651406, 658375, 665387, 672443, 679542,
    686685, 693872, 701102, 708376, 715694, 723055, 730461, 737910,
    745404, 752942, 760525, 768151, 775822, 783538, 791298, 799103,
    806952, 814847, 822786, 830770, 838799, 846873, 854993, 863157,
    871367, 879622, 887923, 896269, 904661, 913099, 921582, 930111,
    938686, 947307, 955973, 964686, 973445, 982251, 991102, 1000000
};

void
control_renderer_set_theme(const char *background, const char *foreground)
{
    g_free(theme_background);
    g_free(theme_foreground);
    theme_background = g_strdup(background);
    theme_foreground = g_strdup(foreground);
}

const char *
control_renderer_contrast_foreground(const char *color)
{
    if (color == NULL || color[0] != '#' || strlen(color) != 7) {
        return "#000000";
    }
    unsigned channels[3];
    for (int index = 0; index < 3; index++) {
        int high = g_ascii_xdigit_value(color[1 + index * 2]);
        int low = g_ascii_xdigit_value(color[2 + index * 2]);
        if (high < 0 || low < 0) {
            return "#000000";
        }
        channels[index] = (unsigned) (high * 16 + low);
    }
    unsigned long luminance =
        (2126UL * linear_srgb[channels[0]] +
         7152UL * linear_srgb[channels[1]] +
         722UL * linear_srgb[channels[2]]) / 10000UL;
    return luminance > 179128UL ? "#000000" : "#FFFFFF";
}

void
control_renderer_style_widget(GtkWidget *widget,
                              const char *background,
                              const char *foreground)
{
    if (widget == NULL || (background == NULL && foreground == NULL)) {
        return;
    }
    static guint style_id;
    char *class_name = g_strdup_printf("marino-color-%u", ++style_id);
    GString *css = g_string_new("");
    g_string_append_printf(css, ".%s {", class_name);
    if (background != NULL) {
        g_string_append_printf(
            css, " background-color: %s; background-image: none;", background);
    }
    if (foreground != NULL) {
        /* Leave caret-color unset. A dark caret-color inherits into a text
         * view, and the theme draws that view with light text on a dark
         * background without replacing the caret, so the caret disappears.
         * An unset caret uses the text view's own color. */
        g_string_append_printf(css, " color: %s;", foreground);
    }
    g_string_append(css, " }");
    if (background != NULL && foreground != NULL) {
        g_string_append_printf(
            css, " .%s:selected { outline: 2px solid %s; outline-offset: -2px; }",
            class_name, foreground);
    }
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_data(provider, css->str, -1);
    gtk_style_context_add_provider_for_display(
        gtk_widget_get_display(widget),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    gtk_widget_add_css_class(widget, class_name);
    g_object_unref(provider);
    g_string_free(css, TRUE);
    g_free(class_name);
}

static void
style_border(GtkWidget *widget, const char *style, int width, const char *color)
{
    if (widget == NULL || style == NULL || color == NULL ||
        g_str_equal(style, "none")) {
        return;
    }
    static guint border_id;
    char *class_name = g_strdup_printf("marino-border-%u", ++border_id);
    char *css = g_strdup_printf(".%s { border: %dpx %s %s; }",
                                class_name, width, style, color);
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(provider, css);
    gtk_style_context_add_provider_for_display(
        gtk_widget_get_display(widget),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    gtk_widget_add_css_class(widget, class_name);
    g_object_unref(provider);
    g_free(css);
    g_free(class_name);
}

static void
style_font(GtkWidget *widget, double font_size, gboolean points)
{
    static guint font_id;
    char *class_name = g_strdup_printf("marino-font-%u", ++font_id);
    char number[G_ASCII_DTOSTR_BUF_SIZE];
    g_ascii_formatd(number, G_ASCII_DTOSTR_BUF_SIZE, "%.6g", font_size);
    char *css = g_strdup_printf(".%s { font-size: %s%s; }",
                                class_name, number, points ? "pt" : "px");
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(provider, css);
    gtk_style_context_add_provider_for_display(
        gtk_widget_get_display(widget),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    gtk_widget_add_css_class(widget, class_name);
    g_object_unref(provider);
    g_free(css);
    g_free(class_name);
}

static void
style_font_tree(GtkWidget *widget, double font_size, gboolean points, gboolean is_root)
{
    if (!is_root &&
        g_object_get_data(G_OBJECT(widget), "marino-control-root") != NULL) {
        return;
    }
    style_font(widget, font_size, points);
    for (GtkWidget *child = gtk_widget_get_first_child(widget);
         child != NULL;
         child = gtk_widget_get_next_sibling(child)) {
        style_font_tree(child, font_size, points, FALSE);
    }
}

static void
remember_list_colors(GtkWidget *widget, const char *background, const char *foreground)
{
    if (!GTK_IS_LIST_BOX(widget)) {
        return;
    }
    if (background != NULL) {
        g_object_set_data_full(G_OBJECT(widget), "marino-bg", g_strdup(background), g_free);
    }
    if (foreground != NULL) {
        g_object_set_data_full(G_OBJECT(widget), "marino-fg", g_strdup(foreground), g_free);
    }
}

/* A dark theme color painted onto a button or field matches the panel, so
 * the control's own edges disappear. These classes lift that face and draw
 * a border that stays visible against the panel. */
typedef struct {
    char *face;
    char *edge;
    gboolean installed;
    char *css;
} DarkFace;

static gboolean
parse_hex(const char *color, unsigned char out[3])
{
    int index;
    if (color == NULL || color[0] != '#' || strlen(color) != 7) {
        return FALSE;
    }
    for (index = 0; index < 3; index++) {
        int high = g_ascii_xdigit_value(color[1 + index * 2]);
        int low = g_ascii_xdigit_value(color[2 + index * 2]);
        if (high < 0 || low < 0) {
            return FALSE;
        }
        out[index] = (unsigned char) (high * 16 + low);
    }
    return TRUE;
}

static void
format_mix(const char *from, const char *to, double amount, char out[8])
{
    unsigned char start[3];
    unsigned char end[3];
    int index;
    if (!parse_hex(from, start) || !parse_hex(to, end)) {
        g_strlcpy(out, "#000000", 8);
        return;
    }
    out[0] = '#';
    for (index = 0; index < 3; index++) {
        int value = (int) (start[index] + (end[index] - start[index]) * amount + 0.5);
        if (value < 0) {
            value = 0;
        }
        if (value > 255) {
            value = 255;
        }
        g_snprintf(out + 1 + index * 2, 3, "%02x", value);
    }
}

static gboolean
dark_control_fill(const char *background, char out[8])
{
    if (background == NULL ||
        !g_str_equal(control_renderer_contrast_foreground(background), "#FFFFFF")) {
        return FALSE;
    }
    format_mix(background, "#ffffff", 0.16, out);
    return TRUE;
}

static DarkFace *
dark_face_for(const char *background, const char *foreground)
{
    static GHashTable *faces = NULL;
    static guint face_id = 0;
    char fill[8];
    char border[8];
    char hover[8];
    char line[8];
    const char *ink;
    char *key;
    DarkFace *face;
    GString *css;
    if (!dark_control_fill(background, fill)) {
        return NULL;
    }
    ink = (foreground != NULL && strlen(foreground) == 7) ? foreground : "#ffffff";
    if (faces == NULL) {
        faces = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    }
    key = g_strdup_printf("%s|%s", background, ink);
    face = g_hash_table_lookup(faces, key);
    if (face != NULL) {
        g_free(key);
        return face;
    }
    format_mix(background, ink, 0.58, border);
    format_mix(background, "#ffffff", 0.28, hover);
    format_mix(background, ink, 0.34, line);
    face = g_new0(DarkFace, 1);
    face->face = g_strdup_printf("marino-face-%u", ++face_id);
    face->edge = g_strdup_printf("marino-edge-%u", face_id);
    css = g_string_new("");
    g_string_append_printf(css,
        "button.%s, entry.%s, dropdown.%s, textview.%s, list.%s {"
        " background-color: %s; background-image: none; }",
        face->face, face->face, face->face, face->face, face->face, fill);
    g_string_append_printf(css,
        "button.%s, entry.%s, dropdown.%s, scrolledwindow.%s {"
        " border: 1px solid %s; border-radius: 4px; }",
        face->edge, face->edge, face->edge, face->edge, border);
    g_string_append_printf(css, "entry.%s { padding: 4px 8px; }", face->edge);
    g_string_append_printf(css,
        "button.%s:hover { background-color: %s; }",
        face->edge, hover);
    g_string_append_printf(css,
        "checkbutton.%s check {"
        " background-color: %s; border: 1px solid %s; border-radius: 3px;"
        " min-width: 18px; min-height: 18px; }",
        face->face, fill, border);
    g_string_append_printf(css,
        "checkbutton.%s radio {"
        " background-color: %s; border: 1px solid %s; border-radius: 999px;"
        " min-width: 18px; min-height: 18px; }",
        face->face, fill, border);
    g_string_append_printf(css,
        "scale.%s trough {"
        " background-color: %s; border: 1px solid %s;"
        " min-height: 8px; border-radius: 4px; }",
        face->face, fill, border);
    g_string_append_printf(css,
        "scale.%s slider {"
        " background-color: %s; min-width: 18px; min-height: 18px;"
        " border-radius: 9px; }",
        face->face, border);
    g_string_append_printf(css,
        "list.%s row { border-bottom: 1px solid %s; padding: 2px 6px; }"
        "list.%s row:selected { background-color: %s; }",
        face->face, line, face->face, hover);
    face->css = g_string_free(css, FALSE);
    g_hash_table_insert(faces, key, face);
    return face;
}

static void
install_dark_face(GtkWidget *widget, DarkFace *face)
{
    GtkCssProvider *provider;
    if (face == NULL || face->installed || widget == NULL) {
        return;
    }
    provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(provider, face->css);
    gtk_style_context_add_provider_for_display(
        gtk_widget_get_display(widget),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
    g_free(face->css);
    face->css = NULL;
    face->installed = TRUE;
}

static gboolean
widget_wants_dark_face(GtkWidget *widget)
{
    GtkWidget *child;
    if (GTK_IS_BUTTON(widget)) {
        return gtk_widget_get_ancestor(widget, GTK_TYPE_DROP_DOWN) == NULL;
    }
    if (GTK_IS_ENTRY(widget) || GTK_IS_DROP_DOWN(widget) ||
        GTK_IS_TEXT_VIEW(widget) || GTK_IS_CHECK_BUTTON(widget) ||
        GTK_IS_SCALE(widget) || GTK_IS_LIST_BOX(widget)) {
        return TRUE;
    }
    if (!GTK_IS_SCROLLED_WINDOW(widget)) {
        return FALSE;
    }
    child = gtk_scrolled_window_get_child(GTK_SCROLLED_WINDOW(widget));
    return child != NULL && (GTK_IS_TEXT_VIEW(child) || GTK_IS_LIST_BOX(child));
}

static void
apply_dark_face(GtkWidget *widget, const char *background, const char *foreground)
{
    DarkFace *face;
    gboolean edge;
    if (!widget_wants_dark_face(widget)) {
        return;
    }
    face = dark_face_for(background, foreground);
    if (face == NULL) {
        return;
    }
    install_dark_face(widget, face);
    edge = g_object_get_data(G_OBJECT(widget), "marino-own-border") == NULL &&
        (GTK_IS_BUTTON(widget) || GTK_IS_ENTRY(widget) ||
         GTK_IS_DROP_DOWN(widget) || GTK_IS_SCROLLED_WINDOW(widget));
    if (!GTK_IS_SCROLLED_WINDOW(widget)) {
        gtk_widget_add_css_class(widget, face->face);
    }
    if (edge) {
        gtk_widget_add_css_class(widget, face->edge);
    }
}

static gboolean
paint_control_fill(GtkWidget *widget, gboolean is_root)
{
    if (is_root) {
        return TRUE;
    }
    /* A label or icon inside a button must stay transparent, or it covers
     * the lifted face with the panel color. */
    if (GTK_IS_LABEL(widget) || GTK_IS_IMAGE(widget)) {
        return FALSE;
    }
    if (gtk_widget_get_ancestor(widget, GTK_TYPE_BUTTON) != NULL ||
        gtk_widget_get_ancestor(widget, GTK_TYPE_DROP_DOWN) != NULL) {
        return FALSE;
    }
    return TRUE;
}

static void
style_control_tree(GtkWidget *widget,
                   const char *background,
                   const char *foreground,
                   gboolean is_root)
{
    char fill[8];
    const char *row_background = background;
    if (!is_root && g_object_get_data(G_OBJECT(widget), "marino-control-root") != NULL) {
        return;
    }
    if (dark_control_fill(background, fill)) {
        row_background = fill;
    }
    if (GTK_IS_LIST_BOX_ROW(widget)) {
        control_renderer_style_widget(widget, row_background, foreground);
        for (GtkWidget *child = gtk_widget_get_first_child(widget);
             child != NULL;
             child = gtk_widget_get_next_sibling(child)) {
            control_renderer_style_widget(child, NULL, foreground);
        }
        return;
    }
    control_renderer_style_widget(
        widget,
        paint_control_fill(widget, is_root) ? background : NULL,
        foreground);
    apply_dark_face(widget, background, foreground);
    remember_list_colors(
        widget,
        GTK_IS_LIST_BOX(widget) ? row_background : background,
        foreground);
    for (GtkWidget *child = gtk_widget_get_first_child(widget);
         child != NULL;
         child = gtk_widget_get_next_sibling(child)) {
        style_control_tree(child, background, foreground, FALSE);
    }
}

static void
remove_overlay_class(GtkWidget *widget, const char *class_name, gboolean is_root)
{
    if (class_name == NULL) return;
    if (!is_root &&
        g_object_get_data(G_OBJECT(widget), "marino-control-root") != NULL) {
        return;
    }
    gtk_widget_remove_css_class(widget, class_name);
    for (GtkWidget *child = gtk_widget_get_first_child(widget);
         child != NULL;
         child = gtk_widget_get_next_sibling(child)) {
        remove_overlay_class(child, class_name, FALSE);
    }
}

static void
add_overlay_class(GtkWidget *widget, const char *class_name, gboolean is_root)
{
    if (!is_root &&
        g_object_get_data(G_OBJECT(widget), "marino-control-root") != NULL) {
        return;
    }
    gtk_widget_add_css_class(widget, class_name);
    for (GtkWidget *child = gtk_widget_get_first_child(widget);
         child != NULL;
         child = gtk_widget_get_next_sibling(child)) {
        add_overlay_class(child, class_name, FALSE);
    }
}

void
control_renderer_overlay_color(GtkWidget *widget,
                               gboolean set_background,
                               const char *background,
                               gboolean set_foreground,
                               const char *foreground)
{
    const char *previous_background;
    const char *previous_foreground;
    char *next_background;
    char *next_foreground;
    const char *previous_class;
    GtkCssProvider *previous_provider;
    if (widget == NULL) return;
    previous_background = g_object_get_data(G_OBJECT(widget), "marino-overlay-bg");
    previous_foreground = g_object_get_data(G_OBJECT(widget), "marino-overlay-fg");
    next_background = set_background
        ? (background != NULL ? g_strdup(background) : NULL)
        : g_strdup(previous_background);
    next_foreground = set_foreground
        ? (foreground != NULL ? g_strdup(foreground) : NULL)
        : g_strdup(previous_foreground);
    previous_class = g_object_get_data(G_OBJECT(widget), "marino-overlay-class");
    previous_provider = g_object_get_data(G_OBJECT(widget), "marino-overlay-provider");
    if (previous_class != NULL) {
        char *class_copy = g_strdup(previous_class);
        remove_overlay_class(widget, class_copy, TRUE);
        g_free(class_copy);
    }
    if (previous_provider != NULL) {
        gtk_style_context_remove_provider_for_display(
            gtk_widget_get_display(widget),
            GTK_STYLE_PROVIDER(previous_provider));
    }
    g_object_set_data_full(G_OBJECT(widget), "marino-overlay-bg",
                           next_background, g_free);
    g_object_set_data_full(G_OBJECT(widget), "marino-overlay-fg",
                           next_foreground, g_free);
    g_object_set_data_full(G_OBJECT(widget), "marino-overlay-class", NULL, g_free);
    g_object_set_data_full(G_OBJECT(widget), "marino-overlay-provider", NULL, g_object_unref);
    if (next_background == NULL && next_foreground == NULL) return;
    static guint overlay_id;
    char *class_name = g_strdup_printf("marino-overlay-%u", ++overlay_id);
    GString *css = g_string_new("");
    g_string_append_printf(css, ".%s {", class_name);
    if (next_background != NULL) {
        g_string_append_printf(css, " background-color: %s; background-image: none;",
                               next_background);
    }
    if (next_foreground != NULL) {
        /* Same as control_renderer_style_widget: do not set caret-color. */
        g_string_append_printf(css, " color: %s;", next_foreground);
    }
    g_string_append(css, " }");
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(provider, css->str);
    gtk_style_context_add_provider_for_display(
        gtk_widget_get_display(widget),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
    add_overlay_class(widget, class_name, TRUE);
    g_object_set_data_full(G_OBJECT(widget), "marino-overlay-class",
                           class_name, g_free);
    g_object_set_data_full(G_OBJECT(widget), "marino-overlay-provider",
                           provider, g_object_unref);
    g_string_free(css, TRUE);
}

void
control_renderer_style_tree(GtkWidget *widget,
                            const char *background,
                            const char *foreground)
{
    if (widget == NULL) {
        return;
    }
    control_renderer_style_widget(widget, background, foreground);
    for (GtkWidget *child = gtk_widget_get_first_child(widget);
         child != NULL;
         child = gtk_widget_get_next_sibling(child)) {
        control_renderer_style_tree(child, background, foreground);
    }
}

static void
resolve_control_colors(JsonObject *spec, const char **background, const char **foreground)
{
    const char *control_background = NULL;
    const char *control_foreground = NULL;
    ui_read_string(spec, "backgroundColor", &control_background);
    ui_read_string(spec, "foregroundColor", &control_foreground);
    *background = control_background != NULL ? control_background : theme_background;
    if (control_foreground != NULL) {
        *foreground = control_foreground;
    } else if (theme_foreground != NULL) {
        *foreground = theme_foreground;
    } else if (*background != NULL) {
        *foreground = control_renderer_contrast_foreground(*background);
    } else {
        *foreground = NULL;
    }
}

static GPtrArray *responsive_boxes = NULL;
static GPtrArray *responsive_sizes = NULL;
static GPtrArray *responsive_visibilities = NULL;
static int responsive_width = 0;

typedef struct {
    GtkWidget *box;
    JsonObject *layout;
} ResponsiveBox;

typedef struct {
    GWeakRef control;
    JsonArray *media;
} ResponsiveVisibility;

typedef struct {
    GWeakRef control;
    GWeakRef max_width_container;
    GWeakRef parent;
    int width;
    int height;
    double width_percent;
    double height_percent;
    gboolean has_width;
    gboolean has_height;
    gboolean has_max_width;
    int max_width;
    int horizontal_margin;
    gboolean percent_width;
    gboolean percent_height;
    int last_parent_width;
    int last_parent_height;
} ResponsiveSize;

static void
free_responsive_size(gpointer data)
{
    ResponsiveSize *entry = data;
    g_weak_ref_clear(&entry->control);
    g_weak_ref_clear(&entry->max_width_container);
    g_weak_ref_clear(&entry->parent);
    g_free(entry);
}

/* gtk_widget_compute_expand() is false while a widget is hidden, even when
 * vexpand is set. Layout runs in that window during a width change, so the
 * height decision has to read the flag itself. */
static gboolean
widget_fills_height(GtkWidget *widget)
{
    if (gtk_widget_get_vexpand(widget)) {
        return TRUE;
    }
    for (GtkWidget *child = gtk_widget_get_first_child(widget);
         child != NULL; child = gtk_widget_get_next_sibling(child)) {
        if (gtk_widget_get_visible(child) && widget_fills_height(child)) {
            return TRUE;
        }
    }
    return FALSE;
}

static void
apply_layout(ResponsiveBox *entry)
{
    gboolean horizontal =
        g_str_equal(ui_layout_resolve(entry->layout, responsive_width), "horizontal");
    gboolean spread = TRUE;
    if (json_object_has_member(entry->layout, "spread")) {
        ui_read_boolean(entry->layout, "spread", &spread);
    }
    gboolean align_set = FALSE;
    const char *align = "center";
    if (json_object_has_member(entry->layout, "align") &&
        ui_read_string(entry->layout, "align", &align)) {
        align_set = TRUE;
    }
    GtkAlign cross = GTK_ALIGN_CENTER;
    if (g_str_equal(align, "start")) {
        cross = GTK_ALIGN_START;
    } else if (g_str_equal(align, "end")) {
        cross = GTK_ALIGN_END;
    }
    /* A packed row keeps each child at its own width instead of equal columns. */
    gboolean pack = horizontal && !spread;
    gtk_orientable_set_orientation(GTK_ORIENTABLE(entry->box),
        horizontal ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL);
    if (g_object_get_data(G_OBJECT(entry->box), "marino-aspect-tree") != NULL) {
        gtk_box_set_spacing(GTK_BOX(entry->box), 0);
        gtk_box_set_homogeneous(GTK_BOX(entry->box), TRUE);
        for (GtkWidget *child = gtk_widget_get_first_child(entry->box);
             child != NULL; child = gtk_widget_get_next_sibling(child)) {
            gtk_widget_set_hexpand(child, TRUE);
            gtk_widget_set_vexpand(child, TRUE);
            gtk_widget_set_halign(child, GTK_ALIGN_FILL);
            gtk_widget_set_valign(child, GTK_ALIGN_FILL);
        }
        return;
    }
    gboolean has_fixed_width_child = FALSE;
    for (GtkWidget *child = gtk_widget_get_first_child(entry->box);
         child != NULL; child = gtk_widget_get_next_sibling(child)) {
        has_fixed_width_child |= gtk_widget_get_visible(child) &&
            g_object_get_data(G_OBJECT(child), "marino-fixed-width") != NULL;
    }
    gtk_box_set_homogeneous(GTK_BOX(entry->box),
                            horizontal && spread && !has_fixed_width_child);
    for (GtkWidget *child = gtk_widget_get_first_child(entry->box);
         child != NULL; child = gtk_widget_get_next_sibling(child)) {
        gboolean automatic =
            g_object_get_data(G_OBJECT(child), "marino-auto-hexpand") != NULL;
        gboolean fixed_width =
            g_object_get_data(G_OBJECT(child), "marino-fixed-width") != NULL;
        if (pack) {
            gtk_widget_set_hexpand(child, FALSE);
            g_object_set_data(G_OBJECT(child), "marino-auto-hexpand", NULL);
            if (gtk_widget_get_halign(child) != GTK_ALIGN_CENTER) {
                gtk_widget_set_halign(child, GTK_ALIGN_START);
            }
        } else if (fixed_width) {
            gtk_widget_set_hexpand(child, !horizontal);
        } else if (horizontal && !gtk_widget_get_hexpand(child)) {
            gtk_widget_set_hexpand(child, TRUE);
            g_object_set_data(G_OBJECT(child), "marino-auto-hexpand", GINT_TO_POINTER(1));
        } else if (!horizontal && automatic) {
            gtk_widget_set_hexpand(child, FALSE);
            g_object_set_data(G_OBJECT(child), "marino-auto-hexpand", NULL);
        }
        if (horizontal || automatic) {
            /* A child that expands vertically keeps the row's full height.
             * End alignment would leave a percent-height list at its minimum. */
            gboolean fill_height = widget_fills_height(child);
            gtk_widget_set_valign(child,
                horizontal && !fill_height ? cross : GTK_ALIGN_FILL);
        }
        if (!horizontal && align_set &&
            !gtk_widget_get_hexpand(child) &&
            !G_TYPE_CHECK_INSTANCE_TYPE(child, percent_width_get_type()) &&
            gtk_widget_get_halign(child) != GTK_ALIGN_CENTER) {
            gtk_widget_set_halign(child, cross);
        }
    }
}

static void
free_responsive_box(gpointer data)
{
    ResponsiveBox *entry = data;
    json_object_unref(entry->layout);
    g_free(entry);
}

static void
free_responsive_visibility(gpointer data)
{
    ResponsiveVisibility *entry = data;
    g_weak_ref_clear(&entry->control);
    json_array_unref(entry->media);
    g_free(entry);
}

static void
track_responsive_visibility(GtkWidget *control, JsonArray *media)
{
    if (responsive_visibilities == NULL) {
        responsive_visibilities = g_ptr_array_new_with_free_func(
            free_responsive_visibility);
    }
    ResponsiveVisibility *entry = g_new0(ResponsiveVisibility, 1);
    g_weak_ref_init(&entry->control, G_OBJECT(control));
    entry->media = json_array_ref(media);
    g_ptr_array_add(responsive_visibilities, entry);
    gtk_widget_set_visible(control,
        ui_control_media_visible(media, responsive_width));
}

typedef struct {
    GWeakRef widget;
    double ratio;
    int width_pixels;
    double width_percent;
    int height_pixels;
    double height_percent;
    int margin;
} AspectFit;

static GPtrArray *aspect_fits = NULL;

static void
free_aspect_fit(gpointer data)
{
    AspectFit *entry = data;
    g_weak_ref_clear(&entry->widget);
    g_free(entry);
}

static gboolean
read_aspect_ratio(JsonObject *spec, double *ratio)
{
    JsonNode *node = json_object_get_member(spec, "aspectRatio");
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) {
        return FALSE;
    }
    GType number_type = json_node_get_value_type(node);
    if (number_type == G_TYPE_INT64) {
        *ratio = (double) json_node_get_int(node);
    } else if (number_type == G_TYPE_DOUBLE) {
        *ratio = json_node_get_double(node);
    } else {
        return FALSE;
    }
    return isfinite(*ratio) && *ratio > 0.0;
}

static void
track_aspect_fit(GtkWidget *widget, JsonObject *spec, double ratio)
{
    if (aspect_fits == NULL) {
        aspect_fits = g_ptr_array_new_with_free_func(free_aspect_fit);
    }
    AspectFit *entry = g_new0(AspectFit, 1);
    g_weak_ref_init(&entry->widget, G_OBJECT(widget));
    entry->ratio = ratio;
    if (json_object_has_member(spec, "width")) {
        gboolean percent = FALSE;
        double value = 0;
        if (ui_read_dimension(spec, "width", &percent, &value)) {
            if (percent) {
                entry->width_percent = value;
            } else {
                entry->width_pixels = (int) value;
            }
        }
    }
    if (json_object_has_member(spec, "height")) {
        gboolean percent = FALSE;
        double value = 0;
        if (ui_read_dimension(spec, "height", &percent, &value)) {
            if (percent) {
                entry->height_percent = value;
            } else {
                entry->height_pixels = (int) value;
            }
        }
    }
    if (json_object_has_member(spec, "margin")) {
        int margin = 0;
        if (ui_read_integer(spec, "margin", &margin) && margin > 0) {
            entry->margin = margin;
        }
    }
    g_object_set_data(G_OBJECT(widget), "marino-aspect-fit", GINT_TO_POINTER(1));
    g_ptr_array_add(aspect_fits, entry);
}

static void
ensure_flex_button_css(GtkWidget *widget)
{
    static gboolean loaded = FALSE;
    if (loaded || widget == NULL) {
        return;
    }
    GdkDisplay *display = gtk_widget_get_display(widget);
    if (display == NULL) {
        return;
    }
    loaded = TRUE;
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(
        provider,
        "button.marino-flex-button, button.marino-flex-button label {"
        " min-width: 0; min-height: 0; padding: 0; }");
    gtk_style_context_add_provider_for_display(
        gtk_widget_get_display(widget),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}

static int
widget_outer_height(GtkWidget *widget)
{
    int height = gtk_widget_get_height(widget);
    if (height <= 0) {
        int minimum = 0;
        int natural = 0;
        int width = gtk_widget_get_width(widget);
        gtk_widget_measure(widget, GTK_ORIENTATION_VERTICAL,
                           width > 0 ? width : -1,
                           &minimum, &natural, NULL, NULL);
        height = natural > 0 ? natural : minimum;
    }
    return height + gtk_widget_get_margin_top(widget) +
        gtk_widget_get_margin_bottom(widget);
}

static GtkWidget *
aspect_viewport(GtkWidget *widget)
{
    for (GtkWidget *node = widget; node != NULL; node = gtk_widget_get_parent(node)) {
        if (GTK_IS_SCROLLED_WINDOW(node)) {
            return node;
        }
    }
    GtkRoot *root = gtk_widget_get_root(widget);
    if (root != NULL && GTK_IS_WINDOW(root)) {
        return GTK_WIDGET(root);
    }
    return NULL;
}

/* Viewport height left after the other controls in this vertical stack. */
static int
aspect_used_height(GtkWidget *widget, GtkWidget *viewport, int own_margin)
{
    int used = own_margin * 2;
    for (GtkWidget *node = widget; node != NULL && node != viewport; ) {
        GtkWidget *parent = gtk_widget_get_parent(node);
        if (node != widget) {
            used += gtk_widget_get_margin_top(node) + gtk_widget_get_margin_bottom(node);
        }
        if (parent == NULL || parent == viewport) {
            break;
        }
        if (GTK_IS_BOX(parent) &&
            gtk_orientable_get_orientation(GTK_ORIENTABLE(parent)) ==
                GTK_ORIENTATION_VERTICAL) {
            int visible = 0;
            for (GtkWidget *child = gtk_widget_get_first_child(parent);
                 child != NULL; child = gtk_widget_get_next_sibling(child)) {
                if (!gtk_widget_get_visible(child)) {
                    continue;
                }
                visible++;
                if (child != node) {
                    used += widget_outer_height(child);
                }
            }
            if (visible > 1) {
                used += gtk_box_get_spacing(GTK_BOX(parent)) * (visible - 1);
            }
        }
        node = parent;
    }
    return used;
}

static void
fit_aspect_ratios(void)
{
    for (guint index = 0; aspect_fits != NULL && index < aspect_fits->len; ) {
        AspectFit *entry = g_ptr_array_index(aspect_fits, index);
        GtkWidget *widget = g_weak_ref_get(&entry->widget);
        if (widget == NULL) {
            g_ptr_array_remove_index_fast(aspect_fits, index);
            continue;
        }
        GtkWidget *viewport = aspect_viewport(widget);
        GtkWidget *parent = gtk_widget_get_parent(widget);
        int parent_width = parent == NULL ? 0 : gtk_widget_get_width(parent);
        int viewport_height = viewport == NULL ? 0 : gtk_widget_get_height(viewport);
        if (parent == NULL || viewport == NULL ||
            parent_width <= 0 || viewport_height <= 0) {
            g_object_unref(widget);
            index++;
            continue;
        }
        int available_width = parent_width - entry->margin * 2;
        if (entry->width_percent > 0.0) {
            int percent_width = (int) (parent_width * entry->width_percent / 100.0 + 0.5);
            available_width = MIN(available_width, percent_width);
        }
        if (entry->width_pixels > 0) {
            available_width = MIN(available_width, entry->width_pixels);
        }
        int available_height = viewport_height -
            aspect_used_height(widget, viewport, entry->margin);
        if (entry->height_percent > 0.0) {
            int percent_height =
                (int) (viewport_height * entry->height_percent / 100.0 + 0.5);
            available_height = MIN(available_height, percent_height);
        }
        if (entry->height_pixels > 0) {
            available_height = MIN(available_height, entry->height_pixels);
        }
        /* A 1px overrun shows the scrollbar and then the next pass shrinks. */
        if (available_height > 4) {
            available_height -= 4;
        }
        available_width = MAX(1, available_width);
        available_height = MAX(1, available_height);
        double by_width = available_width / entry->ratio;
        int width;
        int height;
        if (by_width <= available_height) {
            width = available_width;
            height = MAX(1, (int) (by_width + 0.5));
        } else {
            height = available_height;
            width = MAX(1, (int) (height * entry->ratio + 0.5));
        }
        /* Natural size only. A size request is a minimum, and horizontal
         * policy NEVER copies it onto the window, so the fitted width would
         * stick after the window is stretched. */
        aspect_fit_container_set_content_size(widget, width, height);
        if (gtk_widget_get_halign(widget) != GTK_ALIGN_CENTER) {
            gtk_widget_set_halign(widget, GTK_ALIGN_CENTER);
        }
        if (gtk_widget_get_valign(widget) != GTK_ALIGN_START) {
            gtk_widget_set_valign(widget, GTK_ALIGN_START);
        }
        if (gtk_widget_get_hexpand(widget)) {
            gtk_widget_set_hexpand(widget, FALSE);
        }
        if (gtk_widget_get_vexpand(widget)) {
            gtk_widget_set_vexpand(widget, FALSE);
        }
        g_object_unref(widget);
        index++;
    }
}

static void
on_responsive_box_destroyed(gpointer data, GObject *where_the_object_was)
{
    for (guint index = 0; index < responsive_boxes->len; index++) {
        ResponsiveBox *entry = g_ptr_array_index(responsive_boxes, index);
        if ((GObject *) entry->box == where_the_object_was) {
            g_ptr_array_remove_index_fast(responsive_boxes, index);
            return;
        }
    }
}

void
control_renderer_track_layout(GtkWidget *box, JsonObject *layout)
{
    if (responsive_boxes == NULL) {
        responsive_boxes = g_ptr_array_new_with_free_func(free_responsive_box);
    }
    ResponsiveBox *entry = g_new0(ResponsiveBox, 1);
    entry->box = box;
    entry->layout = json_object_ref(layout);
    g_ptr_array_add(responsive_boxes, entry);
    g_object_weak_ref(G_OBJECT(box), on_responsive_box_destroyed, NULL);
    apply_layout(entry);
}

void
control_renderer_update_layouts(int width)
{
    gboolean width_changed = responsive_width != width;
    if (width_changed) {
        responsive_width = width;
    }
    /* Visibility before layout. A maxWidth column hidden at the previous
     * width would otherwise be ignored, and the row would stay homogeneous. */
    for (guint index = 0;
         responsive_visibilities != NULL && index < responsive_visibilities->len;) {
        ResponsiveVisibility *entry =
            g_ptr_array_index(responsive_visibilities, index);
        GtkWidget *control = g_weak_ref_get(&entry->control);
        if (control == NULL) {
            g_ptr_array_remove_index_fast(responsive_visibilities, index);
            continue;
        }
        gtk_widget_set_visible(control,
            ui_control_media_visible(entry->media, responsive_width));
        g_object_unref(control);
        index++;
    }
    if (width_changed) {
        for (guint index = 0;
             responsive_boxes != NULL && index < responsive_boxes->len; index++) {
            apply_layout(g_ptr_array_index(responsive_boxes, index));
        }
    }
    for (guint index = 0; responsive_sizes != NULL && index < responsive_sizes->len;) {
        ResponsiveSize *entry = g_ptr_array_index(responsive_sizes, index);
        GtkWidget *control = g_weak_ref_get(&entry->control);
        GtkWidget *max_width_container = entry->has_max_width
            ? g_weak_ref_get(&entry->max_width_container) : NULL;
        GtkWidget *parent = g_weak_ref_get(&entry->parent);
        if (control == NULL || parent == NULL ||
            (entry->has_max_width && max_width_container == NULL)) {
            if (control != NULL) g_object_unref(control);
            if (max_width_container != NULL) g_object_unref(max_width_container);
            if (parent != NULL) g_object_unref(parent);
            g_ptr_array_remove_index_fast(responsive_sizes, index);
            continue;
        }
        int parent_width = gtk_widget_get_width(parent);
        int parent_height = gtk_widget_get_height(parent);
        gboolean dimensions_ready =
            (!entry->percent_width || parent_width > 0) &&
            (!entry->percent_height || parent_height > 0) &&
            (!entry->has_max_width || parent_width > 0);
        if (dimensions_ready &&
            (parent_width != entry->last_parent_width ||
             parent_height != entry->last_parent_height)) {
            int requested_width = entry->has_width ? entry->width : -1;
            int requested_height = entry->has_height ? entry->height : -1;
            if (entry->percent_width) {
                /* A minimum of any fraction of the parent width grows with
                 * the window. Horizontal policy NEVER then refuses to shrink.
                 * The percent container sizes itself from the allocation. */
                requested_width = -1;
            }
            if (entry->percent_height) {
                /* 100% fills leftover space with vexpand. A minimum of the
                 * parent's height grows forever, because that parent wraps this
                 * widget. */
                requested_height = entry->height_percent >= 100.0
                    ? -1
                    : (int) (parent_height * entry->height_percent / 100.0 + 0.5);
            }
            if (entry->has_max_width) {
                int available_width = MAX(1, parent_width -
                    entry->horizontal_margin);
                int width_limit = MIN(entry->max_width, available_width);
                max_width_container_set_max_width(max_width_container, width_limit);
                if (requested_width > width_limit) {
                    requested_width = width_limit;
                }
            }
            gtk_widget_set_size_request(control, requested_width, requested_height);
            entry->last_parent_width = parent_width;
            entry->last_parent_height = parent_height;
        }
        g_object_unref(control);
        if (max_width_container != NULL) g_object_unref(max_width_container);
        g_object_unref(parent);
        index++;
    }
    fit_aspect_ratios();
}

static void
track_responsive_size(GtkWidget *control,
                      GtkWidget *parent,
                      gboolean has_width,
                      int width,
                      gboolean percent_width,
                      double width_percent,
                      gboolean has_height,
                      int height,
                      gboolean percent_height,
                      double height_percent,
                      gboolean has_max_width,
                      int max_width,
                      GtkWidget *max_width_widget)
{
    if (responsive_sizes == NULL) {
        responsive_sizes = g_ptr_array_new_with_free_func(free_responsive_size);
    }
    ResponsiveSize *entry = g_new0(ResponsiveSize, 1);
    g_weak_ref_init(&entry->control, G_OBJECT(control));
    g_weak_ref_init(&entry->max_width_container,
                    max_width_widget == NULL ? NULL : G_OBJECT(max_width_widget));
    g_weak_ref_init(&entry->parent, G_OBJECT(parent));
    entry->width = width;
    entry->height = height;
    entry->width_percent = width_percent;
    entry->height_percent = height_percent;
    entry->has_width = has_width;
    entry->has_height = has_height;
    entry->has_max_width = has_max_width;
    entry->max_width = max_width;
    entry->horizontal_margin = gtk_widget_get_margin_start(control) +
        gtk_widget_get_margin_end(control);
    entry->percent_width = percent_width;
    entry->percent_height = percent_height;
    g_ptr_array_add(responsive_sizes, entry);
}

static AspectFit *
aspect_fit_for(GtkWidget *widget)
{
    for (guint index = 0; aspect_fits != NULL && index < aspect_fits->len; index++) {
        AspectFit *entry = g_ptr_array_index(aspect_fits, index);
        GtkWidget *tracked = g_weak_ref_get(&entry->widget);
        if (tracked == widget) {
            g_object_unref(tracked);
            return entry;
        }
        if (tracked != NULL) {
            g_object_unref(tracked);
        }
    }
    return NULL;
}

static void
move_widget_margin(GtkWidget *from, GtkWidget *to)
{
    gtk_widget_set_margin_top(to, gtk_widget_get_margin_top(from));
    gtk_widget_set_margin_bottom(to, gtk_widget_get_margin_bottom(from));
    gtk_widget_set_margin_start(to, gtk_widget_get_margin_start(from));
    gtk_widget_set_margin_end(to, gtk_widget_get_margin_end(from));
    gtk_widget_set_margin_top(from, 0);
    gtk_widget_set_margin_bottom(from, 0);
    gtk_widget_set_margin_start(from, 0);
    gtk_widget_set_margin_end(from, 0);
}

static void
append_control(GtkWidget *parent,
               GtkWidget *control,
               JsonObject *spec,
               const char *control_id,
               ActionRuntime *runtime)
{
    const char *background = NULL;
    const char *foreground = NULL;
    gboolean has_width = json_object_has_member(spec, "width");
    gboolean has_height =
        json_object_has_member(spec, "height") &&
        !g_str_equal(json_object_get_string_member(spec, "type"), "scrollPanel");
    gboolean has_max_width = json_object_has_member(spec, "maxWidth");
    int max_width = 0;
    if (has_max_width) {
        ui_read_integer(spec, "maxWidth", &max_width);
    }
    gboolean width_is_percent = FALSE;
    gboolean height_is_percent = FALSE;
    double width_value = 0;
    double height_value = 0;
    if (has_width) {
        ui_read_dimension(spec, "width", &width_is_percent, &width_value);
    }
    if (has_height) {
        ui_read_dimension(spec, "height", &height_is_percent, &height_value);
    }
    /* A pixel width is a fixed column. The max-width wrapper keeps that width
     * while a horizontal parent gives the leftover to children without one. */
    if (has_width && !width_is_percent && !has_max_width) {
        has_max_width = TRUE;
        max_width = (int) width_value;
    }
    int requested_width = has_width && !width_is_percent ? (int) width_value : -1;
    int requested_height = has_height && !height_is_percent ? (int) height_value : -1;
    if (has_max_width && requested_width > max_width) {
        requested_width = max_width;
    }
    if (has_width || has_height) {
        gtk_widget_set_size_request(control, requested_width, requested_height);
    }
    if (has_width) {
        gtk_widget_set_hexpand(control, FALSE);
        gtk_widget_set_halign(control,
            json_object_has_member(spec, "center") &&
            json_object_get_boolean_member(spec, "center")
                ? GTK_ALIGN_CENTER : GTK_ALIGN_START);
    }
    if (height_is_percent && height_value >= 100.0) {
        gtk_widget_set_vexpand(control, TRUE);
        gtk_widget_set_valign(control, GTK_ALIGN_FILL);
    } else if (has_height) {
        gtk_widget_set_vexpand(control, FALSE);
        gtk_widget_set_valign(control, GTK_ALIGN_START);
    }
    gboolean centered = FALSE;
    if (json_object_has_member(spec, "center")) {
        ui_read_boolean(spec, "center", &centered);
    }
    if (centered) {
        gtk_widget_set_hexpand(control, FALSE);
        gtk_widget_set_halign(control, GTK_ALIGN_CENTER);
    }
    if (has_max_width) {
        gtk_widget_set_hexpand(control, TRUE);
        gtk_widget_set_halign(control, GTK_ALIGN_FILL);
    }
    if (json_object_has_member(spec, "margin")) {
        int margin;
        if (ui_read_integer(spec, "margin", &margin) && margin >= 0) {
            gtk_widget_set_margin_top(control, margin);
            gtk_widget_set_margin_bottom(control, margin);
            gtk_widget_set_margin_start(control, margin);
            gtk_widget_set_margin_end(control, margin);
        }
    }
    if (json_object_has_member(spec, "padding")) {
        int padding;
        if (ui_read_integer(spec, "padding", &padding) && padding >= 0) {
            GtkCssProvider *provider = gtk_css_provider_new();
            char *css = g_strdup_printf("* { padding: %dpx; }", padding);
            gtk_css_provider_load_from_string(provider, css);
            gtk_style_context_add_provider(
                gtk_widget_get_style_context(control),
                GTK_STYLE_PROVIDER(provider),
                GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
            g_free(css);
            g_object_unref(provider);
        }
    }
    if (json_object_has_member(spec, "borderStyle") ||
        json_object_has_member(spec, "borderColor") ||
        json_object_has_member(spec, "borderWidth")) {
        const char *style = "solid";
        const char *color = "#000000";
        int border_width = 1;
        ui_read_string(spec, "borderStyle", &style);
        ui_read_string(spec, "borderColor", &color);
        ui_read_integer(spec, "borderWidth", &border_width);
        if (style != NULL && !g_str_equal(style, "none")) {
            g_object_set_data(G_OBJECT(control), "marino-own-border",
                              GINT_TO_POINTER(1));
        }
        style_border(control, style, border_width, color);
    }
    double font_size = 0;
    gboolean font_points = FALSE;
    if (ui_read_font_size(spec, "fontSize", &font_size, &font_points)) {
        style_font_tree(control, font_size, font_points, TRUE);
    }
    resolve_control_colors(spec, &background, &foreground);
    g_object_set_data(G_OBJECT(control), "marino-control-root", GINT_TO_POINTER(1));
    if (background != NULL || foreground != NULL) {
        style_control_tree(control, background, foreground, TRUE);
    }
    action_runtime_register(runtime, control_id, control);
    GtkWidget *rendered = control;
    GtkWidget *max_width_widget = NULL;
    AspectFit *aspect = g_object_get_data(G_OBJECT(control), "marino-aspect-fit")
        == NULL ? NULL : aspect_fit_for(control);
    if (width_is_percent && aspect == NULL) {
        rendered = percent_width_new(control, width_value, centered);
        gtk_widget_set_halign(rendered, GTK_ALIGN_FILL);
        gtk_widget_set_hexpand(rendered, FALSE);
    }
    if (has_max_width) {
        max_width_widget = max_width_container_new(rendered, max_width, centered);
        rendered = max_width_widget;
        gtk_widget_set_hexpand(rendered, TRUE);
        gtk_widget_set_halign(rendered, GTK_ALIGN_FILL);
        g_object_set_data(G_OBJECT(rendered), "marino-fixed-width",
                          GINT_TO_POINTER(1));
        /* This widget does not forward a child's expand flag, so copy it.
         * Fill alignment lets a horizontal parent pass its row height down. */
        if (widget_fills_height(control)) {
            gtk_widget_set_vexpand(rendered, TRUE);
            gtk_widget_set_valign(rendered, GTK_ALIGN_FILL);
        }
    }
    GtkWidget *aspect_widget = NULL;
    if (aspect != NULL) {
        aspect_widget = aspect_fit_container_new(rendered, aspect->ratio);
        move_widget_margin(control, aspect_widget);
        g_weak_ref_set(&aspect->widget, G_OBJECT(aspect_widget));
        rendered = aspect_widget;
    }
    GtkWidget *size_parent = parent;
    GtkWidget *child = rendered;
    if (GTK_IS_ORIENTABLE(parent) &&
        gtk_orientable_get_orientation(GTK_ORIENTABLE(parent)) ==
            GTK_ORIENTATION_HORIZONTAL &&
        (centered || width_is_percent || height_is_percent || has_max_width)) {
        GtkWidget *slot = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_set_hexpand(slot, !has_max_width);
        gtk_widget_set_halign(rendered, GTK_ALIGN_FILL);
        if (has_max_width) {
            g_object_set_data(G_OBJECT(slot), "marino-fixed-width",
                              GINT_TO_POINTER(1));
        }
        if (widget_fills_height(rendered)) {
            gtk_widget_set_vexpand(slot, TRUE);
            gtk_widget_set_valign(slot, GTK_ALIGN_FILL);
        }
        gtk_box_append(GTK_BOX(slot), rendered);
        child = slot;
        size_parent = slot;
    }
    if (aspect_widget != NULL) {
        gtk_widget_set_halign(aspect_widget, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(aspect_widget, GTK_ALIGN_START);
        gtk_widget_set_hexpand(aspect_widget, FALSE);
        gtk_widget_set_vexpand(aspect_widget, FALSE);
    }
    gtk_box_append(GTK_BOX(parent), child);
    if (json_object_has_member(spec, "media")) {
        track_responsive_visibility(
            rendered, json_object_get_array_member(spec, "media"));
    }
    /* Percent tracking would overwrite the square on the next tick. */
    if (g_object_get_data(G_OBJECT(control), "marino-aspect-fit") == NULL &&
        (width_is_percent || height_is_percent || has_max_width)) {
        track_responsive_size(control, size_parent,
                              has_width, requested_width, width_is_percent, width_value,
                              has_height, requested_height, height_is_percent, height_value,
                              has_max_width, max_width, max_width_widget);
    }
}

typedef struct {
    double x;
    double y;
    double w;
    double h;
    char *text;
    gboolean hot;
} WireBox;

typedef struct {
    double width;
    double height;
    GPtrArray *boxes;
} WirePicture;

static void
wire_box_free(gpointer data)
{
    WireBox *box = data;
    g_free(box->text);
    g_free(box);
}

static void
wire_picture_free(gpointer data)
{
    WirePicture *picture = data;
    if (picture == NULL) return;
    if (picture->boxes != NULL) g_ptr_array_free(picture->boxes, TRUE);
    g_free(picture);
}

static gboolean
wire_blank(const char *json)
{
    const char *cursor;
    if (json == NULL) return TRUE;
    for (cursor = json; *cursor != '\0'; cursor++) {
        if (!g_ascii_isspace(*cursor)) return FALSE;
    }
    return TRUE;
}

static gboolean
wire_number(JsonObject *object, const char *key, double *out, gboolean required)
{
    JsonNode *node;
    GType type;
    if (!json_object_has_member(object, key)) return !required;
    node = json_object_get_member(object, key);
    if (node == NULL || !JSON_NODE_HOLDS_VALUE(node)) return FALSE;
    type = json_node_get_value_type(node);
    if (type == G_TYPE_INT64) {
        *out = (double) json_node_get_int(node);
    } else if (type == G_TYPE_DOUBLE) {
        *out = json_node_get_double(node);
    } else {
        return FALSE;
    }
    return isfinite(*out);
}

static void
wire_rgb(cairo_t *cr, int red, int green, int blue)
{
    cairo_set_source_rgb(cr, red / 255.0, green / 255.0, blue / 255.0);
}

static char *
wire_fit_text(cairo_t *cr, const char *text, double max_width)
{
    cairo_text_extents_t extents;
    glong length;
    glong keep;
    const char *end;
    char *prefix;
    char *candidate;
    if (text == NULL || text[0] == '\0' || max_width <= 0) return g_strdup("");
    cairo_text_extents(cr, text, &extents);
    if (extents.x_advance <= max_width) return g_strdup(text);
    length = g_utf8_strlen(text, -1);
    for (keep = length - 1; keep > 0; keep--) {
        end = text;
        for (glong index = 0; index < keep && *end != '\0'; index++) {
            end = g_utf8_next_char(end);
        }
        prefix = g_strndup(text, (gsize) (end - text));
        candidate = g_strconcat(prefix, "...", NULL);
        g_free(prefix);
        cairo_text_extents(cr, candidate, &extents);
        if (extents.x_advance <= max_width) return candidate;
        g_free(candidate);
    }
    return g_strdup("");
}

static void
wire_draw(GtkDrawingArea *area,
          cairo_t *cr,
          int width,
          int height,
          gpointer user_data)
{
    WirePicture *picture = g_object_get_data(G_OBJECT(area), "marino-wire");
    double canvas_width = picture != NULL && picture->width > 0 ? picture->width : 800;
    double canvas_height = picture != NULL && picture->height > 0 ? picture->height : 600;
    double scale;
    double origin_x;
    double origin_y;
    guint index;
    (void) user_data;
    if (width <= 0 || height <= 0) return;
    wire_rgb(cr, 247, 249, 252);
    cairo_paint(cr);
    scale = MIN((double) width / canvas_width, (double) height / canvas_height);
    if (!isfinite(scale) || scale <= 0) return;
    origin_x = ((double) width - canvas_width * scale) / 2.0;
    origin_y = ((double) height - canvas_height * scale) / 2.0;
    wire_rgb(cr, 255, 255, 255);
    cairo_rectangle(cr, origin_x, origin_y, canvas_width * scale, canvas_height * scale);
    cairo_fill(cr);
    cairo_set_line_width(cr, 1);
    wire_rgb(cr, 208, 215, 226);
    cairo_rectangle(cr, origin_x + 0.5, origin_y + 0.5,
                    canvas_width * scale - 1, canvas_height * scale - 1);
    cairo_stroke(cr);
    if (picture == NULL || picture->boxes == NULL) return;
    for (index = 0; index < picture->boxes->len; index++) {
        WireBox *box = g_ptr_array_index(picture->boxes, index);
        double rx = floor(origin_x + box->x * scale);
        double ry = floor(origin_y + box->y * scale);
        double rw = floor(box->w * scale);
        double rh = floor(box->h * scale);
        cairo_font_extents_t font;
        char *shown;
        if (rw < 2 || rh < 2) continue;
        wire_rgb(cr, 255, 255, 255);
        cairo_rectangle(cr, rx, ry, rw, rh);
        cairo_fill(cr);
        cairo_set_line_width(cr, box->hot ? 2 : 1);
        if (box->hot) wire_rgb(cr, 42, 111, 219);
        else wire_rgb(cr, 107, 124, 144);
        cairo_rectangle(cr, rx + 0.5, ry + 0.5, rw - 1, rh - 1);
        cairo_stroke(cr);
        if (box->text == NULL || box->text[0] == '\0' || rh < 14) continue;
        cairo_save(cr);
        cairo_rectangle(cr, rx + 2, ry + 2, rw - 4, rh - 4);
        cairo_clip(cr);
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
        cairo_set_font_size(cr, rh < 18 ? 10 : 12);
        cairo_font_extents(cr, &font);
        wire_rgb(cr, 28, 36, 48);
        shown = wire_fit_text(cr, box->text, rw - 8);
        cairo_move_to(cr, rx + 4, ry + 4 + font.ascent);
        cairo_show_text(cr, shown);
        g_free(shown);
        cairo_restore(cr);
    }
}

static WirePicture *
wire_parse(const char *json, const char **error)
{
    WirePicture *picture = g_new0(WirePicture, 1);
    JsonParser *parser;
    GError *parse_error = NULL;
    JsonNode *root;
    JsonObject *object;
    JsonArray *boxes;
    guint count;
    guint index;
    double width = 800;
    double height = 600;
    picture->width = 800;
    picture->height = 600;
    picture->boxes = g_ptr_array_new_with_free_func(wire_box_free);
    if (wire_blank(json)) return picture;
    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, json, -1, &parse_error)) {
        g_clear_error(&parse_error);
        g_object_unref(parser);
        wire_picture_free(picture);
        *error = "setWireframe requires a JSON picture.";
        return NULL;
    }
    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        wire_picture_free(picture);
        *error = "setWireframe requires a JSON picture.";
        return NULL;
    }
    object = json_node_get_object(root);
    if (json_object_has_member(object, "width") &&
        (!wire_number(object, "width", &width, TRUE) || width <= 0 || width > 100000)) {
        g_object_unref(parser);
        wire_picture_free(picture);
        *error = "setWireframe requires a JSON picture.";
        return NULL;
    }
    if (json_object_has_member(object, "height") &&
        (!wire_number(object, "height", &height, TRUE) || height <= 0 || height > 100000)) {
        g_object_unref(parser);
        wire_picture_free(picture);
        *error = "setWireframe requires a JSON picture.";
        return NULL;
    }
    picture->width = json_object_has_member(object, "width") ? width : 800;
    picture->height = json_object_has_member(object, "height") ? height : 600;
    if (json_object_has_member(object, "boxes") &&
        !JSON_NODE_HOLDS_ARRAY(json_object_get_member(object, "boxes"))) {
        g_object_unref(parser);
        wire_picture_free(picture);
        *error = "setWireframe requires a JSON picture.";
        return NULL;
    }
    if (!json_object_has_member(object, "boxes")) {
        g_object_unref(parser);
        return picture;
    }
    boxes = json_object_get_array_member(object, "boxes");
    count = json_array_get_length(boxes);
    for (index = 0; index < count && picture->boxes->len < 400; index++) {
        JsonNode *node = json_array_get_element(boxes, index);
        JsonObject *box_object;
        double x = 0;
        double y = 0;
        double box_width = 0;
        double box_height = 0;
        WireBox *box;
        const char *text;
        if (node == NULL || !JSON_NODE_HOLDS_OBJECT(node)) continue;
        box_object = json_node_get_object(node);
        if (!wire_number(box_object, "x", &x, TRUE) ||
            !wire_number(box_object, "y", &y, TRUE) ||
            !wire_number(box_object, "w", &box_width, TRUE) ||
            !wire_number(box_object, "h", &box_height, TRUE) ||
            box_width <= 0 || box_height <= 0 ||
            box_width > 100000 || box_height > 100000) {
            continue;
        }
        box = g_new0(WireBox, 1);
        box->x = x;
        box->y = y;
        box->w = box_width;
        box->h = box_height;
        text = "";
        if (json_object_has_member(box_object, "text") &&
            JSON_NODE_HOLDS_VALUE(json_object_get_member(box_object, "text")) &&
            json_node_get_value_type(json_object_get_member(box_object, "text")) == G_TYPE_STRING) {
            const char *raw = json_object_get_string_member(box_object, "text");
            const char *end = raw != NULL ? raw : "";
            glong kept = 0;
            while (*end != '\0' && kept < 80) {
                end = g_utf8_next_char(end);
                kept++;
            }
            box->text = g_strndup(raw != NULL ? raw : "", (gsize) (end - (raw != NULL ? raw : "")));
        } else {
            box->text = g_strdup(text);
        }
        {
            JsonNode *hot_node = json_object_get_member(box_object, "hot");
            box->hot = hot_node != NULL && JSON_NODE_HOLDS_VALUE(hot_node) &&
                json_node_get_value_type(hot_node) == G_TYPE_BOOLEAN &&
                json_node_get_boolean(hot_node);
        }
        g_ptr_array_add(picture->boxes, box);
    }
    g_object_unref(parser);
    return picture;
}

gboolean
control_renderer_set_wireframe(GtkWidget *widget, const char *json, const char **error)
{
    WirePicture *picture;
    if (error != NULL) *error = NULL;
    if (widget == NULL || !GTK_IS_DRAWING_AREA(widget) ||
        g_object_get_data(G_OBJECT(widget), "marino-wireframe") == NULL) {
        if (error != NULL) *error = "Control does not display a wireframe.";
        return FALSE;
    }
    picture = wire_parse(json, error);
    if (picture == NULL) return FALSE;
    g_object_set_data_full(G_OBJECT(widget), "marino-wire", picture, wire_picture_free);
    gtk_widget_queue_draw(widget);
    return TRUE;
}

gboolean
control_renderer_render(const char *control_id,
                        JsonObject *spec,
                        JsonObject *controls,
                        GtkWidget *parent,
                        GtkWidget *status,
                        ActionRuntime *runtime)
{
    const char *type;
    ui_read_string(spec, "type", &type);
    if (g_str_equal(type, "label")) {
        const char *text;
        ui_read_string(spec, "text", &text);
        GtkWidget *label = gtk_label_new(text);
        gtk_label_set_wrap(GTK_LABEL(label), TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
        gtk_widget_set_halign(label, GTK_ALIGN_START);
        gtk_widget_set_hexpand(label, TRUE);
        append_control(parent, label, spec, control_id, runtime);
        return TRUE;
    }
    if (g_str_equal(type, "button")) {
        const char *text;
        const char *clicked_text;
        ui_read_string(spec, "text", &text);
        ui_read_string(spec, "clickedText", &clicked_text);
        const char *icon = NULL;
        if (json_object_has_member(spec, "icon")) {
            ui_read_string(spec, "icon", &icon);
        }
        const char *gtk_icon = button_icon_gtk_name(icon);
        gboolean use_icon = FALSE;
        if (gtk_icon != NULL) {
            GtkIconTheme *theme = gtk_icon_theme_get_for_display(
                gtk_widget_get_display(parent));
            use_icon = gtk_icon_theme_has_icon(theme, gtk_icon);
        }
        GtkWidget *button = use_icon
            ? gtk_button_new_from_icon_name(gtk_icon)
            : gtk_button_new_with_label(text);
        if (use_icon) {
            gtk_widget_set_tooltip_text(button, text);
            gtk_accessible_update_property(
                GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, text, -1);
        }
        ButtonBinding *binding = g_new0(ButtonBinding, 1);
        binding->keep_icon = use_icon;
        binding->status = status;
        binding->clicked_text = g_strdup(clicked_text);
        binding->runtime = runtime;
        binding->control_id = g_strdup(control_id);
        g_signal_connect_data(button, "clicked", G_CALLBACK(on_button_clicked),
                              binding, free_button_binding, 0);
        control_renderer_use_pointing_hand(button);
        gtk_widget_set_halign(button, GTK_ALIGN_START);
        gboolean flex_button =
            g_object_get_data(G_OBJECT(parent), "marino-aspect-tree") != NULL;
        if (!flex_button && json_object_has_member(spec, "padding")) {
            int padding = -1;
            if (ui_read_integer(spec, "padding", &padding) && padding == 0 &&
                (json_object_has_member(spec, "height") ||
                 json_object_has_member(spec, "width"))) {
                flex_button = TRUE;
            }
        }
        if (flex_button) {
            ensure_flex_button_css(button);
            gtk_widget_add_css_class(button, "marino-flex-button");
            gtk_widget_set_hexpand(button, TRUE);
            gtk_widget_set_vexpand(button, TRUE);
            gtk_widget_set_halign(button, GTK_ALIGN_FILL);
            gtk_widget_set_valign(button, GTK_ALIGN_FILL);
        }
        append_control(parent, button, spec, control_id, runtime);
        return TRUE;
    }
    if (g_str_equal(type, "comboBox")) {
        const char *label;
        int selected_index;
        JsonArray *items;
        ui_read_string(spec, "label", &label);
        ui_read_integer(spec, "selectedIndex", &selected_index);
        ui_read_array(spec, "options", &items);
        GtkStringList *options = gtk_string_list_new(NULL);
        for (guint index = 0; index < json_array_get_length(items); index++) {
            gtk_string_list_append(options,
                json_node_get_string(json_array_get_element(items, index)));
        }
        /* gtk_drop_down_new() takes ownership of the model. */
        GtkWidget *combo = gtk_drop_down_new(G_LIST_MODEL(options), NULL);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(combo), (guint) selected_index);
        control_renderer_ellipsize_combo(combo);
        gtk_widget_set_hexpand(combo, TRUE);
        StatusBinding *binding =
            new_status_binding(status, label, runtime, control_id, "change");
        g_signal_connect_data(combo, "notify::selected", G_CALLBACK(on_combo_changed),
                              binding, free_status_binding, 0);
        append_control(parent, labeled_control(label, combo), spec, control_id, runtime);
        return TRUE;
    }
    if (g_str_equal(type, "textField")) {
        const char *label = NULL;
        const char *value;
        if (json_object_has_member(spec, "label")) {
            ui_read_string(spec, "label", &label);
        }
        ui_read_string_value(spec, "value", &value);
        const char *placeholder = "";
        if (json_object_has_member(spec, "placeholder")) {
            ui_read_string_value(spec, "placeholder", &placeholder);
        }
        gboolean password = FALSE;
        if (json_object_has_member(spec, "password")) {
            ui_read_boolean(spec, "password", &password);
        }
        const char *status_label = label != NULL ? label : control_id;
        GtkWidget *entry = gtk_entry_new();
        gtk_editable_set_text(GTK_EDITABLE(entry), value);
        gtk_entry_set_placeholder_text(GTK_ENTRY(entry), placeholder);
        gtk_entry_set_visibility(GTK_ENTRY(entry), !password);
        StatusBinding *binding =
            new_status_binding(status, status_label, runtime, control_id, "input");
        g_signal_connect_data(entry, "changed", G_CALLBACK(on_entry_changed),
                              binding, free_status_binding, 0);
        JsonNode *actions_node = json_object_get_member(spec, "actions");
        if (actions_node != NULL && JSON_NODE_HOLDS_OBJECT(actions_node) &&
            json_object_has_member(json_node_get_object(actions_node), "enter")) {
            StatusBinding *enter_binding =
                new_status_binding(status, status_label, runtime, control_id, NULL);
            g_signal_connect_data(entry, "activate",
                                  G_CALLBACK(on_entry_activated),
                                  enter_binding, free_status_binding, 0);
        }
        GtkWidget *field = password ? password_entry_row(entry) : entry;
        if (label != NULL) {
            field = labeled_control(label, field);
        }
        append_control(parent, field, spec, control_id, runtime);
        return TRUE;
    }
    if (g_str_equal(type, "textArea")) {
        const char *label;
        const char *value;
        ui_read_string(spec, "label", &label);
        ui_read_string_value(spec, "value", &value);
        GtkWidget *text_view = gtk_text_view_new();
        gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(text_view), GTK_WRAP_WORD_CHAR);
        gtk_text_buffer_set_text(
            gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view)), value, -1);
        gboolean highlight_javascript = FALSE;
        if (json_object_has_member(spec, "highlight")) {
            const char *highlight = NULL;
            ui_read_string(spec, "highlight", &highlight);
            highlight_javascript = highlight != NULL &&
                                   g_str_equal(highlight, "javascript");
        }
        if (json_object_has_member(spec, "readOnly") &&
            json_object_get_boolean_member(spec, "readOnly")) {
            GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));
            gtk_text_view_set_editable(GTK_TEXT_VIEW(text_view), FALSE);
            gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(text_view), FALSE);
            gtk_text_view_set_monospace(GTK_TEXT_VIEW(text_view), TRUE);
            g_object_set_data(G_OBJECT(buffer), "marino-read-only",
                              GINT_TO_POINTER(1));
        }
        if (highlight_javascript) {
            GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));
            gtk_text_view_set_monospace(GTK_TEXT_VIEW(text_view), TRUE);
            gtk_text_view_set_left_margin(GTK_TEXT_VIEW(text_view), 4);
            gtk_text_view_set_right_margin(GTK_TEXT_VIEW(text_view), 4);
            gtk_text_view_set_top_margin(GTK_TEXT_VIEW(text_view), 4);
            g_object_set_data(G_OBJECT(buffer), "marino-javascript",
                              GINT_TO_POINTER(1));
        }
        GtkWidget *scroll = gtk_scrolled_window_new();
        gboolean height_is_percent = FALSE;
        double height_value = 0;
        gboolean has_area_height = json_object_has_member(spec, "height") &&
            ui_read_dimension(spec, "height", &height_is_percent, &height_value);
        gtk_scrolled_window_set_min_content_height(
            GTK_SCROLLED_WINDOW(scroll),
            has_area_height && !height_is_percent && height_value > 96
                ? (int) height_value : 96);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                       GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        if (has_area_height && height_is_percent) {
            gtk_widget_set_hexpand(scroll, TRUE);
            gtk_widget_set_vexpand(scroll, TRUE);
            gtk_widget_set_halign(scroll, GTK_ALIGN_FILL);
            gtk_widget_set_valign(scroll, GTK_ALIGN_FILL);
        }
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), text_view);
        GtkWidget *field = scroll;
        if (highlight_javascript) {
            GtkWidget *column = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
            GtkWidget *error = gtk_label_new("");
            gtk_label_set_xalign(GTK_LABEL(error), 0);
            gtk_label_set_wrap(GTK_LABEL(error), TRUE);
            gtk_label_set_wrap_mode(GTK_LABEL(error), PANGO_WRAP_WORD_CHAR);
            gtk_label_set_max_width_chars(GTK_LABEL(error), 80);
            gtk_widget_set_halign(error, GTK_ALIGN_FILL);
            gtk_widget_set_visible(error, FALSE);
            PangoAttrList *attrs = pango_attr_list_new();
            pango_attr_list_insert(attrs, pango_attr_foreground_new(
                0xD3 * 257, 0x2F * 257, 0x2F * 257));
            gtk_label_set_attributes(GTK_LABEL(error), attrs);
            pango_attr_list_unref(attrs);
            gtk_box_append(GTK_BOX(column), scroll);
            gtk_box_append(GTK_BOX(column), error);
            GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));
            g_object_set_data(G_OBJECT(buffer), "marino-javascript-error", error);
            if (has_area_height && height_is_percent) {
                gtk_widget_set_hexpand(column, TRUE);
                gtk_widget_set_vexpand(column, TRUE);
                gtk_widget_set_halign(column, GTK_ALIGN_FILL);
                gtk_widget_set_valign(column, GTK_ALIGN_FILL);
            }
            javascript_highlight_buffer(buffer);
            javascript_indent_attach(GTK_TEXT_VIEW(text_view));
            field = column;
        }
        StatusBinding *binding =
            new_status_binding(status, label, runtime, control_id, "input");
        g_signal_connect_data(gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view)),
                              "changed", G_CALLBACK(on_text_buffer_changed),
                              binding, free_status_binding, 0);
        append_control(parent, labeled_control(label, field), spec, control_id, runtime);
        return TRUE;
    }
    if (g_str_equal(type, "checkbox")) {
        const char *label;
        gboolean checked;
        ui_read_string(spec, "label", &label);
        ui_read_boolean(spec, "checked", &checked);
        GtkWidget *checkbox = gtk_check_button_new_with_label(label);
        gtk_check_button_set_active(GTK_CHECK_BUTTON(checkbox), checked);
        StatusBinding *binding =
            new_status_binding(status, label, runtime, control_id, "change");
        g_signal_connect_data(checkbox, "toggled", G_CALLBACK(on_checkbox_toggled),
                              binding, free_status_binding, 0);
        append_control(parent, checkbox, spec, control_id, runtime);
        return TRUE;
    }
    if (g_str_equal(type, "radioGroup")) {
        const char *label;
        int selected_index;
        JsonArray *options;
        ui_read_string(spec, "label", &label);
        ui_read_integer(spec, "selectedIndex", &selected_index);
        ui_read_array(spec, "options", &options);
        GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        GtkWidget *caption = gtk_label_new(label);
        gtk_widget_set_halign(caption, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(box), caption);
        GtkCheckButton *first = NULL;
        for (guint index = 0; index < json_array_get_length(options); index++) {
            const char *option =
                json_node_get_string(json_array_get_element(options, index));
            GtkWidget *radio = gtk_check_button_new_with_label(option);
            if (first == NULL) {
                first = GTK_CHECK_BUTTON(radio);
            } else {
                gtk_check_button_set_group(GTK_CHECK_BUTTON(radio), first);
            }
            if ((int) index == selected_index) {
                gtk_check_button_set_active(GTK_CHECK_BUTTON(radio), TRUE);
            }
            RadioBinding *binding = g_new0(RadioBinding, 1);
            binding->binding =
                new_status_binding(status, label, runtime, control_id, "change");
            binding->option = g_strdup(option);
            g_signal_connect_data(radio, "toggled", G_CALLBACK(on_radio_toggled),
                                  binding, free_radio_binding, 0);
            gtk_box_append(GTK_BOX(box), radio);
        }
        append_control(parent, box, spec, control_id, runtime);
        return TRUE;
    }
    if (g_str_equal(type, "slider")) {
        const char *label;
        int minimum;
        int maximum;
        int value;
        ui_read_string(spec, "label", &label);
        ui_read_integer(spec, "min", &minimum);
        ui_read_integer(spec, "max", &maximum);
        ui_read_integer(spec, "value", &value);
        GtkWidget *scale =
            gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, minimum, maximum, 1);
        gtk_scale_set_draw_value(GTK_SCALE(scale), TRUE);
        gtk_range_set_value(GTK_RANGE(scale), value);
        StatusBinding *binding =
            new_status_binding(status, label, runtime, control_id, "input");
        g_signal_connect_data(scale, "value-changed", G_CALLBACK(on_slider_changed),
                              binding, free_status_binding, 0);
        append_control(parent, labeled_control(label, scale), spec, control_id, runtime);
        return TRUE;
    }
    if (g_str_equal(type, "list")) {
        const char *label;
        int selected_index;
        JsonArray *items;
        ui_read_string(spec, "label", &label);
        ui_read_integer(spec, "selectedIndex", &selected_index);
        ui_read_array(spec, "options", &items);
        GtkWidget *list = gtk_list_box_new();
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_SINGLE);
        for (guint index = 0; index < json_array_get_length(items); index++) {
            const char *text = json_node_get_string(json_array_get_element(items, index));
            GtkWidget *row_label = gtk_label_new(text);
            gtk_widget_set_halign(row_label, GTK_ALIGN_START);
            gtk_list_box_append(GTK_LIST_BOX(list), row_label);
            if ((int) index == selected_index) {
                gtk_list_box_select_row(GTK_LIST_BOX(list),
                    gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), (int) index));
            }
        }
        GtkWidget *scroll = gtk_scrolled_window_new();
        gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 96);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                       GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        if (json_object_has_member(spec, "height")) {
            gtk_widget_set_vexpand(scroll, TRUE);
            gtk_widget_set_valign(scroll, GTK_ALIGN_FILL);
        }
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), list);
        StatusBinding *binding =
            new_status_binding(status, label, runtime, control_id, "change");
        g_signal_connect_data(list, "row-selected", G_CALLBACK(on_list_selected),
                              binding, free_status_binding, 0);
        /* A click on the selected row emits row-activated and not row-selected. */
        g_signal_connect_data(list, "row-activated", G_CALLBACK(on_list_selected),
                              binding, NULL, 0);
        append_control(parent, labeled_control(label, scroll), spec, control_id, runtime);
        return TRUE;
    }
    if (g_str_equal(type, "scrollPanel")) {
        const char *label;
        int height;
        gboolean is_percent;
        double height_value;
        JsonArray *children;
        ui_read_string(spec, "label", &label);
        ui_read_dimension(spec, "height", &is_percent, &height_value);
        height = is_percent ? -1 : (int) height_value;
        ui_read_array(spec, "children", &children);
        GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
        GtkWidget *caption = gtk_label_new(label);
        gtk_widget_set_halign(caption, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(box), caption);
        GtkWidget *scroll = gtk_scrolled_window_new();
        gtk_widget_set_size_request(scroll, -1, height);
        if (is_percent) {
            gtk_widget_set_vexpand(scroll, TRUE);
            track_responsive_size(scroll, parent,
                                  FALSE, -1, FALSE, 0,
                                  TRUE, -1, TRUE, height_value,
                                  FALSE, 0, NULL);
        }
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                       GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        GtkWidget *child_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
        for (guint index = 0; index < json_array_get_length(children); index++) {
            const char *child_id =
                json_node_get_string(json_array_get_element(children, index));
            JsonNode *child_node = json_object_get_member(controls, child_id);
            if (!control_renderer_render(child_id, json_node_get_object(child_node),
                                         controls, child_box, status, runtime)) {
                return FALSE;
            }
        }
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), child_box);
        gtk_box_append(GTK_BOX(box), scroll);
        append_control(parent, box, spec, control_id, runtime);
        return TRUE;
    }
    if (g_str_equal(type, "group")) {
        JsonArray *children;
        ui_read_array(spec, "children", &children);
        gboolean parent_aspect =
            g_object_get_data(G_OBJECT(parent), "marino-aspect-tree") != NULL;
        double aspect_ratio = 0;
        gboolean own_aspect = json_object_has_member(spec, "aspectRatio") &&
            read_aspect_ratio(spec, &aspect_ratio);
        gboolean aspect_tree = parent_aspect || own_aspect;
        GtkWidget *box = gtk_box_new(
            GTK_ORIENTATION_VERTICAL, aspect_tree ? 0 : 12);
        if (aspect_tree) {
            g_object_set_data(G_OBJECT(box), "marino-aspect-tree",
                              GINT_TO_POINTER(1));
        }
        if (own_aspect) {
            track_aspect_fit(box, spec, aspect_ratio);
        }
        for (guint index = 0; index < json_array_get_length(children); index++) {
            const char *child_id =
                json_node_get_string(json_array_get_element(children, index));
            JsonNode *child_node = json_object_get_member(controls, child_id);
            if (!control_renderer_render(child_id, json_node_get_object(child_node),
                                         controls, box, status, runtime)) {
                return FALSE;
            }
        }
        if (json_object_has_member(spec, "layout")) {
            control_renderer_track_layout(
                box, json_object_get_object_member(spec, "layout"));
        }
        append_control(parent, box, spec, control_id, runtime);
        return TRUE;
    }
    if (g_str_equal(type, "panel")) {
        JsonArray *children;
        ui_read_array(spec, "children", &children);
        GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
        gtk_widget_set_hexpand(box, TRUE);
        gtk_widget_set_vexpand(box, TRUE);
        for (guint index = 0; index < json_array_get_length(children); index++) {
            const char *child_id =
                json_node_get_string(json_array_get_element(children, index));
            JsonNode *child_node = json_object_get_member(controls, child_id);
            if (!control_renderer_render(child_id, json_node_get_object(child_node),
                                         controls, box, status, runtime)) {
                return FALSE;
            }
        }
        append_control(parent, box, spec, control_id, runtime);
        return TRUE;
    }
    if (g_str_equal(type, "dialog")) {
        const char *label = "Dialog";
        JsonArray *children;
        GtkWidget *dialog;
        GtkWidget *box;
        ui_read_string(spec, "label", &label);
        ui_read_array(spec, "children", &children);
        dialog = gtk_window_new();
        gtk_window_set_title(GTK_WINDOW(dialog), label);
        gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
        gtk_window_set_transient_for(GTK_WINDOW(dialog), action_runtime_window(runtime));
        gtk_window_set_destroy_with_parent(GTK_WINDOW(dialog), TRUE);
        gtk_window_set_resizable(GTK_WINDOW(dialog), FALSE);
        gtk_window_set_default_size(GTK_WINDOW(dialog), 320, -1);
        g_signal_connect(dialog, "close-request", G_CALLBACK(on_dialog_close_request), NULL);
        box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
        gtk_widget_set_margin_top(box, 16);
        gtk_widget_set_margin_bottom(box, 16);
        gtk_widget_set_margin_start(box, 16);
        gtk_widget_set_margin_end(box, 16);
        for (guint index = 0; index < json_array_get_length(children); index++) {
            const char *child_id =
                json_node_get_string(json_array_get_element(children, index));
            JsonNode *child_node = json_object_get_member(controls, child_id);
            if (!control_renderer_render(child_id, json_node_get_object(child_node),
                                         controls, box, status, runtime)) {
                gtk_window_destroy(GTK_WINDOW(dialog));
                return FALSE;
            }
        }
        gtk_window_set_child(GTK_WINDOW(dialog), box);
        {
            const char *background = NULL;
            const char *foreground = NULL;
            resolve_control_colors(spec, &background, &foreground);
            if (background != NULL || foreground != NULL) {
                control_renderer_style_widget(dialog, background, foreground);
                control_renderer_style_widget(box, background, foreground);
            }
        }
        gtk_widget_set_visible(dialog, FALSE);
        action_runtime_register(runtime, control_id, dialog);
        return TRUE;
    }
    if (g_str_equal(type, "wireframe")) {
        GtkWidget *area = gtk_drawing_area_new();
        gtk_widget_set_hexpand(area, TRUE);
        gtk_widget_set_halign(area, GTK_ALIGN_FILL);
        gtk_widget_set_vexpand(area, TRUE);
        gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(area), 120);
        gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), 80);
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), wire_draw, NULL, NULL);
        g_object_set_data(G_OBJECT(area), "marino-wireframe", GINT_TO_POINTER(1));
        append_control(parent, area, spec, control_id, runtime);
        return TRUE;
    }
    if (g_str_equal(type, "image")) {
        GtkWidget *picture = gtk_picture_new();
        gtk_picture_set_content_fit(GTK_PICTURE(picture), GTK_CONTENT_FIT_CONTAIN);
        gtk_picture_set_can_shrink(GTK_PICTURE(picture), TRUE);
        gtk_widget_set_hexpand(picture, TRUE);
        gtk_widget_set_halign(picture, GTK_ALIGN_FILL);
        append_control(parent, picture, spec, control_id, runtime);
        return TRUE;
    }
#if MARINO_CAP_GRAPHICS
    if (g_str_equal(type, "graphics")) {
        const char *background = NULL;
        double aspect_ratio = 0;
        GtkWidget *area;
        if (json_object_has_member(spec, "backgroundColor")) {
            ui_read_string(spec, "backgroundColor", &background);
        }
        area = graphics_view_new(control_id, background);
        if (json_object_has_member(spec, "scene")) {
            const char *scene = NULL;
            GraphicsView *graphics = graphics_view_lookup(control_id);
            if (ui_read_string(spec, "scene", &scene) && graphics != NULL) {
                graphics_view_set_scene(graphics, scene);
            }
        }
        if (json_object_has_member(spec, "aspectRatio") &&
            read_aspect_ratio(spec, &aspect_ratio)) {
            track_aspect_fit(area, spec, aspect_ratio);
        }
        append_control(parent, area, spec, control_id, runtime);
        return TRUE;
    }
#endif
    return FALSE;
}
