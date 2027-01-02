/* Clip playback, sticks, and sprite-frame checks. Included by graphics_world.c. */

void graphics_anim_state_free(gpointer data)
{
    GraphicsAnimState *state = data;
    if (state == NULL) return;
    g_free(state->name);
    g_free(state->clip);
    g_free(state);
}

void graphics_anim_transition_free(gpointer data)
{
    GraphicsAnimTransition *transition = data;
    if (transition == NULL) return;
    g_free(transition->from_state);
    g_free(transition->to_state);
    g_free(transition->parameter);
    g_free(transition->op);
    g_free(transition);
}

void graphics_anim_parameter_free(gpointer data)
{
    GraphicsAnimParameter *parameter = data;
    if (parameter == NULL) return;
    g_free(parameter->name);
    g_free(parameter);
}

static void clip_track_free(gpointer data)
{
    GraphicsClipTrack *track = data;
    guint index;
    if (track == NULL) return;
    g_free(track->path);
    if (track->keys != NULL) {
        for (index = 0; index < track->keys->len; index++) {
            GraphicsClipKey *key = &g_array_index(track->keys, GraphicsClipKey, index);
            g_free(key->text);
        }
        g_array_free(track->keys, TRUE);
    }
    g_free(track);
}

static void clip_event_free(gpointer data)
{
    GraphicsClipEvent *event = data;
    if (event == NULL) return;
    g_free(event->function);
    g_free(event);
}

void graphics_clip_free(gpointer data)
{
    GraphicsClip *clip = data;
    guint index;
    if (clip == NULL) return;
    if (clip->tracks != NULL) {
        for (index = 0; index < clip->tracks->len; index++) clip_track_free(g_ptr_array_index(clip->tracks, index));
        g_ptr_array_free(clip->tracks, TRUE);
    }
    if (clip->events != NULL) {
        for (index = 0; index < clip->events->len; index++) clip_event_free(g_ptr_array_index(clip->events, index));
        g_ptr_array_free(clip->events, TRUE);
    }
    g_free(clip);
}

const char *graphics_world_define_sprite(GraphicsWorld *world, const char *key,
                                        const GraphicsSpriteRect *rect)
{
    GraphicsSpriteRect *stored;
    if (world == NULL || key == NULL || rect == NULL) return "sprites must be an object.";
    stored = g_new(GraphicsSpriteRect, 1);
    *stored = *rect;
    g_hash_table_insert(world->sprites, g_strdup(key), stored);
    return NULL;
}

#if MARINO_CAP_GRAPHICS_MOTION
const char *graphics_world_define_clip(GraphicsWorld *world, const char *path, GraphicsClip *clip)
{
    if (world == NULL || path == NULL || path[0] == '\0') {
        graphics_clip_free(clip);
        return "Clip '' was not found.";
    }
    g_hash_table_insert(world->clips, g_strdup(path), clip);
    return NULL;
}

typedef struct {
    int kind;
    double number;
    const char *text;
    gboolean flag;
} SampledValue;

static gboolean pose_key(const char *name)
{
    return g_str_equal(name, "x") || g_str_equal(name, "y") || g_str_equal(name, "z") ||
        g_str_equal(name, "rotation") || g_str_equal(name, "rotationX") ||
        g_str_equal(name, "rotationY") || g_str_equal(name, "rotationZ") ||
        g_str_equal(name, "scaleX") || g_str_equal(name, "scaleY") || g_str_equal(name, "scaleZ");
}

static gboolean strict_component_index(const char *text, int *index)
{
    char *end = NULL;
    long value;
    if (text == NULL || text[0] < '0' || text[0] > '9') return FALSE;
    if (text[0] == '0' && text[1] != '\0') return FALSE;
    value = strtol(text, &end, 10);
    if (end == text || *end != '\0' || value < 0 || value > 1000000) return FALSE;
    *index = (int) value;
    return TRUE;
}

