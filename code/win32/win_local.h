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
// win_local.h: Win32-specific Quake3 header file

#include "windows.h"


// SPSC ring buffer debug mode:
// - the writer doesn't wait on the reader
// - the reader fixes the begin index to avoid reading stomped data
#define CNQ3_RING_BUFFER_DEBUG 0

// main window messages posted infrequently enough that
// the PostMessage/SendMessage cost is acceptable
#define WM_SETCURSORVIS     (WM_USER + 0)
#define WM_REGISTERHOTKEY   (WM_USER + 1)
#define WM_UNREGISTERHOTKEY (WM_USER + 2)

void WIN_QueEvent( int time, sysEventType_t type, int value, int value2, int ptrLength, void *ptr );

// "early console" window management
void		WIN_CreateConsole();
void		WIN_DestroyConsole( qbool waitForUser );
const char*	WIN_ConsoleInput();
void		WIN_AppendConsoleText( const char *msg );

// input
void	IN_Activate( qbool active );
void	IN_Frame();
int		IN_GetQuakeKey( int vkCode, int scanCode, qbool isExtended ); // map from Windows key to Quake key
qbool	IN_StartupRawKBM();
void	IN_ShutdownRawKBM();
void	IN_StartupHotKey( qbool fullStartUp );
void	IN_ShutDownHotKey();
void	IN_UpdateHotKey();

// misc. Windows-specific stuff
void WIN_InitMonitorList();
void WIN_UpdateMonitorIndexFromCvar();
void WIN_UpdateMonitorIndexFromMainWindow();
void WIN_UpdateResolution( int width, int height );
void WIN_RegisterLastValidHotKey();
void WIN_UnregisterHotKey();
void WIN_SetGameDisplaySettings();
void WIN_SetDesktopDisplaySettings();
void WIN_SetThreadName( PCWSTR name );
const char* WIN_GetSystemErrorString( HRESULT hr );
const char* WIN_FormatHRESULT( const char* cnq3Func, const char* win32Func, HRESULT hr );

#define PrintHRESULT( Win32Func, HResult )        Com_Printf(WIN_FormatHRESULT(__FUNCTION__, Win32Func, HResult))
#define PrintErrorCode( Win32Func, ErrorCode )    Com_Printf(WIN_FormatHRESULT(__FUNCTION__, Win32Func, HRESULT_FROM_WIN32(ErrorCode)))

// sound
void WIN_S_Mute( qbool mute );

// called in the main window thready only
LRESULT CALLBACK MWT_MainWndProc( HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam );

// crash handling
void WIN_InstallExceptionHandlers();
void WIN_RegisterExceptionCommands();
void WIN_EndTimePeriod();

typedef void (*threadFunction_t)( struct thread_t* thread );

struct thread_t
{
	threadFunction_t function;
	HANDLE thread;
	HANDLE initDoneEvent;
	volatile qbool stopRequested;
	volatile qbool exitedEarly;
};

// multi-threading
qbool WIN_CreateThread( thread_t* thread, threadFunction_t function );
void WIN_DestroyThread( thread_t* thread, qbool forceExit = qtrue );

struct inputEvent_t
{
	int timestamp;
	int event;
	int arg1;
	int arg2;
};

struct alignas(64) spscRingBuffer_t
{
	spscRingBuffer_t(size_t size_)
	{
		writeIndex = 0;
		readIndex = 0;
		size = (uint64_t)size_;
		maxUsagePc = 0.0f;
	}

	volatile uint64_t writeIndex;
	byte padding0[56];
	volatile uint64_t readIndex;
	byte padding1[56];
	uint64_t size; // array length
	float maxUsagePc; // max. percentage fill between write & read
	byte padding2[64 - 8 - 4]; // for silencing the compiler message
};

static_assert( sizeof(spscRingBuffer_t) == 3 * 64, "Incorrect spscRingBuffer_t struct size" );

enum windowCommandId_t
{
	WCMD_WINDOW_MESSAGE,
	WCMD_TOGGLE_FULLSCREEN,
	WCMD_QUIT,
	WCMD_PROCESS_LINE,
	WCMD_APPEND_LINE,
	WCMD_SET_ERROR_TEXT,
	WCMD_COUNT
};

struct windowCommand_t
{
	uint64_t userData;
	HWND hWnd;
	WPARAM wParam;
	LPARAM lParam;
	UINT uMsg;
	uint32_t dataLength;
	windowCommandId_t type;
};

