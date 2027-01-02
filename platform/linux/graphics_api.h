#ifndef MARINO_GRAPHICS_API_H
#define MARINO_GRAPHICS_API_H

#include <JavaScriptCore/JavaScript.h>

void graphics_api_install(JSContextRef context, JSObjectRef api);
/* Play realm: a stage bound to the editor view in a second script context.
 * It swaps the view handlers and restores the editor handlers on dispose. */
JSObjectRef graphics_api_create_play_stage(JSContextRef context, const char *view_id);
void graphics_api_dispose_play_stage(JSObjectRef stage);
void graphics_api_install_play(JSContextRef context, JSObjectRef api, JSObjectRef stage);
struct _GraphicsView *graphics_api_play_stage_view(JSObjectRef stage);

#endif
