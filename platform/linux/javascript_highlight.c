#include "javascript_highlight.h"

#include <JavaScriptCore/JavaScript.h>

#include <string.h>

typedef struct {
    const char *name;
    gboolean prefix;
} Keyword;

static const Keyword keywords[] = {
    {"async", FALSE}, {"await", TRUE}, {"break", FALSE}, {"case", TRUE},
    {"catch", FALSE}, {"class", FALSE}, {"const", FALSE}, {"continue", FALSE},
    {"debugger", FALSE}, {"default", FALSE}, {"delete", TRUE}, {"do", TRUE},
    {"else", TRUE}, {"export", FALSE}, {"extends", FALSE}, {"false", FALSE},
    {"finally", FALSE}, {"for", FALSE}, {"function", FALSE}, {"if", FALSE},
    {"import", FALSE}, {"in", TRUE}, {"instanceof", TRUE}, {"let", FALSE},
    {"new", TRUE}, {"null", FALSE}, {"of", TRUE}, {"return", TRUE},
    {"static", FALSE}, {"super", FALSE}, {"switch", FALSE}, {"this", FALSE},
    {"throw", TRUE}, {"true", FALSE}, {"try", FALSE}, {"typeof", TRUE},
    {"undefined", FALSE}, {"var", FALSE}, {"void", TRUE}, {"while", FALSE},
    {"with", FALSE}, {"yield", TRUE},
};

static gboolean
is_ident_start(gunichar character)
{
    return (character >= 'A' && character <= 'Z') ||
           (character >= 'a' && character <= 'z') ||
           character == '_' || character == '$' || character > 127;
}

static gboolean
is_ident_part(gunichar character)
{
    return is_ident_start(character) || (character >= '0' && character <= '9');
}

static gboolean
is_digit(gunichar character)
{
    return character >= '0' && character <= '9';
}

static gboolean
is_hex(gunichar character)
{
    return is_digit(character) ||
           (character >= 'a' && character <= 'f') ||
           (character >= 'A' && character <= 'F');
}

static gboolean
is_regex_flag(gunichar character)
{
    return (character >= 'a' && character <= 'z') ||
           (character >= 'A' && character <= 'Z');
}

static int
keyword_role(const char *text, int length)
{
    for (guint index = 0; index < G_N_ELEMENTS(keywords); index++) {
        const char *name = keywords[index].name;
        if (strncmp(text, name, (size_t) length) == 0 && name[length] == '\0') {
            return keywords[index].prefix ? 2 : 1;
        }
    }
    return 0;
}

static void
step(const char **cursor, const char *end, int *index)
{
    const char *next = g_utf8_next_char(*cursor);
    if (next == *cursor && *cursor < end) next = *cursor + 1;
    *cursor = next;
    *index += 1;
}

static gunichar
peek(const char *cursor, const char *end)
{
    if (cursor >= end) return 0;
    return g_utf8_get_char(cursor);
}

static gunichar
peek_next(const char *cursor, const char *end)
{
    if (cursor >= end) return 0;
    const char *next = g_utf8_next_char(cursor);
    if (next == cursor) next = cursor + 1;
    return peek(next, end);
}

static void
add_token(GArray *tokens, int start, int end, JavascriptTokenKind kind)
{
    if (end < start) end = start;
    JavascriptToken token = {start, end, kind};
    g_array_append_val(tokens, token);
}

static void
read_number(const char **cursor, const char *end, int *index)
{
    gunichar character = peek(*cursor, end);
    gunichar next = peek_next(*cursor, end);
    if (character == '0' && (next == 'x' || next == 'X' || next == 'b' ||
                             next == 'B' || next == 'o' || next == 'O')) {
        step(cursor, end, index);
        step(cursor, end, index);
        while (is_hex(peek(*cursor, end))) step(cursor, end, index);
        return;
    }
    if (character == '.') step(cursor, end, index);
    while (is_digit(peek(*cursor, end))) step(cursor, end, index);
    if (peek(*cursor, end) == '.' && is_digit(peek_next(*cursor, end))) {
        step(cursor, end, index);
        while (is_digit(peek(*cursor, end))) step(cursor, end, index);
    }
    character = peek(*cursor, end);
    if (character == 'e' || character == 'E') {
        const char *exponent = g_utf8_next_char(*cursor);
        int exponent_index = *index + 1;
        if (exponent == *cursor && *cursor < end) {
            exponent = *cursor + 1;
        }
        gunichar sign = peek(exponent, end);
        if (sign == '+' || sign == '-') {
            const char *after = g_utf8_next_char(exponent);
            if (after == exponent && exponent < end) after = exponent + 1;
            if (is_digit(peek(after, end))) {
                exponent = after;
                exponent_index += 1;
            }
        }
        if (is_digit(peek(exponent, end))) {
            *cursor = exponent;
            *index = exponent_index;
            while (is_digit(peek(*cursor, end))) step(cursor, end, index);
        }
    }
}