static const char *apply_sampled(GraphicsWorld *world, WorldNode *node, const char *path,
                                const SampledValue *value)
{
    const char *dot;
    char *head;
    const char *rest;
    int index;
    GraphicsPart *part;
    if (g_str_has_prefix(path, "bone:")) {
        const char *bone_path = path + 5;
        const char *bone_dot = strrchr(bone_path, '.');
        char *bone_id;
        WorldNode *bone;
        if (bone_dot == NULL || bone_dot == bone_path) {
            return failf(world, "clip path '%s' is not a pose or component field.", path);
        }
        bone_id = g_strndup(bone_path, (gsize) (bone_dot - bone_path));
        bone = lookup_node(world, bone_id);
        g_free(bone_id);
        if (bone == NULL || !pose_key(bone_dot + 1)) {
            return failf(world, "clip path '%s' is not a pose or component field.", path);
        }
        if (value->kind != GRAPHICS_VALUE_NUMBER || !isfinite(value->number)) {
            return failf(world, "%s must be a finite number.", bone_dot + 1);
        }
        return apply_pose_value(world, bone, bone_dot + 1, value->number);
    }
    if (pose_key(path)) {
        if (value->kind != GRAPHICS_VALUE_NUMBER) return failf(world, "%s must be a finite number.", path);
        return apply_pose_value(world, node, path, value->number);
    }
    dot = strchr(path, '.');
    if (dot == NULL || dot == path) {
        return failf(world, "clip path '%s' is not a pose or component field.", path);
    }
    head = g_strndup(path, (gsize) (dot - path));
    rest = dot + 1;
    if (!strict_component_index(head, &index)) {
        const char *error = failf(world, "clip path '%s' is not a pose or component field.", path);
        g_free(head);
        return error;
    }
    g_free(head);
    if (node->parts == NULL || index < 0 || (guint) index >= node->parts->len) {
        return failf(world, "clip path '%s' is not a component.", path);
    }
    part = g_ptr_array_index(node->parts, index);
    if (g_str_has_prefix(rest, "fields.")) {
        const char *name = rest + 7;
        guint field_index;
        if (name[0] == '\0' || part->kind != GRAPHICS_PART_SCRIPT || part->fields == NULL) {
            return failf(world, "script has no field '%s'.", name);
        }
        for (field_index = 0; field_index < part->fields->len; field_index++) {
            GraphicsField *field = g_ptr_array_index(part->fields, field_index);
            if (field->name == NULL || !g_str_equal(field->name, name)) continue;
            if (value->kind == GRAPHICS_VALUE_NUMBER) {
                field->kind = GRAPHICS_FIELD_NUMBER;
                field->number = value->number;
            } else if (value->kind == GRAPHICS_VALUE_BOOL) {
                field->kind = GRAPHICS_FIELD_BOOL;
                field->flag = value->flag;
            } else {
                field->kind = GRAPHICS_FIELD_STRING;
                g_free(field->text);
                field->text = g_strdup(value->text != NULL ? value->text : "");
            }
            return NULL;
        }
        return failf(world, "script has no field '%s'.", name);
    }
    if (g_str_equal(rest, "frame")) {
        g_free(part->frame);
        part->frame = g_strdup(value->kind == GRAPHICS_VALUE_STRING && value->text != NULL ? value->text : "");
        return NULL;
    }
    if (value->kind == GRAPHICS_VALUE_NUMBER) {
        if (g_str_equal(rest, "width")) part->width = value->number;
        else if (g_str_equal(rest, "height")) part->height = value->number;
        else if (g_str_equal(rest, "order")) part->order = value->number;
        else if (g_str_equal(rest, "radius")) part->radius = value->number;
    } else if (value->kind == GRAPHICS_VALUE_BOOL) {
        if (g_str_equal(rest, "flipX")) part->flip_x = value->flag;
        else if (g_str_equal(rest, "flipY")) part->flip_y = value->flag;
        else if (g_str_equal(rest, "tile")) part->tile = value->flag;
        else if (g_str_equal(rest, "enabled")) part->enabled = value->flag;
    }
    return NULL;
}

