/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

#include "../qcommon/q_shared.h"
#include "../qcommon/qcommon.h"
#include "win_local.h"
#include <shlwapi.h>


int Sys_Milliseconds()
{
	static int sys_timeBase = 0;

	if (!sys_timeBase)
		sys_timeBase = timeGetTime();

	return (timeGetTime() - sys_timeBase);
}


void Sys_Sleep( int ms )
{
	PROF_DurationScopeNI("Sys_Sleep", ms);

	if (ms >= 1)
		Sleep(ms);
}


void Sys_MicroSleep( int us )
{
	PROF_DurationScopeNI("Sys_MicroSleep", us);

	static HANDLE timer = NULL;
	if (timer == NULL) {
		timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
		if (timer == NULL) {
			PrintErrorCode("CreateWaitableTimerExW", GetLastError());
			Com_Error(ERR_FATAL, "Failed to create high-res waitable timer\n");
		}
	}

	if (us <= 0) {
		return;
	}

	LARGE_INTEGER frequency;
	LARGE_INTEGER endTime;
	QueryPerformanceCounter(&endTime);
	QueryPerformanceFrequency(&frequency);
	endTime.QuadPart += ((LONGLONG)us * frequency.QuadPart) / 1000000LL;

	if (us <= 1100) {
		goto busy_wait;
	}

	const int sleepDuration = us - 1000;
	PROF_DurationBeginI("WaitForSingleObject", sleepDuration);
	LARGE_INTEGER dueTime; // negative to be relative, in multiples of 100 nanoseconds
	dueTime.QuadPart = -10 * LONGLONG(sleepDuration);
	SetWaitableTimerEx(timer, &dueTime, 0, NULL, NULL, NULL, 0);
	WaitForSingleObject(timer, INFINITE);
	PROF_DurationEnd();

busy_wait:
	for (;;) {
		LARGE_INTEGER currentTime;
		QueryPerformanceCounter(&currentTime);
		const LONGLONG remainingTicks = endTime.QuadPart - currentTime.QuadPart;
		if (remainingTicks <= 0) {
			break;
		}
		_mm_pause();
	}
}


void Sys_BusyWait( int us )
{
	PROF_DurationScopeNI("Sys_BusyWait", us);

	LARGE_INTEGER frequency;
	LARGE_INTEGER endTime;
	QueryPerformanceCounter(&endTime);
	QueryPerformanceFrequency(&frequency);
	endTime.QuadPart += ((LONGLONG)us * frequency.QuadPart) / 1000000LL;

	for (;;) {
		LARGE_INTEGER currentTime;
		QueryPerformanceCounter(&currentTime);
		const LONGLONG remainingTicks = endTime.QuadPart - currentTime.QuadPart;
		if (remainingTicks <= 0) {
			break;
		}
		_mm_pause();
	}
}


int64_t Sys_Microseconds()
{
	static qbool initialized = qfalse;
	static LARGE_INTEGER start;
	static LARGE_INTEGER freq;

	if (!initialized) {
		initialized = qtrue;
		QueryPerformanceFrequency(&freq);
		QueryPerformanceCounter(&start);
	}

	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);

	return ((now.QuadPart - start.QuadPart) * 1000000LL) / freq.QuadPart;
}


const char* Sys_DefaultHomePath()
{
	return NULL;
}


qbool Sys_HardReboot()
{
	return qfalse;
}


qbool Sys_HasCNQ3Parent()
{
	return qfalse;
}


int Sys_GetUptimeSeconds( qbool parent )
{
	if (parent)
		return -1;

	FILETIME startFileTime;
	FILETIME trash[3];
	if (GetProcessTimes(GetCurrentProcess(), &startFileTime, &trash[0], &trash[1], &trash[2]) == 0)
		return -1;

	SYSTEMTIME endSystemTime;
	GetSystemTime(&endSystemTime);

	FILETIME endFileTime;
	if (SystemTimeToFileTime(&endSystemTime, &endFileTime) == 0)
		return -1;

	// 1 FILETIME unit is 100-nanoseconds
	ULARGE_INTEGER start, end;
	start.LowPart = startFileTime.dwLowDateTime;
	start.HighPart = startFileTime.dwHighDateTime;
	end.LowPart = endFileTime.dwLowDateTime;
	end.HighPart = endFileTime.dwHighDateTime;
	const int seconds = (int)((end.QuadPart - start.QuadPart) / 1e7);

	return seconds;
}