static int
read_regex(const char *text, const char *end, int index)
{
    const char *cursor = text;
    int cursor_index = index;
    step(&cursor, end, &cursor_index);
    if (cursor >= end || peek(cursor, end) == '\n') return -1;
    while (cursor < end) {
        gunichar character = peek(cursor, end);
        if (character == '\n') return -1;
        if (character == '\\') {
            step(&cursor, end, &cursor_index);
            if (cursor < end) step(&cursor, end, &cursor_index);
            continue;
        }
        if (character == '[') {
            step(&cursor, end, &cursor_index);
            while (cursor < end) {
                gunichar inner = peek(cursor, end);
                if (inner == ']' || inner == '\n') break;
                if (inner == '\\' && g_utf8_next_char(cursor) < end) {
                    step(&cursor, end, &cursor_index);
                }
                step(&cursor, end, &cursor_index);
            }
            if (peek(cursor, end) != ']') return -1;
            step(&cursor, end, &cursor_index);
            continue;
        }
        if (character == '/') {
            step(&cursor, end, &cursor_index);
            while (is_regex_flag(peek(cursor, end))) step(&cursor, end, &cursor_index);
            return cursor_index;
        }
        step(&cursor, end, &cursor_index);
    }
    return -1;
}

GArray *
javascript_highlight_tokenize(const char *text)
{
    GArray *tokens = g_array_new(FALSE, FALSE, sizeof(JavascriptToken));
    if (text == NULL) return tokens;
    const char *cursor = text;
    const char *end = text + strlen(text);
    int index = 0;
    int previous = 0;
    while (cursor < end) {
        gunichar character = peek(cursor, end);
        gunichar next = peek_next(cursor, end);
        if (character == ' ' || character == '\t' || character == '\n' ||
            character == '\r' || character == '\f') {
            step(&cursor, end, &index);
            continue;
        }
        if (character == '/' && next == '/') {
            int start = index;
            step(&cursor, end, &index);
            step(&cursor, end, &index);
            while (cursor < end && peek(cursor, end) != '\n') step(&cursor, end, &index);
            add_token(tokens, start, index, JAVASCRIPT_TOKEN_COMMENT);
            continue;
        }
        if (character == '/' && next == '*') {
            int start = index;
            step(&cursor, end, &index);
            step(&cursor, end, &index);
            while (cursor < end &&
                   !(peek(cursor, end) == '*' && peek_next(cursor, end) == '/')) {
                step(&cursor, end, &index);
            }
            if (cursor < end) {
                step(&cursor, end, &index);
                step(&cursor, end, &index);
            }
            add_token(tokens, start, index, JAVASCRIPT_TOKEN_COMMENT);
            continue;
        }
        if (character == '\'' || character == '"' || character == '`') {
            gunichar quote = character;
            int start = index;
            step(&cursor, end, &index);
            while (cursor < end) {
                gunichar inner = peek(cursor, end);
                if (inner == '\\') {
                    step(&cursor, end, &index);
                    if (cursor < end) step(&cursor, end, &index);
                    continue;
                }
                if (inner == quote) {
                    step(&cursor, end, &index);
                    break;
                }
                if (quote != '`' && inner == '\n') break;
                step(&cursor, end, &index);
            }
            add_token(tokens, start, index, JAVASCRIPT_TOKEN_STRING);
            previous = 1;
            continue;
        }
        if (character == '/' && (previous == 0 || previous == 2)) {
            int regex_end = read_regex(cursor, end, index);
            if (regex_end > index) {
                add_token(tokens, index, regex_end, JAVASCRIPT_TOKEN_STRING);
                while (index < regex_end && cursor < end) step(&cursor, end, &index);
                previous = 1;
                continue;
            }
        }
        if (is_digit(character) || (character == '.' && is_digit(next))) {
            int start = index;
            read_number(&cursor, end, &index);
            add_token(tokens, start, index, JAVASCRIPT_TOKEN_NUMBER);
            previous = 1;
            continue;
        }
        if (is_ident_start(character)) {
            int start = index;
            const char *start_cursor = cursor;
            step(&cursor, end, &index);
            while (is_ident_part(peek(cursor, end))) step(&cursor, end, &index);
            int length = (int) (cursor - start_cursor);
            int role = length == index - start ? keyword_role(start_cursor, length) : 0;
            if (role != 0) {
                add_token(tokens, start, index, JAVASCRIPT_TOKEN_KEYWORD);
                previous = role == 2 ? 2 : 1;
            } else {
                previous = 1;
            }
            continue;
        }
        gunichar operator = character;
        const char *earlier = g_utf8_find_prev_char(text, cursor);
        gunichar before = earlier == NULL ? 0 : g_utf8_get_char(earlier);
        gboolean doubled = (operator == '+' || operator == '-') && before == operator;
        step(&cursor, end, &index);
        if (doubled || operator == ')' || operator == ']' ||
            operator == '}' || operator == '.') {
            previous = 1;
        } else {
            previous = 2;
        }
    }
    return tokens;
}