static gboolean sample_track(const GraphicsClipTrack *track, double time, SampledValue *out)
{
    guint index = 0;
    GraphicsClipKey *left;
    GraphicsClipKey *right;
    if (track->keys == NULL || track->keys->len == 0) return FALSE;
    left = &g_array_index(track->keys, GraphicsClipKey, 0);
    if (time <= left->time) {
        out->kind = left->kind;
        out->number = left->number;
        out->text = left->text;
        out->flag = left->flag;
        return TRUE;
    }
    while (index + 1 < track->keys->len) {
        GraphicsClipKey *next = &g_array_index(track->keys, GraphicsClipKey, index + 1);
        if (next->time > time) break;
        index += 1;
    }
    left = &g_array_index(track->keys, GraphicsClipKey, index);
    if (index + 1 >= track->keys->len) {
        out->kind = left->kind;
        out->number = left->number;
        out->text = left->text;
        out->flag = left->flag;
        return TRUE;
    }
    right = &g_array_index(track->keys, GraphicsClipKey, index + 1);
    if (left->kind == GRAPHICS_VALUE_BOOL || left->kind == GRAPHICS_VALUE_STRING ||
        right->kind != GRAPHICS_VALUE_NUMBER || left->kind != GRAPHICS_VALUE_NUMBER) {
        const GraphicsClipKey *chosen = time < right->time ? left : right;
        out->kind = chosen->kind;
        out->number = chosen->number;
        out->text = chosen->text;
        out->flag = chosen->flag;
        return TRUE;
    }
    {
        double span = right->time - left->time;
        double blend = span == 0.0 ? 1.0 : (time - left->time) / span;
        out->kind = GRAPHICS_VALUE_NUMBER;
        out->number = left->number + (right->number - left->number) * blend;
        out->text = NULL;
        out->flag = FALSE;
    }
    return TRUE;
}

static const char *apply_tracks(GraphicsWorld *world, WorldNode *node, const GraphicsClip *clip, double time)
{
    guint index;
    for (index = 0; clip->tracks != NULL && index < clip->tracks->len; index++) {
        GraphicsClipTrack *track = g_ptr_array_index(clip->tracks, index);
        SampledValue sampled;
        const char *error;
        if (!sample_track(track, time, &sampled)) continue;
        error = apply_sampled(world, node, track->path, &sampled);
        if (error != NULL) return error;
    }
    return NULL;
}

const char *graphics_world_apply_clip(GraphicsWorld *world, const char *id,
                                     const GraphicsClip *clip, double time)
{
    WorldNode *node;
    const char *error;
    double at;
    if (world == NULL || clip == NULL) return "a clip must be an object.";
    if (!isfinite(time)) return "time must be a finite number.";
    error = require_node(world, id, "sample", &node);
    if (error != NULL) return error;
    at = time;
    if (at < 0.0) at = 0.0;
    if (at > clip->length) at = clip->length;
    return apply_tracks(world, node, clip, at);
}

static GraphicsPart *animator_at(GraphicsWorld *world, const char *id, int index,
                                const char *label, const char **error)
{
    WorldNode *node;
    *error = require_node(world, id, label, &node);
    if (*error != NULL) return NULL;
    if (index < 0 || node->parts == NULL || (guint) index >= node->parts->len) {
        *error = failf(world, "Component index %d is out of range.", index);
        return NULL;
    }
    {
        GraphicsPart *part = g_ptr_array_index(node->parts, index);
        if (part->kind != GRAPHICS_PART_ANIMATOR) {
            *error = "component is not an animator.";
            return NULL;
        }
        return part;
    }
}

