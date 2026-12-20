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
// system console management
// SCT: System Console Thread
// MT : Main Thread

#include "../client/client.h"
#include "win_local.h"
#include "resource.h"
#include <errno.h>
#include <float.h>
#include <fcntl.h>
#include <stdio.h>
#include <direct.h>
#include <io.h>
#include <conio.h>

#define COPY_ID			1
#define QUIT_ID			2
#define CLEAR_ID		3

#define ERRORBOX_ID		10
#define ERRORTEXT_ID	11

#define EDIT_ID			100
#define INPUT_ID		101

// issued by syscon thread, executed by main thread
enum sysconCommand_t
{
	SYSCONCMD_NONE,
	SYSCONCMD_AUTO_COMPLETE,
	SYSCONCMD_GET_PREV_CMD,
	SYSCONCMD_GET_NEXT_CMD,
	SYSCONCMD_COUNT
};

struct WinConData
{
	HWND		hWnd;
	HWND		hwndBuffer;

	HWND		hwndButtonClear;
	HWND		hwndButtonCopy;
	HWND		hwndButtonQuit;

	HWND		hwndErrorBox;
	HWND		hwndErrorText;

	HBRUSH		hbrEditBackground;
	HBRUSH		hbrErrorBackground;

	HFONT		hfBufferFont;
	HFONT		hfButtonFont;

	HWND		hwndInputLine;

	char		errorString[80];

	char		consoleText[512], returnedText[512];
	int			visLevel;
	qbool		quitOnClose;
	int			windowWidth, windowHeight;
	
	WNDPROC		SysInputLineWndProc;

	field_t		inputField;

	history_t	history;

	thread_t	thread;

	// syscon thread makes a request and waits until main thread is done processing the request
	volatile sysconCommand_t	requestedCommand;
	field_t						requestedField;

// the SPSC synchronous command execution uses compiler barriers only as x64 has TSO
// other architectures might need memory barriers
#if !idx64
#	error "This architecture is not supported."
#endif
};

static WinConData s_wcd;


static void SCT_ExecuteCommandInMainThread( sysconCommand_t command )
{
	s_wcd.requestedCommand = command;
	while ( s_wcd.requestedCommand == command && !s_wcd.thread.stopRequested )
	{
		Sleep( 1 );
	}
}


static void MT_StoreCommand( const char* inputBuffer )
{
	field_t field;
	Q_strncpyz( field.buffer, inputBuffer, sizeof( field.buffer ) );
	field.cursor = strlen( inputBuffer );
	field.scroll = 0;
	field.widthInChars = field.cursor;
	History_SaveCommand( &s_wcd.history, &field );
}


static void MT_ProcessSysconWindowCommand( const windowCommand_t* command )
{
	if ( command->type == WCMD_QUIT )
	{
		char* const cmdString = CopyString( "quit" );
		WIN_QueEvent( 0, SE_CONSOLE, 0, 0, strlen( cmdString ) + 1, cmdString );
	}
	else if ( command->type == WCMD_PROCESS_LINE )
	{
		stringBuffer_t& stringBuffer = g_wv.conCmdStringBuffer;
		const char* const inputBuffer = stringBuffer.data + command->userData % (uint64_t)ARRAY_LEN( stringBuffer.data );
		MT_StoreCommand( inputBuffer );
		stringBuffer.readIndex = command->userData + (uint64_t)command->dataLength + 1;
	}
	else if ( command->type == WCMD_WINDOW_MESSAGE && command->hWnd == s_wcd.hWnd )
	{
		switch ( command->uMsg )
		{
			case WM_ACTIVATE:
				if ( com_viewlog && ( com_dedicated && !com_dedicated->integer ) )
				{
					const WORD minimized = HIWORD( command->wParam );
					if ( com_viewlog->integer == 1 && minimized != 0 )
					{
						Cvar_Set( "viewlog", "2" );
					}
					else if ( com_viewlog->integer == 2 && minimized == 0 )
					{
						Cvar_Set( "viewlog", "1" );
					}
				}
				break;

			case WM_CLOSE:
				if ( ( com_dedicated && com_dedicated->integer ) )
				{
					char* const cmdString = CopyString( "quit" );
					WIN_QueEvent( 0, SE_CONSOLE, 0, 0, strlen( cmdString ) + 1, cmdString );
				}
				else if ( !s_wcd.quitOnClose )
				{
					Sys_ShowConsole( 0, qfalse );
					Cvar_Set( "viewlog", "0" );
				}
				break;

			default:
				break;
		}
	}
}