static gboolean
scheme_is_dark(void)
{
    GtkSettings *settings = gtk_settings_get_default();
    GtkInterfaceColorScheme scheme = GTK_INTERFACE_COLOR_SCHEME_DEFAULT;
    if (settings != NULL) {
        g_object_get(settings, "gtk-interface-color-scheme", &scheme, NULL);
    }
    if (scheme == GTK_INTERFACE_COLOR_SCHEME_DARK) return TRUE;
    if (scheme == GTK_INTERFACE_COLOR_SCHEME_LIGHT) return FALSE;
    char *theme = NULL;
    if (settings != NULL) {
        g_object_get(settings, "gtk-theme-name", &theme, NULL);
    }
    gboolean dark = theme != NULL && g_strrstr(theme, "dark") != NULL;
    g_free(theme);
    return dark;
}

static void
ensure_tags(GtkTextBuffer *buffer, gboolean dark)
{
    GtkTextTagTable *table = gtk_text_buffer_get_tag_table(buffer);
    if (gtk_text_tag_table_lookup(table, "js-error") == NULL) {
        GdkRGBA color;
        gdk_rgba_parse(&color, dark ? "#ff8a80" : "#d32f2f");
        gtk_text_buffer_create_tag(buffer, "js-error",
                                   "underline", PANGO_UNDERLINE_ERROR,
                                   "underline-rgba", &color,
                                   NULL);
    }
    if (gtk_text_tag_table_lookup(table, "js-keyword") != NULL) return;
    gtk_text_buffer_create_tag(buffer, "js-keyword", "foreground",
                               dark ? "#6cb6ff" : "#0033cc", NULL);
    gtk_text_buffer_create_tag(buffer, "js-string", "foreground",
                               dark ? "#e6a07a" : "#a31515", NULL);
    gtk_text_buffer_create_tag(buffer, "js-comment", "foreground",
                               dark ? "#8fbc8f" : "#3d7a3d", NULL);
    gtk_text_buffer_create_tag(buffer, "js-number", "foreground",
                               dark ? "#d4c07a" : "#0b6a3c", NULL);
}

static JSGlobalContextRef
syntax_context(void)
{
    static JSGlobalContextRef context = NULL;
    if (context == NULL) {
        context = JSGlobalContextCreate(NULL);
    }
    return context;
}

static char *
syntax_property(JSGlobalContextRef context, JSObjectRef object, const char *name)
{
    JSStringRef key = JSStringCreateWithUTF8CString(name);
    JSValueRef value = JSObjectGetProperty(context, object, key, NULL);
    JSStringRelease(key);
    if (value == NULL || JSValueIsUndefined(context, value) ||
        JSValueIsNull(context, value)) {
        return NULL;
    }
    JSStringRef text = JSValueToStringCopy(context, value, NULL);
    if (text == NULL) return NULL;
    size_t size = JSStringGetMaximumUTF8CStringSize(text);
    char *copy = g_malloc(size);
    JSStringGetUTF8CString(text, copy, size);
    JSStringRelease(text);
    return copy;
}

JavascriptDiagnostic
javascript_syntax_check(const char *text)
{
    JavascriptDiagnostic diagnostic = {0, 0, NULL};
    if (text == NULL || text[0] == '\0') return diagnostic;
    JSGlobalContextRef context = syntax_context();
    JSStringRef script = JSStringCreateWithUTF8CString(text);
    JSValueRef exception = NULL;
    bool valid = JSCheckScriptSyntax(context, script, NULL, 1, &exception);
    JSStringRelease(script);
    if (valid || exception == NULL) return diagnostic;
    JSValueProtect(context, exception);
    if (JSValueIsObject(context, exception)) {
        JSObjectRef object = JSValueToObject(context, exception, NULL);
        char *line_text = syntax_property(context, object, "line");
        if (line_text != NULL) {
            diagnostic.line = (int)g_ascii_strtoll(line_text, NULL, 10);
            g_free(line_text);
        }
        diagnostic.message = syntax_property(context, object, "message");
    }
    if (diagnostic.message == NULL) {
        JSStringRef text_value = JSValueToStringCopy(context, exception, NULL);
        if (text_value != NULL) {
            size_t size = JSStringGetMaximumUTF8CStringSize(text_value);
            diagnostic.message = g_malloc(size);
            JSStringGetUTF8CString(text_value, diagnostic.message, size);
            JSStringRelease(text_value);
        }
    }
    JSValueUnprotect(context, exception);
    if (diagnostic.message == NULL) {
        diagnostic.message = g_strdup("Syntax error");
    }
    return diagnostic;
}