const char *graphics_world_set_parameter(GraphicsWorld *world, const char *id, int index,
                                        const char *name, gboolean boolean, gboolean flag,
                                        double number)
{
    const char *error = NULL;
    GraphicsPart *animator;
    GraphicsAnimParameter *parameter;
    if (name == NULL) name = "";
    animator = animator_at(world, id, index, "setParameter", &error);
    if (animator == NULL) return error;
    parameter = g_hash_table_lookup(animator->anim_parameters, name);
    if (parameter == NULL) return failf(world, "Unknown parameter '%s'.", name);
    if (parameter->kind == 2) return failf(world, "trigger '%s' is set with setTrigger.", name);
    if (parameter->kind == 1) {
        if (!boolean) return failf(world, "%s must be a boolean.", name);
        parameter->flag = flag;
        return NULL;
    }
    if (!isfinite(number)) return failf(world, "%s must be a finite number.", name);
    parameter->number = number;
    return NULL;
}

const char *graphics_world_set_trigger(GraphicsWorld *world, const char *id, int index,
                                      const char *name)
{
    const char *error = NULL;
    GraphicsPart *animator;
    GraphicsAnimParameter *parameter;
    if (name == NULL) name = "";
    animator = animator_at(world, id, index, "setTrigger", &error);
    if (animator == NULL) return error;
    parameter = g_hash_table_lookup(animator->anim_parameters, name);
    if (parameter == NULL) return failf(world, "Unknown parameter '%s'.", name);
    if (parameter->kind != 2) return failf(world, "parameter '%s' is not a trigger.", name);
    parameter->flag = TRUE;
    return NULL;
}

static const char *push_clip_event(GraphicsWorld *world, WorldNode *node, const char *source, double time)
{
    GString *extra;
    WorldCall *call;
    if (g_queue_get_length(world->calls) >= WORLD_CALL_LIMIT) return "Too many script calls.";
    queue_call(world, source, FALSE, "clip", node->id, NULL);
    call = g_queue_peek_tail(world->calls);
    extra = g_string_new("{\"value\":");
    append_json_number(extra, time);
    g_string_append_c(extra, '}');
    if (call != NULL) call->extra_json = g_string_free(extra, FALSE);
    else g_string_free(extra, TRUE);
    return NULL;
}

static gint event_time_order(gconstpointer left, gconstpointer right, gpointer user)
{
    const GraphicsClipEvent *first = *(const GraphicsClipEvent * const *) left;
    const GraphicsClipEvent *second = *(const GraphicsClipEvent * const *) right;
    gboolean forward = GPOINTER_TO_INT(user);
    if (first->time == second->time) return 0;
    if (forward) return first->time < second->time ? -1 : 1;
    return first->time > second->time ? -1 : 1;
}

static const char *fire_events(GraphicsWorld *world, WorldNode *node, GraphicsClip *clip,
                               double from, double to, gboolean forward)
{
    GPtrArray *found = g_ptr_array_new();
    guint index;
    const char *error = NULL;
    for (index = 0; clip->events != NULL && index < clip->events->len; index++) {
        GraphicsClipEvent *event = g_ptr_array_index(clip->events, index);
        if (forward) {
            if (event->time > from && event->time <= to) g_ptr_array_add(found, event);
        } else if (event->time >= to && event->time < from) {
            g_ptr_array_add(found, event);
        }
    }
    g_ptr_array_sort_with_data(found, event_time_order, GINT_TO_POINTER(forward ? 1 : 0));
    for (index = 0; error == NULL && index < found->len; index++) {
        GraphicsClipEvent *event = g_ptr_array_index(found, index);
        error = push_clip_event(world, node, event->function, event->time);
    }
    g_ptr_array_free(found, TRUE);
    return error;
}

static const char *fire_time_zero(GraphicsWorld *world, WorldNode *node, GraphicsClip *clip)
{
    guint index;
    for (index = 0; clip->events != NULL && index < clip->events->len; index++) {
        GraphicsClipEvent *event = g_ptr_array_index(clip->events, index);
        const char *error;
        if (event->time != 0.0) continue;
        error = push_clip_event(world, node, event->function, 0.0);
        if (error != NULL) return error;
    }
    return NULL;
}