static LONG WINAPI SCT_ConWndProc( HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam )
{
	PROF_DurationScope();

	static qbool s_timePolarity;

	switch (uMsg)
	{
	case WM_ACTIVATE:
		if ( LOWORD( wParam ) != WA_INACTIVE )
		{
			SetFocus( s_wcd.hwndInputLine );
		}
		WIN_PushWindowEvent( &g_wv.conCmdBuffer, hWnd, uMsg, wParam, lParam );
		break;

	case WM_CLOSE:
		if ( !(com_dedicated && com_dedicated->integer) && s_wcd.quitOnClose )
		{
			// the main thread is already in a WaitForMultipleObjects call,
			// so queuing an event for the main thread would be pointless...
			PostMessage( hWnd, WM_QUIT, 0, 0 );
		}
		else
		{
			WIN_PushWindowEvent( &g_wv.conCmdBuffer, hWnd, uMsg, wParam, lParam );
		}
		return 0;

	case WM_CTLCOLORSTATIC:
		if ( ( HWND ) lParam == s_wcd.hwndBuffer )
		{
			SetBkColor( ( HDC ) wParam, RGB( 0x00, 0x00, 0xB0 ) );
			SetTextColor( ( HDC ) wParam, RGB( 0xFF, 0xFF, 0x00 ) );

			return ( INT_PTR ) s_wcd.hbrEditBackground;
		}
		else if ( ( HWND ) lParam == s_wcd.hwndErrorBox )
		{
			if ( s_timePolarity & 1 )
			{
				SetBkColor( ( HDC ) wParam, RGB( 0x80, 0x80, 0x80 ) );
				SetTextColor( ( HDC ) wParam, RGB( 0xFF, 0x00, 0x00 ) );
			}
			else
			{
				SetBkColor( ( HDC ) wParam, RGB( 0x80, 0x80, 0x80 ) );
				SetTextColor( ( HDC ) wParam, RGB( 0x00, 0x00, 0x00 ) );
			}
			return ( INT_PTR ) s_wcd.hbrErrorBackground;
		}
		break;

	case WM_COMMAND:
		if ( wParam == COPY_ID )
		{
			SendMessage( s_wcd.hwndBuffer, EM_SETSEL, 0, -1 );
			SendMessage( s_wcd.hwndBuffer, WM_COPY, 0, 0 );
		}
		else if ( wParam == QUIT_ID )
		{
			if ( s_wcd.quitOnClose )
			{
				PostQuitMessage( 0 );
			}
			else
			{
				WIN_PushWindowCommand( &g_wv.conCmdBuffer, WCMD_QUIT );
			}
			s_wcd.thread.stopRequested = qtrue;
		}
		else if ( wParam == CLEAR_ID )
		{
			SendMessage( s_wcd.hwndBuffer, EM_SETSEL, 0, -1 );
			SendMessage( s_wcd.hwndBuffer, EM_REPLACESEL, FALSE, ( LPARAM ) "" );
			UpdateWindow( s_wcd.hwndBuffer );
		}
		break;

	case WM_CREATE:
		s_wcd.hbrEditBackground = CreateSolidBrush( RGB( 0x00, 0x00, 0xB0 ) );
		s_wcd.hbrErrorBackground = CreateSolidBrush( RGB( 0x80, 0x80, 0x80 ) );
		break;

	case WM_SHOWWINDOW:
		if ( wParam != 0 )
		{
			SetTimer( hWnd, 1, 1000, NULL );
		}
		else
		{
			KillTimer( hWnd, 1 );
		}
		break;

	case WM_ERASEBKGND:
		break;

	case WM_TIMER:
		if ( wParam == 1 )
		{
			s_timePolarity = !s_timePolarity;
			if ( s_wcd.hwndErrorBox )
			{
				InvalidateRect( s_wcd.hwndErrorBox, NULL, FALSE );
			}
		}
		break;
	}

	return DefWindowProc( hWnd, uMsg, wParam, lParam );
}


