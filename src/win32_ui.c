/* Win32-only extras: the title bar's filter menu, with a mark on the filter in use. Isolated so
 * windows.h never collides with xsystem4 Rectangle / ERROR / VK_* macros. */

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <wchar.h>
#include <SDL.h>
#include <SDL_syswm.h>

#include "xsystem4.h"
#include "win32_ui.h"

#define RQ_FILTER_MENU_BASE 0xE100
#define RQ_FILTER_COUNT 6
#define RQ_SHARP_3D_MENU 0xE110  /* + 0 nothing, 1 the 3D, 2 everything at the window's size */

/* A laptop with two GPUs runs a program on its faster one when the program asks (NVIDIA Optimus,
 * AMD switchable graphics); without these, such a laptop may draw the game on its slower GPU. */
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;

/* The window's system menu once the filters are in it. */
static HMENU filter_menu;

/* Windows sends WM_INITMENU, which SDL's hook never sees (it gets posted messages only), so the
 * mark moves when the filter changes, wherever it is changed: here, Config or the game's Window tab. */
void win32_ui_mark_scaling(int type)
{
	if (!filter_menu || type < 0 || type >= RQ_FILTER_COUNT)
		return;
	CheckMenuRadioItem(filter_menu, RQ_FILTER_MENU_BASE, RQ_FILTER_MENU_BASE + RQ_FILTER_COUNT - 1,
			   RQ_FILTER_MENU_BASE + type, MF_BYCOMMAND);
}

void win32_ui_mark_sharp_3d(int mode)
{
	if (filter_menu && mode >= 0 && mode <= 2)
		CheckMenuRadioItem(filter_menu, RQ_SHARP_3D_MENU, RQ_SHARP_3D_MENU + 2, RQ_SHARP_3D_MENU + mode,
				   MF_BYCOMMAND);
}

static void SDLCALL win_msg_hook(void *userdata, void *hWnd, unsigned int message,
				 Uint64 wParam, Sint64 lParam)
{
	(void)userdata;
	(void)hWnd;
	(void)lParam;
	if (message != WM_SYSCOMMAND)
		return;
	unsigned cmd = (unsigned)wParam;
	if (cmd >= RQ_FILTER_MENU_BASE && cmd < RQ_FILTER_MENU_BASE + RQ_FILTER_COUNT)
		rq_set_scaling((int)(cmd - RQ_FILTER_MENU_BASE));
	else if (cmd >= RQ_SHARP_3D_MENU && cmd <= RQ_SHARP_3D_MENU + 2)
		rq_set_sharp_3d((int)(cmd - RQ_SHARP_3D_MENU));
}

void win32_ui_init(SDL_Window *window)
{
	if (!window)
		return;
	SDL_SysWMinfo info;
	SDL_VERSION(&info.version);
	if (SDL_GetWindowWMInfo(window, &info)) {
		HMENU sys = GetSystemMenu(info.info.win.window, FALSE);
		if (sys) {
			AppendMenuW(sys, MF_SEPARATOR, 0, NULL);
			AppendMenuW(sys, MF_STRING, RQ_FILTER_MENU_BASE + 0,
				    L"Filter: Standard (bilinear)");
			AppendMenuW(sys, MF_STRING, RQ_FILTER_MENU_BASE + 1,
				    L"Filter: Bicubic");
			AppendMenuW(sys, MF_STRING, RQ_FILTER_MENU_BASE + 2,
				    L"Filter: Nearest (pixel)");
			AppendMenuW(sys, MF_STRING, RQ_FILTER_MENU_BASE + 3,
				    L"Filter: Lanczos");
			AppendMenuW(sys, MF_STRING, RQ_FILTER_MENU_BASE + 4,
				    L"Filter: xBRZ");
			AppendMenuW(sys, MF_STRING, RQ_FILTER_MENU_BASE + 5,
				    L"Filter: FSR 1 (AMD)");
			AppendMenuW(sys, MF_SEPARATOR, 0, NULL);
			AppendMenuW(sys, MF_STRING, RQ_SHARP_3D_MENU + 0,
				    L"Drawn at the window's size: nothing");
			AppendMenuW(sys, MF_STRING, RQ_SHARP_3D_MENU + 1,
				    L"Drawn at the window's size: 3D only");
			AppendMenuW(sys, MF_STRING, RQ_SHARP_3D_MENU + 2,
				    L"Drawn at the window's size: everything");
			filter_menu = sys;
			win32_ui_mark_scaling(rq_get_scaling());
			win32_ui_mark_sharp_3d(rq_get_sharp_3d());
		}
	}
	SDL_SetWindowsMessageHook(win_msg_hook, NULL);
}

void win32_ui_monitor_adapter(SDL_Window *window, char *out, int n, int *main)
{
	SDL_SysWMinfo info;
	MONITORINFOEXW mi;
	HMONITOR mon;
	if (main)
		*main = 0;
	if (!out || n <= 0)
		return;
	out[0] = '\0';
	if (window) {
		SDL_VERSION(&info.version);
		if (!SDL_GetWindowWMInfo(window, &info))
			return;
		mon = MonitorFromWindow(info.info.win.window, MONITOR_DEFAULTTONEAREST);
	} else {
		mon = MonitorFromPoint((POINT){ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
	}
	memset(&mi, 0, sizeof mi);
	mi.cbSize = sizeof mi;
	if (!mon || !GetMonitorInfoW(mon, (MONITORINFO *)&mi))
		return;
	if (main)
		*main = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
	for (DWORD i = 0; i < 64; i++) {
		DISPLAY_DEVICEW dd;
		memset(&dd, 0, sizeof dd);
		dd.cb = sizeof dd;
		if (!EnumDisplayDevicesW(NULL, i, &dd, 0))
			break;
		if (!wcscmp(dd.DeviceName, mi.szDevice)) {
			if (!WideCharToMultiByte(CP_UTF8, 0, dd.DeviceString, -1, out, n, NULL, NULL))
				out[0] = '\0';
			return;
		}
	}
}

void rq_focus_sdl_window(SDL_Window *window)
{
	HWND hwnd, fg;
	DWORD fg_tid, our_tid;
	SDL_SysWMinfo info;
	if (!window)
		return;
	SDL_RaiseWindow(window);
	SDL_VERSION(&info.version);
	if (!SDL_GetWindowWMInfo(window, &info))
		return;
	hwnd = info.info.win.window;
	if (!hwnd)
		return;
	fg = GetForegroundWindow();
	fg_tid = GetWindowThreadProcessId(fg, NULL);
	our_tid = GetCurrentThreadId();
	if (fg_tid && fg_tid != our_tid)
		AttachThreadInput(our_tid, fg_tid, TRUE);
	BringWindowToTop(hwnd);
	SetForegroundWindow(hwnd);
	SetFocus(hwnd);
	if (fg_tid && fg_tid != our_tid)
		AttachThreadInput(our_tid, fg_tid, FALSE);
}

#else

#include <SDL.h>

void win32_ui_init(SDL_Window *window)
{
	(void)window;
}

void win32_ui_mark_scaling(int type)
{
	(void)type;
}

void win32_ui_mark_sharp_3d(int mode)
{
	(void)mode;
}

void win32_ui_monitor_adapter(SDL_Window *window, char *out, int n, int *main)
{
	(void)window;
	if (main)
		*main = 0;
	if (out && n > 0)
		out[0] = '\0';
}

void rq_focus_sdl_window(SDL_Window *window)
{
	if (window)
		SDL_RaiseWindow(window);
}

#endif