static void
show_syntax_message(GtkTextBuffer *buffer, const JavascriptDiagnostic *diagnostic)
{
    GtkWidget *label = g_object_get_data(G_OBJECT(buffer), "marino-javascript-error");
    if (label == NULL) return;
    if (diagnostic->message == NULL) {
        gtk_label_set_text(GTK_LABEL(label), "");
        gtk_widget_set_visible(label, FALSE);
        return;
    }
    const char *message = diagnostic->message;
    if (g_str_has_prefix(message, "SyntaxError: ")) {
        message += sizeof("SyntaxError: ") - 1;
    }
    char *text;
    if (g_str_has_prefix(message, "Line ")) {
        text = g_strdup(message);
    } else if (diagnostic->line > 0) {
        text = g_strdup_printf("Line %d: %s", diagnostic->line, message);
    } else {
        text = g_strdup(message);
    }
    gtk_label_set_text(GTK_LABEL(label), text);
    g_free(text);
    gtk_widget_set_visible(label, TRUE);
}

static void
apply_error_underline(GtkTextBuffer *buffer, int line)
{
    if (line <= 0) return;
    int index = line - 1;
    if (index >= gtk_text_buffer_get_line_count(buffer)) return;
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_iter_at_line(buffer, &start, index);
    end = start;
    if (!gtk_text_iter_ends_line(&end)) {
        gtk_text_iter_forward_to_line_end(&end);
    }
    if (gtk_text_iter_equal(&start, &end)) return;
    gtk_text_buffer_apply_tag_by_name(buffer, "js-error", &start, &end);
}

void
javascript_highlight_buffer(GtkTextBuffer *buffer)
{
    if (buffer == NULL) return;
    ensure_tags(buffer, scheme_is_dark());
    guint signal_id = g_signal_lookup("changed", GTK_TYPE_TEXT_BUFFER);
    g_signal_handlers_block_matched(
        buffer, G_SIGNAL_MATCH_ID, signal_id, 0, NULL, NULL, NULL);
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_bounds(buffer, &start, &end);
    const char *names[] = {
        "js-comment", "js-string", "js-keyword", "js-number", "js-error"
    };
    for (guint index = 0; index < G_N_ELEMENTS(names); index++) {
        gtk_text_buffer_remove_tag_by_name(buffer, names[index], &start, &end);
    }
    char *text = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
    GArray *tokens = javascript_highlight_tokenize(text);
    for (guint index = 0; index < tokens->len; index++) {
        JavascriptToken *token = &g_array_index(tokens, JavascriptToken, index);
        const char *name = "js-keyword";
        if (token->kind == JAVASCRIPT_TOKEN_COMMENT) name = "js-comment";
        else if (token->kind == JAVASCRIPT_TOKEN_STRING) name = "js-string";
        else if (token->kind == JAVASCRIPT_TOKEN_NUMBER) name = "js-number";
        GtkTextIter token_start;
        GtkTextIter token_end;
        gtk_text_buffer_get_iter_at_offset(buffer, &token_start, token->start);
        gtk_text_buffer_get_iter_at_offset(buffer, &token_end, token->end);
        gtk_text_buffer_apply_tag_by_name(buffer, name, &token_start, &token_end);
    }
    g_array_free(tokens, TRUE);
    JavascriptDiagnostic diagnostic = javascript_syntax_check(text);
    apply_error_underline(buffer, diagnostic.line);
    show_syntax_message(buffer, &diagnostic);
    g_free(diagnostic.message);
    g_free(text);
    g_signal_handlers_unblock_matched(
        buffer, G_SIGNAL_MATCH_ID, signal_id, 0, NULL, NULL, NULL);
}

/* Indent rules match the web, Windows, and Android editors. */

typedef struct {
    gunichar *chars;
    int length;
} JsText;

typedef struct {
    gboolean handled;
    int start;
    int end;
    int caret;
    char *insert;
} JsIndentEdit;

typedef struct {
    int start;
    int end;
    gunichar last;
    gunichar first;
} JsLineInfo;

static JsIndentEdit
js_indent_none(void)
{
    JsIndentEdit edit;
    edit.handled = FALSE;
    edit.start = 0;
    edit.end = 0;
    edit.caret = 0;
    edit.insert = NULL;
    return edit;
}

static JsIndentEdit
js_indent_edit(int start, int end, int caret, const char *insert)
{
    JsIndentEdit edit;
    edit.handled = TRUE;
    edit.start = start;
    edit.end = end;
    edit.caret = caret;
    edit.insert = g_strdup(insert != NULL ? insert : "");
    return edit;
}

static void
js_text_free(JsText text)
{
    g_free(text.chars);
}

static JsText
js_text_new(const char *text)
{
    JsText result;
    const char *cursor = text != NULL ? text : "";
    result.length = (int) g_utf8_strlen(cursor, -1);
    result.chars = g_new(gunichar, (guint) result.length + 1);
    for (int index = 0; index < result.length; index++) {
        result.chars[index] = g_utf8_get_char(cursor);
        cursor = g_utf8_next_char(cursor);
    }
    result.chars[result.length] = 0;
    return result;
}

