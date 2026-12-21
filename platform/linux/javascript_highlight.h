#ifndef MARINO_JAVASCRIPT_HIGHLIGHT_H
#define MARINO_JAVASCRIPT_HIGHLIGHT_H

#include <gtk/gtk.h>

typedef enum {
    JAVASCRIPT_TOKEN_COMMENT = 1,
    JAVASCRIPT_TOKEN_STRING = 2,
    JAVASCRIPT_TOKEN_KEYWORD = 3,
    JAVASCRIPT_TOKEN_NUMBER = 4
} JavascriptTokenKind;

typedef struct {
    int start;
    int end;
    JavascriptTokenKind kind;
} JavascriptToken;

typedef struct {
    int line;
    int column;
    char *message;
} JavascriptDiagnostic;

/* Offsets are Unicode characters. Token rules match the other hosts. */
GArray *javascript_highlight_tokenize(const char *text);
/* line and column are 1-based. column is 0 when the engine does not report one.
   message is NULL when the script is valid, otherwise owned by the caller. */
JavascriptDiagnostic javascript_syntax_check(const char *text);
void javascript_highlight_buffer(GtkTextBuffer *buffer);
/* "javascript" colors tokens and reports a syntax error. "text" clears both.
   A buffer with no language set keeps the JavaScript behavior. */
void javascript_highlight_set_language(GtkTextBuffer *buffer, const char *language);
/* Enter, Tab, Shift+Tab, Backspace, and closing brackets. Rules match the other hosts. */
void javascript_indent_attach(GtkTextView *view);
/* Line numbers and space/tab marks. text_view must already be scroll's child.
   The text view stays that child so its visible rect remains the viewport.
   Returns the overlay that now parents scroll. */
GtkWidget *javascript_editor_chrome(GtkWidget *text_view, GtkWidget *scroll);
/* When set, auto-indent uses this unit instead of detecting one from the text. */
void javascript_indent_configure(gboolean use_tabs, int spaces);

#endif