void Sys_DebugPrintf( PRINTF_FORMAT_STRING const char* fmt, ... )
{
	char buffer[1024];
	va_list argptr;
	va_start(argptr, fmt);
	const int len = vsnprintf(buffer, sizeof(buffer), fmt, argptr);
	va_end(argptr);

	if (len < 0)
		return;
	if (len >= sizeof(buffer))
		buffer[sizeof(buffer) - 1] = '\0';

	OutputDebugStringA(buffer);
}


qbool Sys_IsDebuggerAttached()
{
	return IsDebuggerPresent();
}


qbool Sys_IsAbsolutePath( const char* path )
{
	return PathIsRelativeA(path) != TRUE;
}


void Sys_Crash( const char* message, const char* file, int line, const char* function )
{
	const ULONG_PTR args[4] = { (ULONG_PTR)message, (ULONG_PTR)file, (ULONG_PTR)line, (ULONG_PTR)function };
	RaiseException(CNQ3_WINDOWS_EXCEPTION_CODE, EXCEPTION_NONCONTINUABLE, ARRAY_LEN(args), args);
}


const char* WIN_GetSystemErrorString( HRESULT hr )
{
	// FormatMessage might not always give us the string we want but that's ok,
	// we always print the original error code anyhow
	static char systemErrorStr[1024];
	const DWORD written = FormatMessageA(
		FORMAT_MESSAGE_FROM_SYSTEM, NULL, (DWORD)hr, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
		systemErrorStr, sizeof(systemErrorStr) - 1, NULL);
	if (written == 0) {
		// we have nothing valid
		Q_strncpyz(systemErrorStr, "???", sizeof(systemErrorStr));
	} else {
		const int l = (int)strlen(systemErrorStr);
		if (l <= 0) {
			return systemErrorStr;
		}

		// remove the trailing whitespace
		char* s = systemErrorStr + l - 1;
		while (s >= systemErrorStr) {
			const char c = *s;
			if (c == '\r' || c == '\n' || c == '\t' || c == ' ') {
				*s-- = '\0';
			} else {
				break;
			}
		}
	}

	return systemErrorStr;
}


const char* WIN_FormatHRESULT( const char* cnq3Func, const char* win32Func, HRESULT hr )
{
	return va(
		"^1ERROR: %s: %s failed (HR: 0x%08X)\n"
		"^1ERROR: %s\n",
		cnq3Func, win32Func, (unsigned int)hr,
		WIN_GetSystemErrorString(hr));
}


static DWORD WINAPI WIN_ThreadEntryPoint( LPVOID arg )
{
	Q_assert(arg != NULL);

	thread_t* const thread = (thread_t*)arg;
	Q_assert(thread->function != NULL);
	(*thread->function)(thread);

	return 0;
}


qbool WIN_CreateThread( thread_t* thread, threadFunction_t function )
{
	Q_assert(thread != NULL);
	Q_assert(function != NULL);

	qbool success = qfalse;
	thread->function = function;
	thread->exitedEarly = qfalse;
	thread->stopRequested = qfalse;
	thread->initDoneEvent = CreateEventA(NULL, FALSE, FALSE, NULL);
	if (thread->initDoneEvent == NULL) {
		PrintErrorCode("CreateEventA", GetLastError());
		goto clean_up;
	}

	thread->thread = CreateThread(NULL, 0, &WIN_ThreadEntryPoint, thread, 0, NULL);
	if (thread->thread == NULL) {
		PrintErrorCode("CreateThread", GetLastError());
		goto clean_up;
	}

	const HANDLE handles[2] = { thread->initDoneEvent, thread->thread };
	const DWORD waitResult = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
	if (waitResult == WAIT_FAILED) {
		PrintErrorCode("WaitForMultipleObjects", GetLastError());
		goto clean_up;
	}
	if (waitResult == WAIT_OBJECT_0) {
		success = qtrue;
	}

clean_up:
	if (thread->initDoneEvent != NULL) {
		CloseHandle(thread->initDoneEvent);
		thread->initDoneEvent = NULL;
	}
	if (!success) {
		if (thread->thread != NULL) {
			CloseHandle(thread->thread);
		}
		*thread = {};
	}

	return success;
}