static char *
js_text_slice(const JsText *text, int start, int end)
{
    GString *out = g_string_new("");
    if (start < 0) start = 0;
    if (end > text->length) end = text->length;
    for (int index = start; index < end; index++) {
        if (text->chars[index] == '\r') continue;
        g_string_append_unichar(out, text->chars[index]);
    }
    return g_string_free(out, FALSE);
}

static char *
js_text_slice_raw(const JsText *text, int start, int end)
{
    GString *out = g_string_new("");
    if (start < 0) start = 0;
    if (end > text->length) end = text->length;
    for (int index = start; index < end; index++) {
        g_string_append_unichar(out, text->chars[index]);
    }
    return g_string_free(out, FALSE);
}

static int
js_gcd(int left, int right)
{
    int a = left;
    int b = right;
    while (b != 0) {
        int next = a % b;
        a = b;
        b = next;
    }
    return a < 0 ? -a : a;
}

static gboolean js_indent_ready = FALSE;
static gboolean js_indent_tabs = FALSE;
static int js_indent_spaces = 2;

void
javascript_indent_configure(gboolean use_tabs, int spaces)
{
    if (spaces < 1) spaces = 1;
    if (spaces > 8) spaces = 8;
    js_indent_ready = TRUE;
    js_indent_tabs = use_tabs;
    js_indent_spaces = spaces;
}

static char *
js_indent_unit(const JsText *text)
{
    int tabs = 0;
    if (js_indent_ready) {
        if (js_indent_tabs) return g_strdup("\t");
        return g_strnfill((gsize) js_indent_spaces, ' ');
    }
    GArray *spaces = g_array_new(FALSE, FALSE, sizeof(int));
    int index = 0;
    while (index <= text->length) {
        int line = index;
        while (index < text->length && text->chars[index] != '\n') index++;
        int end = index;
        if (end > line && text->chars[end - 1] == '\r') end--;
        if (end > line) {
            if (text->chars[line] == '\t') {
                int count = 0;
                while (line + count < end && text->chars[line + count] == '\t') count++;
                if (line + count < end && text->chars[line + count] != ' ') tabs++;
            } else if (text->chars[line] == ' ') {
                int count = 0;
                while (line + count < end && text->chars[line + count] == ' ') count++;
                if (count > 0 && line + count < end &&
                    text->chars[line + count] != '\t') {
                    g_array_append_val(spaces, count);
                }
            }
        }
        index++;
    }
    char *unit;
    if (tabs > (int) spaces->len || spaces->len == 0) {
        unit = tabs > (int) spaces->len ? g_strdup("\t") : g_strdup("  ");
    } else {
        int width = g_array_index(spaces, int, 0);
        for (guint space_index = 1; space_index < spaces->len; space_index++) {
            width = js_gcd(width, g_array_index(spaces, int, space_index));
        }
        if (width < 2) {
            unit = g_strdup("  ");
        } else {
            unit = g_strnfill((gsize) width, ' ');
        }
    }
    g_array_free(spaces, TRUE);
    return unit;
}

static int
js_line_start(const JsText *text, int index)
{
    int cursor = index;
    if (cursor > text->length) cursor = text->length;
    while (cursor > 0 && text->chars[cursor - 1] != '\n') cursor--;
    return cursor;
}

static int
js_line_end(const JsText *text, int index)
{
    int cursor = index;
    if (cursor < 0) cursor = 0;
    while (cursor < text->length && text->chars[cursor] != '\n') cursor++;
    return cursor;
}

static gboolean
js_is_indent(gunichar character)
{
    return character == ' ' || character == '\t';
}

static char *
js_leading(const JsText *text, int start, int limit)
{
    int cursor = start;
    while (cursor < limit && js_is_indent(text->chars[cursor])) cursor++;
    return js_text_slice(text, start, cursor);
}

static gboolean
js_opens_block(gunichar character)
{
    return character == '{' || character == '(' || character == '[';
}

static gboolean
js_closes_block(gunichar open, gunichar close)
{
    return (open == '{' && close == '}') ||
           (open == '(' && close == ')') ||
           (open == '[' && close == ']');
}

static JsLineInfo
js_analyze_line(const JsText *text, int cursor)
{
    JsLineInfo info;
    info.start = js_line_start(text, cursor);
    info.end = js_line_end(text, cursor);
    info.last = 0;
    info.first = 0;
    gboolean in_block = FALSE;
    gunichar quote = 0;
    for (int index = 0; index < info.end;) {
        gunichar character = text->chars[index];
        gunichar next = index + 1 < text->length ? text->chars[index + 1] : 0;
        if (in_block) {
            if (character == '*' && next == '/') {
                in_block = FALSE;
                index += 2;
                continue;
            }
            index++;
            continue;
        }
        if (quote != 0) {
            if (character == '\\') {
                index += 2;
                continue;
            }
            if (character == '\n' && quote != '`') {
                quote = 0;
                index++;
                continue;
            }
            if (character == quote) {
                quote = 0;
                index++;
                continue;
            }
            index++;
            continue;
        }
        if (character == '/' && next == '*') {
            in_block = TRUE;
            index += 2;
            continue;
        }
        if (character == '/' && next == '/') {
            if (index >= info.start) break;
            while (index < info.end && text->chars[index] != '\n') index++;
            continue;
        }
        if (character == '"' || character == '\'' || character == '`') {
            quote = character;
            index++;
            continue;
        }
        if (index >= cursor) {
            if (info.first == 0 && character != ' ' && character != '\t' &&
                character != '\r') {
                info.first = character;
            }
            index++;
            continue;
        }
        if (index >= info.start && character != ' ' && character != '\t' &&
            character != '\r') {
            info.last = character;
        }
        index++;
    }
    return info;
}

