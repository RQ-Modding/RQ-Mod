/* Copyright (C) 2019 Nunuhara Cabbage <nunuhara@haniwa.technology>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <http://gnu.org/licenses/>.
 */

#include "hll.h"
#include "input.h"
#include "sact.h"

bool IbisInputEngine_Mouse_MovePosImmediately(int x, int y)
{
	mouse_set_pos(x, y);
	return true;
}

bool IbisInputEngine_Mouse_HideCursorByGame(bool hide)
{
	return mouse_show_cursor(!hide);
}

//bool Mouse_IsHideCursorByGame(void);
//void Mouse_HideByStepMessage(void);
HLL_QUIET_UNIMPLEMENTED(, void, IbisInputEngine, Mouse_HideByStepMessage);

/* RQ MOD 2.84.0: the pad (pad.c). Rance Quest asks Joystick_IsKeyDown for AliceSoft's pad codes
 * (1 to 4 the directions, 5 to 12 the buttons) in its library's message parts, always device 0,
 * and clears the capture after each update; it never calls GetNumofDevice or GetAxis. */
static void IbisInputEngine_Joystick_ClearCaptureFlag(void)
{
	pad_clear_capture();
}

static int IbisInputEngine_Joystick_GetNumofDevice(void)
{
	return pad_device_count();
}

bool IbisInputEngine_Joystick_IsKeyDown(int DeviceNumber, int JoystickCode)
{
	return DeviceNumber == 0 && pad_code_down(JoystickCode);
}

/* SDL's axes: 0 and 1 the left stick, 2 and 3 the right one (-1 to 1, y down), 4 and 5 the
 * triggers (0 to 1). */
static float IbisInputEngine_Joystick_GetAxis(int DeviceNumber, int AxisType)
{
	return DeviceNumber == 0 ? pad_axis(AxisType) : 0.0f;
}

HLL_LIBRARY(IbisInputEngine,
	    HLL_EXPORT(Mouse_GetPos, sact_Mouse_GetPos),
	    HLL_EXPORT(Mouse_MovePosImmediately, IbisInputEngine_Mouse_MovePosImmediately),
	    HLL_EXPORT(Mouse_HideCursorByGame, IbisInputEngine_Mouse_HideCursorByGame),
	    HLL_TODO_EXPORT(Mouse_IsHideCursorByGame, IbisInputEngine_Mouse_IsHideCursorByGame),
	    HLL_EXPORT(Mouse_HideByStepMessage, IbisInputEngine_Mouse_HideByStepMessage),
	    HLL_EXPORT(MouseWheel_ClearCount, mouse_clear_wheel),
	    HLL_EXPORT(MouseWheel_GetCount, mouse_get_wheel),
	    HLL_EXPORT(Key_IsDown, sact_Key_IsDown),
	    HLL_EXPORT(Joystick_ClearCaptureFlag, IbisInputEngine_Joystick_ClearCaptureFlag),
	    HLL_EXPORT(Joystick_GetNumofDevice, IbisInputEngine_Joystick_GetNumofDevice),
	    HLL_EXPORT(Joystick_IsKeyDown, IbisInputEngine_Joystick_IsKeyDown),
	    HLL_EXPORT(Joystick_GetAxis, IbisInputEngine_Joystick_GetAxis));