static GraphicsAnimState *find_state(GraphicsPart *animator, const char *name)
{
    guint index;
    if (animator->anim_states == NULL || name == NULL) return NULL;
    for (index = 0; index < animator->anim_states->len; index++) {
        GraphicsAnimState *state = g_ptr_array_index(animator->anim_states, index);
        if (state->name != NULL && g_str_equal(state->name, name)) return state;
    }
    return NULL;
}

static const char *enter_state(GraphicsWorld *world, GraphicsPart *animator, const char *name)
{
    if (find_state(animator, name) == NULL) return failf(world, "Unknown animator state '%s'.", name != NULL ? name : "");
    g_free(animator->anim_state);
    animator->anim_state = g_strdup(name);
    animator->anim_time = 0.0;
    animator->anim_playing = TRUE;
    return NULL;
}

static gboolean transition_matches(GraphicsPart *animator, GraphicsAnimTransition *transition)
{
    GraphicsAnimParameter *parameter;
    if (animator->anim_state == NULL || transition->from_state == NULL ||
        !g_str_equal(transition->from_state, animator->anim_state)) return FALSE;
    parameter = g_hash_table_lookup(animator->anim_parameters, transition->parameter);
    if (parameter == NULL || transition->op == NULL) return FALSE;
    if (g_str_equal(transition->op, "true")) return parameter->flag == TRUE && parameter->kind != 0;
    if (g_str_equal(transition->op, "false")) return parameter->flag == FALSE && parameter->kind != 0;
    if (g_str_equal(transition->op, "greater")) return parameter->kind == 0 && parameter->number > transition->number;
    if (g_str_equal(transition->op, "less")) return parameter->kind == 0 && parameter->number < transition->number;
    return FALSE;
}

static const char *play_clip(GraphicsWorld *world, WorldNode *node, GraphicsPart *animator,
                            GraphicsAnimState *state, double dt)
{
    const char *path;
    GraphicsClip *clip;
    double time;
    double left;
    gboolean forward;
    gboolean loop;
    int guard = 0;
    const char *error;
    path = animator->anim_clips != NULL && state->clip != NULL
        ? g_hash_table_lookup(animator->anim_clips, state->clip) : NULL;
    if (path == NULL || path[0] == '\0') return failf(world, "Unknown clip '%s'.", state->clip != NULL ? state->clip : "");
    clip = g_hash_table_lookup(world->clips, path);
    if (clip == NULL) return failf(world, "Clip '%s' was not found.", path);
    loop = state->loop;
    time = animator->anim_time;
    left = dt * state->speed;
    forward = left >= 0.0;
    if (left < 0.0) left = -left;
    while (left > 1e-12 && guard < 8) {
        guard += 1;
        if (forward) {
            double end = time + left;
            if (!loop || end < clip->length) {
                double stop = end < clip->length ? end : clip->length;
                error = fire_events(world, node, clip, time, stop, TRUE);
                if (error != NULL) return error;
                time = loop ? end : stop;
                if (loop && time >= clip->length) {
                    time -= clip->length;
                    error = fire_time_zero(world, node, clip);
                    if (error != NULL) return error;
                }
                left = 0.0;
            } else {
                error = fire_events(world, node, clip, time, clip->length, TRUE);
                if (error != NULL) return error;
                left -= clip->length - time;
                time = 0.0;
                error = fire_time_zero(world, node, clip);
                if (error != NULL) return error;
            }
        } else {
            double end = time - left;
            if (!loop || end > 0.0) {
                double stop = end > 0.0 ? end : 0.0;
                error = fire_events(world, node, clip, time, stop, FALSE);
                if (error != NULL) return error;
                time = loop ? end : stop;
                if (loop && time <= 0.0) {
                    time += clip->length;
                    error = fire_time_zero(world, node, clip);
                    if (error != NULL) return error;
                }
                left = 0.0;
            } else {
                error = fire_events(world, node, clip, time, 0.0, FALSE);
                if (error != NULL) return error;
                left -= time;
                time = clip->length;
            }
        }
    }
    if (loop) {
        if (time < 0.0) time = 0.0;
        if (time >= clip->length) time -= clip->length;
    }
    animator->anim_time = time;
    return apply_tracks(world, node, clip, time);
}