static char *
js_one_less(const char *indent, const char *unit)
{
    gsize indent_length = strlen(indent);
    gsize unit_length = strlen(unit);
    if (unit_length > 0 && indent_length >= unit_length &&
        memcmp(indent + indent_length - unit_length, unit, unit_length) == 0) {
        return g_strndup(indent, indent_length - unit_length);
    }
    char piece = unit_length > 0 && unit[0] == '\t' ? '\t' : ' ';
    int limit = unit_length > 0 && unit[0] == '\t' ? 1 : (int) unit_length;
    int removed = 0;
    gsize length = indent_length;
    while (removed < limit && length > 0 && indent[length - 1] == piece) {
        length--;
        removed++;
    }
    return g_strndup(indent, length);
}

static gboolean
js_ends_with(const char *text, const char *suffix)
{
    gsize text_length = strlen(text);
    gsize suffix_length = strlen(suffix);
    return suffix_length > 0 && text_length >= suffix_length &&
           memcmp(text + text_length - suffix_length, suffix, suffix_length) == 0;
}

static gboolean
js_all_indent(const char *text, gboolean allow_cr)
{
    for (const char *cursor = text; *cursor != '\0'; cursor++) {
        if (*cursor == ' ' || *cursor == '\t') continue;
        if (allow_cr && *cursor == '\r') continue;
        return FALSE;
    }
    return TRUE;
}

static char *
js_indent_one_line(const char *line, const char *unit, gboolean shift)
{
    gsize length = strlen(line);
    gboolean carriage = length > 0 && line[length - 1] == '\r';
    gsize raw_length = carriage ? length - 1 : length;
    gsize width = 0;
    while (width < raw_length && (line[width] == ' ' || line[width] == '\t')) width++;
    char *leading = g_strndup(line, width);
    char *result;
    if (!shift) {
        result = g_strconcat(unit, line, NULL);
    } else {
        char *next = js_one_less(leading, unit);
        char *rest = g_strndup(line + width, raw_length - width);
        result = g_strconcat(next, rest, carriage ? "\r" : "", NULL);
        g_free(next);
        g_free(rest);
    }
    g_free(leading);
    return result;
}

static JsIndentEdit
js_indent_enter(const char *utf8, int sel_start, int sel_end)
{
    JsText text = js_text_new(utf8);
    int from = MIN(sel_start, sel_end);
    int to = MAX(sel_start, sel_end);
    if (from < 0) from = 0;
    if (to > text.length) to = text.length;
    if (from > text.length) from = text.length;
    JsText base;
    base.length = from + (text.length - to);
    base.chars = g_new(gunichar, (guint) base.length + 1);
    memcpy(base.chars, text.chars, (gsize) from * sizeof(gunichar));
    memcpy(base.chars + from, text.chars + to,
           (gsize) (text.length - to) * sizeof(gunichar));
    base.chars[base.length] = 0;
    JsLineInfo info = js_analyze_line(&base, from);
    char *full = js_leading(&base, info.start, info.end);
    int indent_end = info.start + (int) g_utf8_strlen(full, -1);
    int replace_end = to;
    /* A caret inside the indent replaces through the end of that indent, so the
       spaces after the caret are not copied onto the new line. */
    if (from == to && from < indent_end) replace_end = indent_end;
    char *indent = g_strdup(full);
    char *unit = js_indent_unit(&base);
    char *extra = js_opens_block(info.last) ? g_strdup(unit) : g_strdup("");
    char *insert;
    int caret;
    if (js_closes_block(info.last, info.first)) {
        insert = g_strconcat("\n", indent, extra, "\n", indent, NULL);
        caret = from + 1 + (int) g_utf8_strlen(indent, -1) +
                (int) g_utf8_strlen(extra, -1);
    } else {
        insert = g_strconcat("\n", indent, extra, NULL);
        caret = from + (int) g_utf8_strlen(insert, -1);
    }
    JsIndentEdit edit = js_indent_edit(from, replace_end, caret, insert);
    g_free(insert);
    g_free(extra);
    g_free(unit);
    g_free(indent);
    g_free(full);
    js_text_free(base);
    js_text_free(text);
    return edit;
}