static LONG WINAPI SCT_InputLineWndProc( HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	PROF_DurationScope();

	switch ( uMsg )
	{
	case WM_KILLFOCUS:
		if ( ( HWND ) wParam == s_wcd.hWnd ||
			 ( HWND ) wParam == s_wcd.hwndErrorBox )
		{
			SetFocus( hWnd );
			return 0;
		}
		break;

	case WM_KEYDOWN:
		if ( wParam != VK_TAB )
			s_wcd.inputField.acOffset = 0;
		if ( wParam == VK_UP )
		{
			SCT_ExecuteCommandInMainThread( SYSCONCMD_GET_PREV_CMD );
			const field_t& field = s_wcd.requestedField;
			SetWindowText( hWnd, field.buffer );
			SendMessage( hWnd, EM_SETSEL, (WPARAM)field.cursor, (LPARAM)field.cursor );
			return 0;
		}
		if ( wParam == VK_DOWN )
		{
			SCT_ExecuteCommandInMainThread( SYSCONCMD_GET_NEXT_CMD );
			const field_t& field = s_wcd.requestedField;
			if ( field.buffer[0] != '\0' )
			{
				SetWindowText( hWnd, field.buffer );
				SendMessage( hWnd, EM_SETSEL, (WPARAM)field.cursor, (LPARAM)field.cursor );
			}
			else
			{
				SetWindowText( s_wcd.hwndInputLine, "" );
			}
			return 0;
		}
		break;

	case WM_CHAR:
		if ( wParam != VK_TAB )
			s_wcd.inputField.acOffset = 0;
		if ( wParam == VK_RETURN )
		{
			char inputBuffer[1024];
			GetWindowText( s_wcd.hwndInputLine, inputBuffer, sizeof( inputBuffer ) );
			const size_t curLen = strlen( s_wcd.consoleText );
			if ( curLen + 5 < sizeof( s_wcd.consoleText ) )
			{
				strncat( s_wcd.consoleText, inputBuffer, sizeof( s_wcd.consoleText ) - curLen - 5 );
				Q_strcat( s_wcd.consoleText, sizeof(s_wcd.consoleText), "\n" );
			}
			SetWindowText( s_wcd.hwndInputLine, "" );

			const char* const echo = va( "]%s\r\n", inputBuffer );
			SendMessage( s_wcd.hwndBuffer, EM_LINESCROLL, 0, 0xFFFF );
			SendMessage( s_wcd.hwndBuffer, EM_SCROLLCARET, 0, 0 );
			SendMessage( s_wcd.hwndBuffer, EM_REPLACESEL, 0, (LPARAM)echo );

			const uint32_t stringLength = (uint32_t)strlen( inputBuffer );
			const uint64_t stringIndex = WIN_PushString( &g_wv.conCmdStringBuffer, inputBuffer, stringLength );
			WIN_PushWindowCommand( &g_wv.conCmdBuffer, WCMD_PROCESS_LINE, stringIndex, stringLength );

			return 0;
		}
		if ( wParam == VK_TAB )
		{	
			GetWindowText( s_wcd.hwndInputLine, s_wcd.inputField.buffer, sizeof( s_wcd.inputField.buffer ) );
			SendMessage( s_wcd.hwndInputLine, EM_GETSEL, (WPARAM)&s_wcd.inputField.cursor, (LPARAM)NULL );
			s_wcd.inputField.cursor = max( s_wcd.inputField.cursor, 0 );
			s_wcd.inputField.scroll = 0;
			s_wcd.inputField.widthInChars = 0;
			SCT_ExecuteCommandInMainThread( SYSCONCMD_AUTO_COMPLETE );

			SetWindowText( s_wcd.hwndInputLine, s_wcd.inputField.buffer );
			SendMessage( s_wcd.hwndInputLine, EM_SETSEL, (WPARAM)s_wcd.inputField.cursor, (LPARAM)s_wcd.inputField.cursor );

			return 0;
		}
		break;
	}

	return CallWindowProc( s_wcd.SysInputLineWndProc, hWnd, uMsg, wParam, lParam );
}


