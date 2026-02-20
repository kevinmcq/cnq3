/*
===========================================================================
Copyright (C) 2025-2026 Gian 'myT' Schellenbaum

This file is part of Challenge Quake 3 (CNQ3).

Challenge Quake 3 is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Challenge Quake 3 is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Challenge Quake 3. If not, see <https://www.gnu.org/licenses/>.
===========================================================================
*/
// raw mouse and keyboard input sampling
// RIT: Raw Input Thread

#include "../client/client.h"
#include "win_local.h"


static void RIT_PushRawEvent( uint64_t* writeIndex, int timestamp, int event, int arg1, int arg2 )
{
	WIN_PushInputEvent(&g_wv.rawInputBuffer, writeIndex, timestamp, event, arg1, arg2);
}


static void RIT_ProcessRawInputMouseMessage( uint64_t* writeIndex, const RAWMOUSE* mouse, int timestamp )
{
	if (mouse->usFlags != MOUSE_MOVE_RELATIVE) {
		return;
	}

	static const int buttonDownFlags[5] = {
		RI_MOUSE_BUTTON_1_DOWN,
		RI_MOUSE_BUTTON_2_DOWN,
		RI_MOUSE_BUTTON_3_DOWN,
		RI_MOUSE_BUTTON_4_DOWN,
		RI_MOUSE_BUTTON_5_DOWN
	};
	static const int buttonUpFlags[5] = {
		RI_MOUSE_BUTTON_1_UP,
		RI_MOUSE_BUTTON_2_UP,
		RI_MOUSE_BUTTON_3_UP,
		RI_MOUSE_BUTTON_4_UP,
		RI_MOUSE_BUTTON_5_UP
	};

	const int dx = (int)mouse->lLastX;
	const int dy = (int)mouse->lLastY;
	if (dx != 0 || dy != 0) {
		RIT_PushRawEvent(writeIndex, timestamp, SE_MOUSE, dx, dy);
		g_wv.mouseMoves++;
	}

	// no button or wheel transitions
	if (mouse->usButtonFlags == 0) {
		return;
	}

	if ((mouse->usButtonFlags & RI_MOUSE_WHEEL) != 0) {
		int delta = (int)(SHORT)mouse->usButtonData;
		if (delta > 0) {
			while (delta >= WHEEL_DELTA) {
				RIT_PushRawEvent(writeIndex, timestamp, SE_KEY, K_MWHEELUP, qtrue);
				RIT_PushRawEvent(writeIndex, timestamp, SE_KEY, K_MWHEELUP, qfalse);
				delta -= WHEEL_DELTA;
			}
		} else {
			while (delta <= -WHEEL_DELTA) {
				RIT_PushRawEvent(writeIndex, timestamp, SE_KEY, K_MWHEELDOWN, qtrue);
				RIT_PushRawEvent(writeIndex, timestamp, SE_KEY, K_MWHEELDOWN, qfalse);
				delta += WHEEL_DELTA;
			}
		}
	}

	for (int i = 0; i < 5; ++i) {
		if (mouse->usButtonFlags & buttonDownFlags[i]) {
			RIT_PushRawEvent(writeIndex, timestamp, SE_KEY, K_MOUSE1 + i, qtrue);
		}

		if (mouse->usButtonFlags & buttonUpFlags[i]) {
			RIT_PushRawEvent(writeIndex, timestamp, SE_KEY, K_MOUSE1 + i, qfalse);
		}
	}
}


static void RIT_ProcessRawInputKeyboardMessage( ULONG64* writeIndex, const RAWKEYBOARD* kb, int timestamp )
{
	// "KEYBOARD_OVERRUN_MAKE_CODE is a special MakeCode value sent when an invalid or unrecognizable
	// combination of keys is pressed or the number of keys pressed exceeds the limit for this keyboard."
	if (kb->MakeCode == KEYBOARD_OVERRUN_MAKE_CODE || kb->VKey >= UCHAR_MAX) {
		return;
	}

	// GetAsyncKeyState cost: ~10 us
	const qbool keyDown = (kb->Flags & RI_KEY_BREAK) == 0;
	if (keyDown && kb->VKey == VK_RETURN && ((uint16_t)GetAsyncKeyState(VK_LMENU) >> 15) != 0) {
		// prevent entering menus during alt-enter full-screen toggles
		return;
	}
	const qbool isExtended = (kb->Flags & (RI_KEY_E0 | RI_KEY_E1)) != 0;
	const int scanCode = (int)kb->MakeCode; // without the extended byte
	const int key = IN_GetQuakeKey((int)kb->VKey, scanCode, (int)isExtended);
	RIT_PushRawEvent(writeIndex, timestamp, SE_KEY, key, (int)keyDown);
}