const char *graphics_world_sample_animation(GraphicsWorld *world)
{
    guint index;
    if (world == NULL || world->paused) return NULL;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *animator = g_ptr_array_index(node->parts, part_index);
            GraphicsAnimTransition *matched = NULL;
            GraphicsAnimState *state;
            const char *error;
            guint transition_index;
            if (animator->kind != GRAPHICS_PART_ANIMATOR || !animator->enabled) continue;
            if (!animator->anim_playing) {
                const char *start = animator->anim_default != NULL ? animator->anim_default : "";
                if (start[0] == '\0' && animator->anim_states != NULL && animator->anim_states->len > 0) {
                    GraphicsAnimState *first = g_ptr_array_index(animator->anim_states, 0);
                    start = first->name != NULL ? first->name : "";
                }
                if (start[0] == '\0') continue;
                error = enter_state(world, animator, start);
                if (error != NULL) return error;
            }
            for (transition_index = 0; animator->anim_transitions != NULL &&
                 transition_index < animator->anim_transitions->len; transition_index++) {
                GraphicsAnimTransition *transition = g_ptr_array_index(animator->anim_transitions, transition_index);
                if (transition_matches(animator, transition)) {
                    matched = transition;
                    break;
                }
            }
            if (matched != NULL) {
                GraphicsAnimParameter *parameter = g_hash_table_lookup(animator->anim_parameters, matched->parameter);
                error = enter_state(world, animator, matched->to_state);
                if (error != NULL) return error;
                if (parameter != NULL && parameter->kind == 2) parameter->flag = FALSE;
            }
            state = find_state(animator, animator->anim_state);
            if (state == NULL) continue;
            error = play_clip(world, node, animator, state, world->frame_dt);
            if (error != NULL) return error;
        }
    }
    return graphics_pp8_after_sample(world);
}

#else
const char *graphics_world_define_clip(GraphicsWorld *world, const char *path, GraphicsClip *clip)
{
    (void) world;
    (void) path;
    graphics_clip_free(clip);
    return "Motion is not in this build.";
}

const char *graphics_world_apply_clip(GraphicsWorld *world, const char *id,
                                     const GraphicsClip *clip, double time)
{
    (void) world;
    (void) id;
    (void) clip;
    (void) time;
    return "Motion is not in this build.";
}

const char *graphics_world_set_parameter(GraphicsWorld *world, const char *id, int index,
                                        const char *name, gboolean boolean, gboolean flag,
                                        double number)
{
    (void) world;
    (void) id;
    (void) index;
    (void) name;
    (void) boolean;
    (void) flag;
    (void) number;
    return "Motion is not in this build.";
}

const char *graphics_world_set_trigger(GraphicsWorld *world, const char *id, int index,
                                      const char *name)
{
    (void) world;
    (void) id;
    (void) index;
    (void) name;
    return "Motion is not in this build.";
}

const char *graphics_world_sample_animation(GraphicsWorld *world)
{
    return graphics_pp8_after_sample(world);
}
#endif