static void SCT_CreateConsole()
{
	const int desiredw = 540;
	const int desiredh = 450;
	const char *DEDCLASS = "Q3 WinConsole";
	const DWORD DEDSTYLE = WS_POPUPWINDOW | WS_CAPTION | WS_MINIMIZEBOX;

	WNDCLASS wc;
	memset( &wc, 0, sizeof( wc ) );

	wc.style         = 0;
	wc.lpfnWndProc   = (WNDPROC)SCT_ConWndProc;
	wc.cbClsExtra    = 0;
	wc.cbWndExtra    = 0;
	wc.hInstance     = g_wv.hInstance;
	wc.hIcon         = LoadIcon( g_wv.hInstance, MAKEINTRESOURCE( IDI_ICON1 ) );
	wc.hCursor       = LoadCursor( NULL, IDC_ARROW );
	wc.hbrBackground = (HBRUSH)COLOR_WINDOW;
	wc.lpszMenuName  = 0;
	wc.lpszClassName = DEDCLASS;

	if ( !RegisterClass( &wc ) )
	{
		PrintErrorCode( "RegisterClass", GetLastError() );
		return;
	}

	RECT rect;
	rect.left = 0;
	rect.right = desiredw;
	rect.top = 0;
	rect.bottom = desiredh;
	AdjustWindowRect( &rect, DEDSTYLE, FALSE );

	const RECT monRect = g_wv.monitorRects[g_wv.monitor];
	const int swidth = monRect.right - monRect.left;
	const int sheight = monRect.bottom - monRect.top;
	const int x = monRect.left + (swidth - desiredw) / 2;
	const int y = monRect.top + (sheight - desiredh) / 2;
	const int w = rect.right - rect.left + 1;
	const int h = rect.bottom - rect.top + 1;

	s_wcd.windowWidth = w;
	s_wcd.windowHeight = h;

	s_wcd.hWnd = CreateWindowEx( 0,
							   DEDCLASS,
							   " " CONSOLE_WINDOW_TITLE,
							   DEDSTYLE,
							   x, y,
							   w, h,
							   NULL,
							   NULL,
							   g_wv.hInstance,
							   NULL );

	if ( s_wcd.hWnd == NULL )
	{
		PrintErrorCode( "CreateWindowEx", GetLastError() );
		return;
	}

	//
	// create fonts
	//
	const HDC hDC = GetDC( s_wcd.hWnd );
	const int nHeight = -MulDiv( 8, GetDeviceCaps( hDC, LOGPIXELSY ), 72 );

	s_wcd.hfBufferFont = CreateFont( nHeight,
									  0,
									  0,
									  0,
									  FW_LIGHT,
									  0,
									  0,
									  0,
									  DEFAULT_CHARSET,
									  OUT_DEFAULT_PRECIS,
									  CLIP_DEFAULT_PRECIS,
									  DEFAULT_QUALITY,
									  FF_MODERN | FIXED_PITCH,
									  "Courier New" );

	ReleaseDC( s_wcd.hWnd, hDC );

	//
	// create the input line
	//
	s_wcd.hwndInputLine = CreateWindow( "edit", NULL, WS_CHILD | WS_VISIBLE | WS_BORDER | 
												ES_LEFT | ES_AUTOHSCROLL,
												6, 400, 528, 20,
												s_wcd.hWnd, 
												( HMENU ) INPUT_ID,	// child window ID
												g_wv.hInstance, NULL );

	//
	// create the buttons
	//
	s_wcd.hwndButtonCopy = CreateWindow( "button", NULL, BS_PUSHBUTTON | WS_VISIBLE | WS_CHILD | BS_DEFPUSHBUTTON,
												5, 425, 72, 24,
												s_wcd.hWnd, 
												( HMENU ) COPY_ID,	// child window ID
												g_wv.hInstance, NULL );
	SendMessage( s_wcd.hwndButtonCopy, WM_SETTEXT, 0, ( LPARAM ) "copy" );

	s_wcd.hwndButtonClear = CreateWindow( "button", NULL, BS_PUSHBUTTON | WS_VISIBLE | WS_CHILD | BS_DEFPUSHBUTTON,
												82, 425, 72, 24,
												s_wcd.hWnd, 
												( HMENU ) CLEAR_ID,	// child window ID
												g_wv.hInstance, NULL );
	SendMessage( s_wcd.hwndButtonClear, WM_SETTEXT, 0, ( LPARAM ) "clear" );

	s_wcd.hwndButtonQuit = CreateWindow( "button", NULL, BS_PUSHBUTTON | WS_VISIBLE | WS_CHILD | BS_DEFPUSHBUTTON,
												462, 425, 72, 24,
												s_wcd.hWnd, 
												( HMENU ) QUIT_ID,	// child window ID
												g_wv.hInstance, NULL );
	SendMessage( s_wcd.hwndButtonQuit, WM_SETTEXT, 0, ( LPARAM ) "quit" );


	//
	// create the scrollbuffer
	//
	s_wcd.hwndBuffer = CreateWindow( "edit", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_BORDER | 
												ES_LEFT | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
												6, 40, 526, 354,
												s_wcd.hWnd, 
												( HMENU ) EDIT_ID,	// child window ID
												g_wv.hInstance, NULL );
	SendMessage( s_wcd.hwndBuffer, WM_SETFONT, ( WPARAM ) s_wcd.hfBufferFont, 0 );

	s_wcd.SysInputLineWndProc = ( WNDPROC ) SetWindowLongPtr( s_wcd.hwndInputLine, GWLP_WNDPROC, ( LONG_PTR ) SCT_InputLineWndProc );
	SendMessage( s_wcd.hwndInputLine, WM_SETFONT, ( WPARAM ) s_wcd.hfBufferFont, 0 );

	ShowWindow( s_wcd.hWnd, SW_SHOWDEFAULT);
	UpdateWindow( s_wcd.hWnd );
	SetForegroundWindow( s_wcd.hWnd );
	SetFocus( s_wcd.hwndInputLine );

	// safe as the main thread is waiting on this function
	History_Clear( &s_wcd.history, 0 );

	s_wcd.visLevel = 1;
}