static DWORD RIT_GetRawInputQueueStatus()
{
	// GetQueueStatus cost: ~10 us
	PROF_DurationBegin("GetQueueStatus");
	const DWORD status = GetQueueStatus(QS_RAWINPUT);
	PROF_DurationEnd();

	return status;
}


static void RawInputThread( thread_t* thread )
{
	// store enough space for MaxInputs events of the largest type (mouse)
	static const size_t MaxInputs = 1024;
	static const size_t InputSize = sizeof(RAWINPUT);
	static const size_t Alignment = 16;
	static alignas(Alignment) char inputs[InputSize * MaxInputs];

	Q_assert(((size_t)inputs & (Alignment - 1)) == 0);

	WIN_SetThreadName(L"Raw input thread");
	PROF_InitThread("Input");
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); // 8 -> 10

	// "Message" is a system window class that is theoretically "available only for use by the system"
	qbool devicesRegistered = qfalse;
	const HWND window = CreateWindowExW(0, L"Message", NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
	if (window == NULL) {
		PrintErrorCode("CreateWindowExW", GetLastError());
		goto clean_up;
	}

	RAWINPUTDEVICE rids[2];
	for (int i = 0; i < ARRAY_LEN(rids); i++) {
		rids[i].usUsagePage = 1;
		rids[i].dwFlags = 0;
		rids[i].hwndTarget = window;
	}
	rids[0].usUsage = 2; // mouse
	rids[1].usUsage = 6; // keyboard
	if (!RegisterRawInputDevices(rids, ARRAY_LEN(rids), sizeof(rids[0]))) {
		PrintErrorCode("RegisterRawInputDevices", GetLastError());
		goto clean_up;
	}
	devicesRegistered = qtrue;
	SetEvent(thread->initDoneEvent);

	while (!thread->stopRequested) {
		const qbool busyWait = qfalse;
		if (busyWait) {
			// the busy wait shouldn't be needed as MsgWaitForMultipleObjects(QS_RAWINPUT)
			// is actually very responsive and not limited by the process' timer resolution
			// the loop below would also need a timeout to honor the thread stop request
			while ((HIWORD(RIT_GetRawInputQueueStatus()) & QS_RAWINPUT) == 0) {
				_mm_pause();
			}
		} else {
			// needed for stopping the thread, could use an event as well
			const DWORD maxSleepDurationMS = 50;
			const DWORD handleCount = 0;
			DWORD result = MsgWaitForMultipleObjects(handleCount, NULL, FALSE, maxSleepDurationMS, QS_RAWINPUT);
			if (result == WAIT_TIMEOUT) {
				continue;
			}
			if (result != WAIT_OBJECT_0 + handleCount) {
				continue;
			}
			// reset the raw queue status so that the next MsgWaitForMultipleObjects call
			// won't always return immediately
			RIT_GetRawInputQueueStatus();
		}

		PROF_DurationScopeN("Raw");

		UINT size = sizeof(inputs);
		const UINT count = GetRawInputBuffer((RAWINPUT*)inputs, &size, sizeof(RAWINPUTHEADER));
		if (count != (UINT)-1 && count > 0) {
			uint64_t writeIndex = g_wv.rawInputBuffer.writeIndex;
			const int timestamp = Sys_Milliseconds();
			uint64_t offset = 0;
			for (UINT i = 0; i < count; i++) {
				RAWINPUT* input = (RAWINPUT*)(inputs + offset);
				if (input->header.dwType == RIM_TYPEMOUSE) {
					RIT_ProcessRawInputMouseMessage(&writeIndex, &input->data.mouse, timestamp);
				} else if (input->header.dwType == RIM_TYPEKEYBOARD) {
					RIT_ProcessRawInputKeyboardMessage(&writeIndex, &input->data.keyboard, timestamp);
				}
				offset += (uint64_t)input->header.dwSize;
			}
			g_wv.rawInputBuffer.writeIndex = writeIndex;
		} else if (count == 0) {
			_mm_pause();
		}
	}

clean_up:
	if (devicesRegistered) {
		for (int i = 0; i < ARRAY_LEN(rids); i++) {
			rids[i].dwFlags |= RIDEV_REMOVE;
			rids[i].hwndTarget = NULL;
		}
		RegisterRawInputDevices(rids, ARRAY_LEN(rids), sizeof(rids[0]));
	}
	if (window != NULL) {
		DestroyWindow(window);
	}
	PROF_ShutDownThread();
}


qbool IN_StartupRawKBM()
{
	return WIN_CreateThread(&g_wv.rawInputThread, &RawInputThread);
}


void IN_ShutdownRawKBM()
{
	WIN_DestroyThread(&g_wv.rawInputThread);
}