void WIN_DestroyThread(thread_t* thread, qbool forceExit)
{
	Q_assert(thread != NULL);

	if (thread->thread == NULL) {
		return;
	}
	if (forceExit) {
		thread->stopRequested = qtrue;
	}
	WaitForMultipleObjects(1, &thread->thread, TRUE, INFINITE);
	CloseHandle(thread->thread);
	*thread = {};
}


void Sys_Beep()
{
	MessageBeep(MB_OK);
}


// the SPSC ring buffer uses compiler barriers only as x64 has TSO
// other architectures might need memory barriers
#if !idx64
#error "This architecture is not supported."
#endif


#if CNQ3_RING_BUFFER_DEBUG

#define WaitToWrite( BufferPtr, WriteIndex ) NOOP()

#else

static ID_INLINE void WaitToWriteToBuffer( const spscRingBuffer_t* buffer, uint64_t writeEndIndex )
{
	const uint64_t minReadIndex = writeEndIndex < buffer->size ? 0 : writeEndIndex - buffer->size;
	while (buffer->readIndex < minReadIndex) {
		_mm_pause();
	}
}

#define WaitToWrite( BufferPtr, WriteEndIndex ) WaitToWriteToBuffer(BufferPtr, WriteEndIndex)

#endif


void WIN_PushInputEvent( inputBuffer_t* buffer, uint64_t* writeIndex, int timestamp, int event, int arg1, int arg2 )
{
	WaitToWrite(buffer, *writeIndex + 1);
	inputEvent_t& evt = buffer->inputs[(*writeIndex)++ % ARRAY_LEN(buffer->inputs)];
	evt.timestamp = timestamp;
	evt.event = event;
	evt.arg1 = arg1;
	evt.arg2 = arg2;
}


void WIN_PushWindowEvent( windowCommandBuffer_t* buffer, uint64_t* writeIndex, HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, uint64_t userData, uint32_t dataLength )
{
	WaitToWrite(buffer, *writeIndex + 1);
	windowCommand_t& msg = buffer->commands[(*writeIndex)++ % ARRAY_LEN(buffer->commands)];
	msg.type = WCMD_WINDOW_MESSAGE;
	msg.hWnd = hWnd;
	msg.uMsg = uMsg;
	msg.wParam = wParam;
	msg.lParam = lParam;
	msg.userData = userData;
	msg.dataLength = dataLength;
}


void WIN_PushWindowCommand( windowCommandBuffer_t* buffer, uint64_t* writeIndex, windowCommandId_t command, uint64_t userData, uint32_t dataLength )
{
	WaitToWrite(buffer, *writeIndex + 1);
	windowCommand_t& msg = buffer->commands[(*writeIndex)++ % ARRAY_LEN(buffer->commands)];
	msg.type = command;
	msg.userData = userData;
	msg.dataLength = dataLength;
}


void WIN_PushInputEvent( inputBuffer_t* buffer, int timestamp, int event, int arg1, int arg2 )
{
	uint64_t writeIndex = buffer->writeIndex;
	WIN_PushInputEvent(buffer, &writeIndex, timestamp, event, arg1, arg2);
	buffer->writeIndex = writeIndex;
}


void WIN_PushWindowEvent( windowCommandBuffer_t* buffer, HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, uint64_t userData, uint32_t dataLength )
{
	uint64_t writeIndex = buffer->writeIndex;
	WIN_PushWindowEvent(buffer, &writeIndex, hWnd, uMsg, wParam, lParam, userData, dataLength);
	buffer->writeIndex = writeIndex;
}


void WIN_PushWindowCommand( windowCommandBuffer_t* buffer, windowCommandId_t command, uint64_t userData, uint32_t dataLength )
{
	uint64_t writeIndex = buffer->writeIndex;
	WIN_PushWindowCommand(buffer, &writeIndex, command, userData, dataLength);
	buffer->writeIndex = writeIndex;
}