static void SysConThread( thread_t* thread )
{
	WIN_SetThreadName( L"Console window thread" );
	PROF_InitThread( "Console window" );
	// no thread priority change here

	SCT_CreateConsole();
	if ( s_wcd.hWnd == NULL )
	{
		goto clean_up;
	}
	SetEvent( thread->initDoneEvent );

	MSG msg;
	while ( !thread->stopRequested )
	{
		windowCommandBuffer_t& cmdBuffer = g_wv.mainCmdBuffer;
		stringBuffer_t& stringBuffer = g_wv.mainCmdStringBuffer;
		ringBufferIter_t iter;
		WIN_BeginReading( &iter, &cmdBuffer, &stringBuffer );
		for ( uint64_t i = iter.begin; i < iter.end; i++ )
		{
			const windowCommand_t& command = cmdBuffer.commands[i % ARRAY_LEN( cmdBuffer.commands )];
			if ( command.type == WCMD_APPEND_LINE )
			{
				const char* const string = stringBuffer.data + command.userData % (uint64_t)ARRAY_LEN( stringBuffer.data );
				SendMessage( s_wcd.hwndBuffer, EM_LINESCROLL, 0, 0xFFFF );
				SendMessage( s_wcd.hwndBuffer, EM_SCROLLCARET, 0, 0 );
				SendMessage( s_wcd.hwndBuffer, EM_REPLACESEL, 0, (LPARAM)string );
				stringBuffer.readIndex = command.userData + (uint64_t)command.dataLength + 1;
			}
			else if ( command.type == WCMD_SET_ERROR_TEXT && s_wcd.hwndErrorBox == NULL )
			{
				s_wcd.hwndErrorBox = CreateWindow(
					"static", NULL, WS_CHILD | WS_VISIBLE | SS_SUNKEN,
					6, 5, 526, 30, s_wcd.hWnd, (HMENU)ERRORBOX_ID, g_wv.hInstance, NULL );
				SendMessage( s_wcd.hwndErrorBox, WM_SETFONT, (WPARAM)s_wcd.hfBufferFont, 0 );
				SetWindowText( s_wcd.hwndErrorBox, s_wcd.errorString );

				if ( s_wcd.hwndInputLine != NULL )
				{
					DestroyWindow( s_wcd.hwndInputLine );
					s_wcd.hwndInputLine = NULL;
				}
			}
		}
		WIN_EndReading( &iter );

		if ( !PeekMessage( &msg, s_wcd.hWnd, 0, 0, PM_NOREMOVE ) )
		{
			continue;
		}

		const BOOL result = GetMessage( &msg, s_wcd.hWnd, 0, 0 );
		if ( result == 0 || msg.message == WM_QUIT )
		{
			thread->exitedEarly = qtrue;
			break;
		}
		if ( result == -1 )
		{
			continue;
		}

		TranslateMessage( &msg );
		DispatchMessage( &msg );
	}

clean_up:
	if ( s_wcd.hWnd )
	{
		ShowWindow( s_wcd.hWnd, SW_HIDE );
		DestroyWindow( s_wcd.hWnd );
		s_wcd.hWnd = NULL;
	}
	PROF_ShutDownThread();
}