static JsIndentEdit
js_indent_close(const char *utf8, int sel_start, int sel_end, gunichar character)
{
    if (sel_start != sel_end) return js_indent_none();
    if (character != '}' && character != ']' && character != ')') {
        return js_indent_none();
    }
    JsText text = js_text_new(utf8);
    if (sel_start < 0 || sel_start > text.length) {
        js_text_free(text);
        return js_indent_none();
    }
    int start = js_line_start(&text, sel_start);
    char *before = js_text_slice(&text, start, sel_start);
    JsIndentEdit edit = js_indent_none();
    if (before[0] != '\0' && js_all_indent(before, FALSE)) {
        char *unit = js_indent_unit(&text);
        char *indent = js_one_less(before, unit);
        if (strcmp(indent, before) != 0) {
            char piece[8];
            piece[g_unichar_to_utf8(character, piece)] = '\0';
            char *insert = g_strconcat(indent, piece, NULL);
            edit = js_indent_edit(start, sel_start, start + (int) g_utf8_strlen(indent, -1) + 1,
                                  insert);
            g_free(insert);
        }
        g_free(indent);
        g_free(unit);
    }
    g_free(before);
    js_text_free(text);
    return edit;
}

static JsIndentEdit
js_indent_backspace(const char *utf8, int sel_start, int sel_end)
{
    if (sel_start != sel_end || sel_start <= 0) return js_indent_none();
    JsText text = js_text_new(utf8);
    if (sel_start > text.length) {
        js_text_free(text);
        return js_indent_none();
    }
    int start = js_line_start(&text, sel_start);
    char *before = js_text_slice_raw(&text, start, sel_start);
    char *clean = js_text_slice(&text, start, sel_start);
    JsIndentEdit edit = js_indent_none();
    if (js_all_indent(before, TRUE)) {
        char *unit = js_indent_unit(&text);
        if (js_ends_with(clean, unit)) {
            int unit_chars = (int) g_utf8_strlen(unit, -1);
            edit = js_indent_edit(sel_start - unit_chars, sel_start,
                                  sel_start - unit_chars, "");
        }
        g_free(unit);
    }
    g_free(clean);
    g_free(before);
    js_text_free(text);
    return edit;
}

static int
js_map_caret(int block_start, GPtrArray *parts, GPtrArray *next_parts,
             int position, gboolean shift)
{
    int old_index = block_start;
    int new_index = 0;
    for (guint index = 0; index < parts->len; index++) {
        const char *line = g_ptr_array_index(parts, index);
        const char *next = g_ptr_array_index(next_parts, index);
        int line_chars = (int) g_utf8_strlen(line, -1);
        int next_chars = (int) g_utf8_strlen(next, -1);
        int line_end = old_index + line_chars;
        if (position <= line_end) {
            int column = position - old_index;
            if (!shift) {
                return block_start + new_index + column + (next_chars - line_chars);
            }
            int removed = line_chars - next_chars;
            return block_start + new_index + MAX(0, column - removed);
        }
        old_index = line_end + 1;
        new_index += next_chars + 1;
    }
    return block_start + new_index;
}

static JsIndentEdit
js_indent_tab(const char *utf8, int sel_start, int sel_end, gboolean shift)
{
    JsText text = js_text_new(utf8);
    int from = MIN(sel_start, sel_end);
    int to = MAX(sel_start, sel_end);
    if (from < 0) from = 0;
    if (to > text.length) to = text.length;
    if (from > to) from = to;
    char *unit = js_indent_unit(&text);
    JsIndentEdit edit;
    if (from == to) {
        if (!shift) {
            edit = js_indent_edit(from, to, from + (int) g_utf8_strlen(unit, -1), unit);
        } else {
            int start = js_line_start(&text, from);
            int end = js_line_end(&text, from);
            char *line = js_text_slice_raw(&text, start, end);
            char *next = js_indent_one_line(line, unit, TRUE);
            if (strcmp(next, line) == 0) {
                edit = js_indent_edit(from, from, from, "");
            } else {
                int removed = (int) g_utf8_strlen(line, -1) - (int) g_utf8_strlen(next, -1);
                edit = js_indent_edit(start, end, MAX(start, from - removed), next);
            }
            g_free(next);
            g_free(line);
        }
    } else {
        int block_start = js_line_start(&text, from);
        int block_end = js_line_end(&text, to);
        if (to > from && to == js_line_start(&text, to)) block_end = to - 1;
        if (block_end < block_start) {
            edit = js_indent_edit(from, from, from, "");
        } else {
            GPtrArray *parts = g_ptr_array_new_with_free_func(g_free);
            GPtrArray *next_parts = g_ptr_array_new_with_free_func(g_free);
            int cursor = block_start;
            while (cursor <= block_end) {
                int line_end = cursor;
                while (line_end < block_end && text.chars[line_end] != '\n') line_end++;
                g_ptr_array_add(parts, js_text_slice_raw(&text, cursor, line_end));
                if (line_end >= block_end) break;
                cursor = line_end + 1;
            }
            GString *insert = g_string_new("");
            for (guint index = 0; index < parts->len; index++) {
                char *next = js_indent_one_line(g_ptr_array_index(parts, index), unit, shift);
                g_ptr_array_add(next_parts, next);
                if (index > 0) g_string_append_c(insert, '\n');
                g_string_append(insert, next);
            }
            int caret = js_map_caret(block_start, parts, next_parts, to, shift);
            edit = js_indent_edit(block_start, block_end, caret, insert->str);
            g_string_free(insert, TRUE);
            g_ptr_array_free(next_parts, TRUE);
            g_ptr_array_free(parts, TRUE);
        }
    }
    g_free(unit);
    js_text_free(text);
    return edit;
}