uint64_t WIN_PushString( stringBuffer_t* buffer, const char* string, uint32_t stringLength )
{
	const int numBytes = (int)stringLength + 1;
	const uint64_t writeIndex = buffer->writeIndex;

	const int w = (int)(writeIndex % ARRAY_LEN(buffer->data));
	if (numBytes > ARRAY_LEN(buffer->data)) {
		// insert an empty string instead
		Q_assert(!"String buffer too small");
		WaitToWrite(buffer, writeIndex + 1);
		buffer->data[w] = '\0';
		buffer->writeIndex = writeIndex + 1;
		return writeIndex;
	}

	if (w + numBytes <= ARRAY_LEN(buffer->data)) {
		WaitToWrite(buffer, writeIndex + numBytes);
		memcpy(buffer->data + w, string, numBytes);
		buffer->writeIndex = writeIndex + numBytes;
		return writeIndex;
	} else {
		const int pad = ARRAY_LEN(buffer->data) - w;
		WaitToWrite(buffer, writeIndex + pad + numBytes);
		memcpy(buffer->data, string, numBytes);
		buffer->writeIndex = writeIndex + pad + numBytes;
		return writeIndex + pad;
	}
}


static void UpdateBufferUsage( spscRingBuffer_t* buffer, uint64_t begin, uint64_t end )
{
	const float pc = (float)((100 * (end - begin)) / (float)buffer->size);
	buffer->maxUsagePc = max(buffer->maxUsagePc, pc);
}


#if CNQ3_RING_BUFFER_DEBUG


static void FixRingBufferBeginIndex( uint64_t* begin, uint64_t end, size_t size )
{
	if (end - *begin > (uint64_t)size / 2) {
		*begin = end - (uint64_t)size / 2;
	}
}


static void FixRingBufferBeginIndex( uint64_t* begin, uint64_t end, const windowCommandBuffer_t* cmdBuffer, const stringBuffer_t* stringBuffer )
{
	const int64_t minDataIndexSigned = (int64_t)stringBuffer->writeIndex - (int64_t)ARRAY_LEN(stringBuffer->data) / 2;
	const uint64_t minDataIndex = (uint64_t)max(minDataIndexSigned, 0);
	uint64_t fixedBegin = *begin;
	for (uint64_t i = *begin; i < end; i++) {
		const uint64_t index = i % (uint64_t)ARRAY_LEN(cmdBuffer->commands);
		const windowCommand_t& cmd = cmdBuffer->commands[index];
		if (cmd.dataLength > 0 && cmd.userData < minDataIndex) {
			fixedBegin = i + 1;
		}
	}
	if (fixedBegin > *begin) {
		*begin = fixedBegin;
	}
}


#endif


void WIN_BeginReading( ringBufferIter_t* iter, spscRingBuffer_t* buffer )
{
	iter->begin = buffer->readIndex;
	iter->end = buffer->writeIndex;
	iter->buffer = buffer;
	UpdateBufferUsage(buffer, iter->begin, iter->end);
#if CNQ3_RING_BUFFER_DEBUG
	FixRingBufferBeginIndex(&iter->begin, iter->end, buffer->size);
#endif
}


void WIN_BeginReading( ringBufferIter_t* iter, windowCommandBuffer_t* cmdBuffer, stringBuffer_t* strBuffer )
{
	iter->begin = cmdBuffer->readIndex;
	iter->end = cmdBuffer->writeIndex;
	iter->buffer = cmdBuffer;
	UpdateBufferUsage(cmdBuffer, iter->begin, iter->end);
	UpdateBufferUsage(strBuffer, strBuffer->readIndex, strBuffer->writeIndex);
#if CNQ3_RING_BUFFER_DEBUG
	FixRingBufferBeginIndex(&iter->begin, iter->end, cmdBuffer->size);
	FixRingBufferBeginIndex(&iter->begin, iter->end, cmdBuffer, strBuffer);
#endif
}


void WIN_EndReading( ringBufferIter_t* iter )
{
	iter->buffer->readIndex = iter->end;
}