void WIN_CreateConsole()
{
	WIN_CreateThread( &s_wcd.thread, &SysConThread );
}


void WIN_DestroyConsole( qbool waitForUser )
{
	WIN_DestroyThread( &s_wcd.thread, !waitForUser );
}


void Sys_ShowConsole( int visLevel, qbool quitOnClose )
{
	s_wcd.quitOnClose = quitOnClose;

	if ( visLevel == s_wcd.visLevel )
	{
		return;
	}

	s_wcd.visLevel = visLevel;

	if ( !s_wcd.hWnd )
		return;

	switch ( visLevel )
	{
	case 0:
		ShowWindow( s_wcd.hWnd, SW_HIDE );
		break;
	case 1:
		ShowWindow( s_wcd.hWnd, SW_SHOWNORMAL );
		PostMessage( s_wcd.hwndBuffer, EM_LINESCROLL, 0, 0xFFFF );
		break;
	case 2:
		ShowWindow( s_wcd.hWnd, SW_MINIMIZE );
		break;
	case 3:
		ShowWindow( s_wcd.hWnd, SW_SHOWNORMAL );
		PostMessage( s_wcd.hwndBuffer, EM_LINESCROLL, 0, 0xFFFF );
		SetForegroundWindow( s_wcd.hWnd );
		break;
	default:
		Sys_Error( "Invalid visLevel %d sent to Sys_ShowConsole\n", visLevel );
		break;
	}
}


const char* WIN_ConsoleInput()
{
	if ( s_wcd.consoleText[0] == 0 )
	{
		return NULL;
	}

	strcpy( s_wcd.returnedText, s_wcd.consoleText );
	s_wcd.consoleText[0] = 0;

	return s_wcd.returnedText;
}