struct inputBuffer_t : spscRingBuffer_t
{
	inputEvent_t inputs[16 << 10];

	inputBuffer_t() : spscRingBuffer_t( ARRAY_LEN(inputs) ) {}
};

struct windowCommandBuffer_t : spscRingBuffer_t
{
	windowCommand_t commands[4 << 10];

	windowCommandBuffer_t() : spscRingBuffer_t( ARRAY_LEN(commands) ) {}
};

struct stringBuffer_t : spscRingBuffer_t
{
	char data[256 << 10];

	stringBuffer_t() : spscRingBuffer_t( ARRAY_LEN(data) ) {}
};

void WIN_InitRingBuffer( spscRingBuffer_t* buffer, size_t arrayLength );

// push data into ring buffers
void WIN_PushInputEvent( inputBuffer_t* buffer, uint64_t* writeIndex, int timestamp, int event, int arg1, int arg2 );
void WIN_PushWindowEvent( windowCommandBuffer_t* buffer, uint64_t* writeIndex, HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, uint64_t userData = 0, uint32_t dataLength = 0 );
void WIN_PushWindowCommand( windowCommandBuffer_t* buffer, uint64_t* writeIndex, windowCommandId_t command, uint64_t userData = 0, uint32_t dataLength = 0 );
void WIN_PushInputEvent( inputBuffer_t* buffer, int timestamp, int event, int arg1, int arg2 );
void WIN_PushWindowEvent( windowCommandBuffer_t* buffer, HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, uint64_t userData = 0, uint32_t dataLength = 0 );
void WIN_PushWindowCommand( windowCommandBuffer_t* buffer, windowCommandId_t command, uint64_t userData = 0, uint32_t dataLength = 0 );
uint64_t WIN_PushString( stringBuffer_t* buffer, const char* string, uint32_t stringLength );

// processing window messages
void WIN_ProcessMainWindowEvents();
void WIN_ProcessConsoleWindowEvents();
void WIN_ProcessInputEvents( inputBuffer_t* buffer );

struct ringBufferIter_t
{
	uint64_t begin;
	uint64_t end;
	spscRingBuffer_t* buffer;
};

// reading new values from a ring buffer
void WIN_BeginReading( ringBufferIter_t* iter, spscRingBuffer_t* buffer );
void WIN_BeginReading( ringBufferIter_t* iter, windowCommandBuffer_t* cmdBuffer, stringBuffer_t* strBuffer );
void WIN_EndReading( ringBufferIter_t* iter );

struct mainWindowThread_t : thread_t
{
	int x, y, w, h;
	int style, exStyle;
};

#define MAX_MONITOR_COUNT 16

struct WinVars_t
{
	HWND		hWnd;
	HINSTANCE	hInstance;
	qbool		activeApp;

	// when we get a windows message, we store the time off
	// using Sys_Milliseconds
	int			sysMsgTime;

	qbool		duringCreateWindow;	// qtrue during the call to CreateWindow

	RECT		monitorRects[MAX_MONITOR_COUNT];
	HMONITOR	hMonitors[MAX_MONITOR_COUNT];
	int			monitor;		// 0-based index of the monitor currently used for display
	int			primaryMonitor;	// 0-based index of the primary monitor
	int			monitorCount;

	int			minimizeHotKeyId;
	qbool		minimizeHotKeyValid;
	UINT		minimizeHotKeyKey;
	UINT		minimizeHotKeyMods;

	qbool		inputInitialized;
	qbool		rawInput;

	qbool		forceUnmute;	// overrides s_autoMute

	DEVMODE		cdsDevMode;			// custom device mode for full-screen with r_mode 1
	qbool		cdsDevModeValid;

	uint64_t	mouseMoves;
	qbool		mouseActive = qtrue;
	qbool		mouseSettingsSet;

	// raw input thread -> main thread
	inputBuffer_t			rawInputBuffer;

	// syscon thread -> main thread
	windowCommandBuffer_t	conCmdBuffer;
	stringBuffer_t			conCmdStringBuffer;

	// main thread -> syscon thread
	windowCommandBuffer_t	mainCmdBuffer;
	stringBuffer_t			mainCmdStringBuffer;

	// main window thread -> main thread
	windowCommandBuffer_t	mainWndCmdBuffer;
	inputBuffer_t			legacyInputBuffer;	// used for WM_CHAR even when raw is enabled

	mainWindowThread_t		mainWindowThread;
	thread_t				rawInputThread;
};

extern WinVars_t g_wv;
