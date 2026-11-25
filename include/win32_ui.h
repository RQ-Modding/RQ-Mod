#ifndef RQ_WIN32_UI_H
#define RQ_WIN32_UI_H

struct SDL_Window;

void win32_ui_init(struct SDL_Window *window);
/* The title bar's menu marks this filter (0 to 4, as gfx_scaling_name) as the one in use. */
void win32_ui_mark_scaling(int type);
void win32_ui_mark_sharp_3d(int mode);
/* The name of the GPU that drives the monitor the window is on (with window NULL, Windows' main
 * display), as Windows lists the display adapter, in UTF-8; "" when it cannot tell. *main, when
 * given, says whether that monitor is the main display. */
void win32_ui_monitor_adapter(struct SDL_Window *window, char *out, int n, int *main);

#endif