static gboolean control_hit(GraphicsWorld *world, double x, double y, WorldNode **node_out,
                            GraphicsPart **part_out, int *index_out, GraphicsPose *pose_out)
{
    gboolean found = FALSE;
    guint index;
    *node_out = NULL;
    *part_out = NULL;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        GraphicsPose pose;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        pose = world_pose(world, node);
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            double dx;
            double dy;
            if (!part->enabled) continue;
            if (part->kind != GRAPHICS_PART_STICK && part->kind != GRAPHICS_PART_TOUCH) continue;
            if (part->kind == GRAPHICS_PART_STICK && part->space_name != NULL &&
                g_str_equal(part->space_name, "world")) continue;
            dx = x - pose.x;
            dy = y - pose.y;
            if (dx * dx + dy * dy <= part->radius * part->radius) {
                *node_out = node;
                *part_out = part;
                *index_out = (int) part_index;
                *pose_out = pose;
                found = TRUE;
            }
        }
    }
    return found;
}

static void drive_control(GraphicsPart *part, const GraphicsPose *pose, double x, double y)
{
    if (part->kind == GRAPHICS_PART_TOUCH) {
        part->has_drive = TRUE;
        part->drive_x = 1.0;
        part->drive_y = 0.0;
        return;
    }
    {
        double axis_x = part->radius != 0.0 ? (x - pose->x) / part->radius : 0.0;
        double axis_y = part->radius != 0.0 ? (pose->y - y) / part->radius : 0.0;
        double length = hypot(axis_x, axis_y);
        if (length > 1.0) {
            axis_x /= length;
            axis_y /= length;
        }
        part->has_drive = TRUE;
        part->drive_x = axis_x;
        part->drive_y = axis_y;
    }
}

gboolean graphics_world_offer_pointer(GraphicsWorld *world, const char *type, double x, double y, int pointer_id)
{
    gpointer key;
    gboolean hud_consumed = FALSE;
    if (world == NULL || type == NULL) return FALSE;
    if (hud_offer_pointer(world, type, x, y, pointer_id, &hud_consumed)) {
        if (hud_consumed) return TRUE;
    }
    key = GINT_TO_POINTER(pointer_id + 1);
    if (g_str_equal(type, "down")) {
        WorldNode *node = NULL;
        GraphicsPart *part = NULL;
        GraphicsPose pose;
        int index = 0;
        PointerGrab *grab;
        if (!control_hit(world, x, y, &node, &part, &index, &pose)) return hud_consumed;
        grab = g_new0(PointerGrab, 1);
        grab->node_id = g_strdup(node->id);
        grab->index = index;
        g_hash_table_insert(world->grabs, key, grab);
        drive_control(part, &pose, x, y);
        return TRUE;
    }
    {
        PointerGrab *grab = g_hash_table_lookup(world->grabs, key);
        WorldNode *node;
        GraphicsPart *part;
        GraphicsPose pose;
        if (grab == NULL) return hud_consumed;
        node = lookup_node(world, grab->node_id);
        part = node != NULL && node->parts != NULL && grab->index >= 0 &&
            (guint) grab->index < node->parts->len
            ? g_ptr_array_index(node->parts, grab->index) : NULL;
        if (node == NULL || part == NULL) {
            g_hash_table_remove(world->grabs, key);
            return TRUE;
        }
        if (g_str_equal(type, "up") || g_str_equal(type, "cancel")) {
            part->has_drive = FALSE;
            part->drive_x = 0.0;
            part->drive_y = 0.0;
            g_hash_table_remove(world->grabs, key);
            return TRUE;
        }
        pose = world_pose(world, node);
        drive_control(part, &pose, x, y);
        return TRUE;
    }
}

static void consider_action(GraphicsPart *part, GraphicsPart **idle, GraphicsPart **driven)
{
    if (!part->enabled) return;
    if (part->kind != GRAPHICS_PART_STICK && part->kind != GRAPHICS_PART_TOUCH) return;
    *idle = part;
    if (part->has_drive) *driven = part;
}