void WIN_AppendConsoleText( const char *pMsg )
{
#define CONSOLE_BUFFER_SIZE		16384

	static char buffer[CONSOLE_BUFFER_SIZE*2];
	char *b = buffer;
	const char *msg;
	int bufLen;
	int i = 0;
	static unsigned long s_totalChars;

	// useful in case we fail to create the console
	if ( s_wcd.hWnd == NULL )
	{
		OutputDebugStringA( pMsg );
		return;
	}

	//
	// if the message is REALLY long, use just the last portion of it
	//
	if ( strlen( pMsg ) > CONSOLE_BUFFER_SIZE - 1 )
	{
		msg = pMsg + strlen( pMsg ) - CONSOLE_BUFFER_SIZE + 1;
	}
	else
	{
		msg = pMsg;
	}

	//
	// copy into an intermediate buffer
	//
	while ( msg[i] && ( ( b - buffer ) < (int)sizeof( buffer ) - 2 ) )
	{
		if ( msg[i] == '\n' && msg[i+1] == '\r' )
		{
			b[0] = '\r';
			b[1] = '\n';
			b += 2;
			i++;
		}
		else if ( msg[i] == '\r' )
		{
			b[0] = '\r';
			b[1] = '\n';
			b += 2;
		}
		else if ( msg[i] == '\n' )
		{
			b[0] = '\r';
			b[1] = '\n';
			b += 2;
		}
		else if ( Q_IsColorString( &msg[i] ) )
		{
			i++;
		}
		else
		{
			*b= msg[i];
			b++;
		}
		i++;
	}
	*b = '\0';
	bufLen = b - buffer;

	s_totalChars += bufLen;

	const uint32_t stringLength = (uint32_t)strlen( buffer );
	const uint64_t stringIndex = WIN_PushString( &g_wv.mainCmdStringBuffer, buffer, stringLength );
	WIN_PushWindowCommand( &g_wv.mainCmdBuffer, WCMD_APPEND_LINE, stringIndex, stringLength );
}


void Sys_SetErrorText( const char *buf )
{
	Q_strncpyz( s_wcd.errorString, buf, sizeof( s_wcd.errorString ) );
	WIN_PushWindowCommand( &g_wv.mainCmdBuffer, WCMD_SET_ERROR_TEXT );
}


void Sys_LoadHistory()
{
#ifdef DEDICATED
	History_LoadFromFile( &s_wcd.history );
#else
	History_LoadFromFile( &g_history );
#endif
}


void Sys_SaveHistory()
{
#ifdef DEDICATED
	History_SaveToFile( &s_wcd.history );
#else
	History_SaveToFile( &g_history );
#endif
}


void WIN_ProcessConsoleWindowEvents()
{
	// process requests blocking the SCT first
	switch ( s_wcd.requestedCommand )
	{
		case SYSCONCMD_AUTO_COMPLETE:
			Field_AutoComplete( &s_wcd.inputField, qfalse );
			s_wcd.requestedCommand = SYSCONCMD_NONE;
			break;

		case SYSCONCMD_GET_PREV_CMD:
			History_GetPreviousCommand( &s_wcd.requestedField, &s_wcd.history );
			s_wcd.requestedCommand = SYSCONCMD_NONE;
			break;

		case SYSCONCMD_GET_NEXT_CMD:
			History_GetNextCommand( &s_wcd.requestedField, &s_wcd.history, 0 );
			s_wcd.requestedCommand = SYSCONCMD_NONE;
			break;

		default:
			break;
	}

	windowCommandBuffer_t& cmdBuffer = g_wv.conCmdBuffer;
	stringBuffer_t& stringBuffer = g_wv.conCmdStringBuffer;
	ringBufferIter_t iter;
	WIN_BeginReading( &iter, &cmdBuffer, &stringBuffer );
	for ( uint64_t i = iter.begin; i < iter.end; i++ )
	{
		const windowCommand_t* const command = &cmdBuffer.commands[i % ARRAY_LEN( cmdBuffer.commands )];
		MT_ProcessSysconWindowCommand( command );
	}
	WIN_EndReading( &iter );
}