static void
js_apply_indent(GtkTextView *view, JsIndentEdit edit)
{
    GtkTextBuffer *buffer = gtk_text_view_get_buffer(view);
    GtkTextIter start;
    GtkTextIter end;
    const char *insert = edit.insert != NULL ? edit.insert : "";
    gtk_text_buffer_get_iter_at_offset(buffer, &start, edit.start);
    gtk_text_buffer_get_iter_at_offset(buffer, &end, edit.end);
    char *current = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
    gboolean same = g_strcmp0(current, insert) == 0;
    g_free(current);
    if (!same) {
        gtk_text_buffer_begin_user_action(buffer);
        gtk_text_buffer_get_iter_at_offset(buffer, &start, edit.start);
        gtk_text_buffer_get_iter_at_offset(buffer, &end, edit.end);
        if (!gtk_text_iter_equal(&start, &end)) {
            gtk_text_buffer_delete(buffer, &start, &end);
        }
        if (insert[0] != '\0') {
            gtk_text_buffer_get_iter_at_offset(buffer, &start, edit.start);
            gtk_text_buffer_insert(buffer, &start, insert, -1);
        }
        gtk_text_buffer_get_iter_at_offset(buffer, &start, edit.caret);
        gtk_text_buffer_place_cursor(buffer, &start);
        gtk_text_buffer_end_user_action(buffer);
    } else {
        gtk_text_buffer_get_iter_at_offset(buffer, &start, edit.caret);
        gtk_text_buffer_place_cursor(buffer, &start);
    }
    gtk_text_view_scroll_mark_onscreen(view, gtk_text_buffer_get_insert(buffer));
    g_free(edit.insert);
}

static gboolean
on_javascript_indent_key(GtkEventControllerKey *controller,
                         guint keyval,
                         guint keycode,
                         GdkModifierType state,
                         gpointer user_data)
{
    GtkTextView *view = user_data;
    GtkTextBuffer *buffer;
    GtkTextIter insert;
    GtkTextIter bound;
    GtkTextIter start_iter;
    GtkTextIter end_iter;
    int sel_start;
    int sel_end;
    char *text;
    JsIndentEdit edit;
    (void) controller;
    (void) keycode;
    if (view == NULL || !gtk_text_view_get_editable(view)) return FALSE;
    if ((state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK | GDK_META_MASK)) != 0) {
        return FALSE;
    }
    buffer = gtk_text_view_get_buffer(view);
    if (!gtk_text_buffer_get_selection_bounds(buffer, &insert, &bound)) {
        gtk_text_buffer_get_iter_at_mark(
            buffer, &insert, gtk_text_buffer_get_insert(buffer));
        bound = insert;
    }
    sel_start = gtk_text_iter_get_offset(&insert);
    sel_end = gtk_text_iter_get_offset(&bound);
    gtk_text_buffer_get_bounds(buffer, &start_iter, &end_iter);
    text = gtk_text_buffer_get_text(buffer, &start_iter, &end_iter, FALSE);
    edit = js_indent_none();
    if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter) {
        edit = js_indent_enter(text, sel_start, sel_end);
    } else if (keyval == GDK_KEY_Tab || keyval == GDK_KEY_ISO_Left_Tab) {
        gboolean shift = (state & GDK_SHIFT_MASK) != 0 || keyval == GDK_KEY_ISO_Left_Tab;
        edit = js_indent_tab(text, sel_start, sel_end, shift);
    } else if (keyval == GDK_KEY_BackSpace) {
        edit = js_indent_backspace(text, sel_start, sel_end);
    } else if (keyval == GDK_KEY_braceright || keyval == GDK_KEY_bracketright ||
               keyval == GDK_KEY_parenright) {
        edit = js_indent_close(text, sel_start, sel_end, gdk_keyval_to_unicode(keyval));
    }
    g_free(text);
    if (!edit.handled) {
        g_free(edit.insert);
        return FALSE;
    }
    js_apply_indent(view, edit);
    return TRUE;
}

void
javascript_indent_attach(GtkTextView *view)
{
    GtkEventController *controller;
    if (view == NULL) return;
    controller = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(controller, GTK_PHASE_CAPTURE);
    g_signal_connect(controller, "key-pressed",
                     G_CALLBACK(on_javascript_indent_key), view);
    gtk_widget_add_controller(GTK_WIDGET(view), controller);
}