GPtrArray *graphics_world_action_names(GraphicsWorld *world)
{
    GPtrArray *names = g_ptr_array_new_with_free_func(g_free);
    guint index;
    if (world == NULL) return names;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        if (node == NULL || node->removing || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            guint name_index;
            gboolean seen = FALSE;
            if ((part->kind != GRAPHICS_PART_STICK && part->kind != GRAPHICS_PART_TOUCH) ||
                part->control_action == NULL || part->control_action[0] == '\0') continue;
            for (name_index = 0; name_index < names->len; name_index++) {
                if (g_str_equal(g_ptr_array_index(names, name_index), part->control_action)) seen = TRUE;
            }
            if (!seen) g_ptr_array_add(names, g_strdup(part->control_action));
        }
    }
    return names;
}

gboolean graphics_world_action_reading(GraphicsWorld *world, const char *name, GraphicsActionReading *out)
{
    GraphicsPart *idle = NULL;
    GraphicsPart *driven = NULL;
    GraphicsPart *chosen;
    guint index;
    if (world == NULL || name == NULL || out == NULL) return FALSE;
    memset(out, 0, sizeof *out);
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            if (part->control_action == NULL || !g_str_equal(part->control_action, name)) continue;
            consider_action(part, &idle, &driven);
        }
    }
    chosen = driven != NULL ? driven : idle;
    if (chosen == NULL) return FALSE;
    if (chosen->kind == GRAPHICS_PART_TOUCH) {
        out->button = TRUE;
        out->value = driven != NULL ? chosen->drive_x : 0.0;
        return TRUE;
    }
    out->button = FALSE;
    out->x = driven != NULL ? chosen->drive_x : 0.0;
    out->y = driven != NULL ? chosen->drive_y : 0.0;
    return TRUE;
}

static const char *check_sprite_part(GraphicsWorld *world, GraphicsPart *part)
{
    const char *image = part->image != NULL ? part->image : "";
    const char *hash = strchr(image, '#');
    const char *named = "";
    char *path;
    char *key;
    GraphicsSpriteRect *rect;
    gboolean missing;
    if (part->has_slice) {
        GraphicsSpriteRect *sized = NULL;
        char *bare;
        if (hash != NULL) bare = g_strndup(image, (gsize) (hash - image));
        else bare = g_strdup(image);
        sized = g_hash_table_lookup(world->sprites, bare);
        if (sized == NULL || !sized->has_size) sized = g_hash_table_lookup(world->sprites, image);
        g_free(bare);
        if (sized == NULL || !sized->has_size || !(sized->tex_width > 0.0) || !(sized->tex_height > 0.0)) {
            return "sprite slice needs a texture size.";
        }
    }
    if (part->frame != NULL && part->frame[0] != '\0') named = part->frame;
    else if (hash != NULL) named = hash + 1;
    if (named[0] == '\0') return NULL;
    if (hash != NULL) path = g_strndup(image, (gsize) (hash - image));
    else path = g_strdup(image);
    key = g_strdup_printf("%s#%s", path, named);
    rect = g_hash_table_lookup(world->sprites, key);
    missing = rect == NULL && g_hash_table_lookup(world->sprites, image) == NULL;
    if (missing) {
        const char *error = failf(world, "Sprite '%s' was not found in '%s'.", named, path);
        g_free(path);
        g_free(key);
        return error;
    }
    g_free(path);
    g_free(key);
    return NULL;
}

const char *graphics_world_check_sprites(GraphicsWorld *world)
{
    guint index;
    if (world == NULL) return NULL;
    for (index = 0; index < world->order->len; index++) {
        WorldNode *node = lookup_node(world, g_ptr_array_index(world->order, index));
        guint part_index;
        if (node == NULL || node->removing || !node_active(world, node) || node->parts == NULL) continue;
        for (part_index = 0; part_index < node->parts->len; part_index++) {
            GraphicsPart *part = g_ptr_array_index(node->parts, part_index);
            const char *error;
            if (part->kind != GRAPHICS_PART_SPRITE || !part->enabled) continue;
            error = check_sprite_part(world, part);
            if (error != NULL) return error;
        }
    }
    return NULL;
}
