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

#include "../client/client.h"
#include "win_local.h"
#include "win_help.h"


static cvar_t* in_noGrab;


static void GetMouseClipRect( RECT* clip, const RECT* client )
{
	if ( g_wv.rawInput ) {
		// when passing the window's client area in desktop coordinates to ClipCursor,
		// it is *still* possible to click outside the window (on Windows 7 at least)
		POINT center = { ( client->left + client->right ) / 2, ( client->top + client->bottom ) / 2 };
		MapWindowPoints( g_wv.hWnd, HWND_DESKTOP, &center, 1 );
		*clip = { center.x - 1, center.y - 1, center.x + 1, center.y + 1 };
	} else {
		const int border = 16; // a little safety net since Windows doesn't handle cursor clip rectangles perfectly right
		POINT endPoints[2] = { { client->left, client->top }, { client->right, client->bottom } };
		MapWindowPoints( g_wv.hWnd, HWND_DESKTOP, endPoints, 2 );
		*clip = { endPoints[0].x + border, endPoints[0].y + border, endPoints[1].x - 2 * border, endPoints[1].y - 2 * border };
	}
}


static void IN_StartupKBM()
{
	g_wv.mouseSettingsSet = qfalse;

	cvar_t* in_raw = Cvar_Get( "in_raw", "1", CVAR_ARCHIVE | CVAR_LATCH );
	Cvar_SetRange( "in_raw", CVART_BOOL, NULL, NULL );
	Cvar_SetHelp( "in_raw", help_in_raw );
	in_raw->modified = qfalse;

	in_noGrab = Cvar_Get( "in_noGrab", "0", 0 );
	Cvar_SetRange( "in_noGrab", CVART_BOOL, NULL, NULL );
	Cvar_SetHelp( "in_noGrab", "disables input grabbing" );

	if ( in_raw->integer != 0 && IN_StartupRawKBM() ) {
		g_wv.rawInput = qtrue;
		Com_Printf( "Using raw keyboard/mouse input\n" );
	} else {
		g_wv.rawInput = qfalse;
		Com_Printf( "Using Win32 keyboard/mouse input\n" );
	}
}


static void IN_ShutdownKBM()
{
	if ( g_wv.rawInput )
		IN_ShutdownRawKBM();
}


void WIN_ProcessInputEvents( inputBuffer_t* buffer )
{
	int dx = 0;
	int dy = 0;
	int timestamp = 0;
	ringBufferIter_t iter;
	WIN_BeginReading( &iter, buffer );
	for ( uint64_t i = iter.begin; i < iter.end; i++ ) {
		const inputEvent_t& evt = buffer->inputs[i % ARRAY_LEN( buffer->inputs )];
		if ( evt.event == SE_MOUSE ) {
			dx += evt.arg1;
			dy += evt.arg2;
			timestamp = evt.timestamp;
		} else {
#if 0
			// We could merge only consecutive mouse moves but it would serve no purpose as
			// any ordering would be lost in the client frame's generated usercmd_t anyway.
			// It would only lead to more processing and accuracy loss when computing the angles.
			// Generating more than 1 usercmd_t per frame is not on the cards.
			if ( dx != 0 || dy != 0 ) {
				WIN_QueEvent( timestamp, SE_MOUSE, dx, dy, 0, NULL );
				dx = 0;
				dy = 0;
			}
#endif
			WIN_QueEvent( evt.timestamp, (sysEventType_t)evt.event, evt.arg1, evt.arg2, 0, NULL );
		}
	}
	if ( dx != 0 || dy != 0 ) {
		WIN_QueEvent( timestamp, SE_MOUSE, dx, dy, 0, NULL );
	}
	WIN_EndReading( &iter );
}


void Sys_ProcessKeyboardAndMouse()
{
	if ( g_wv.rawInput )
		WIN_ProcessInputEvents( &g_wv.rawInputBuffer );

	// legacy inputs include WM_CHAR events, which are always needed
	WIN_ProcessInputEvents( &g_wv.legacyInputBuffer );
}


void Sys_InitInput()
{
	if ( g_wv.inputInitialized )
		return;

	QSUBSYSTEM_INIT_START( "Input" );
	IN_StartupKBM();
	IN_StartupHotKey( qtrue );
	QSUBSYSTEM_INIT_DONE( "Input" );

	g_wv.inputInitialized = qtrue;
}


void Sys_ShutdownInput()
{
	if ( !g_wv.inputInitialized )
		return;

	g_wv.inputInitialized = qfalse;

	IN_Activate( qfalse );
	IN_ShutdownKBM();
	IN_ShutDownHotKey();
}


static void IN_SetCursorSettings( qbool active )
{
	// ShowCursor only seems to work on the window's thread,
	// hence why I post a message to the main window to do the toggle
	if ( active ) {
		PostMessage( g_wv.hWnd, WM_SETCURSORVIS, 0, 0 );
		SetCapture( g_wv.hWnd );
		RECT clientRect;
		GetClientRect( g_wv.hWnd, &clientRect );
		RECT clipRect;
		GetMouseClipRect( &clipRect, &clientRect );
		ClipCursor( &clipRect );
	} else {
		PostMessage( g_wv.hWnd, WM_SETCURSORVIS, 1, 0 );
		ClipCursor( NULL );
		ReleaseCapture();
	}
}


#if 0
static qbool IsCursorVisible()
{
	CURSORINFO info;
	info.cbSize = sizeof( info );
	GetCursorInfo( &info );
	
	return ( info.flags & CURSOR_SHOWING ) != 0;
}
#endif


// called when the window gains or loses focus or changes in some way
// the window may have been destroyed and recreated between a deactivate and an activate
void IN_Activate( qbool active )
{
	if ( !g_wv.mouseSettingsSet || active != g_wv.mouseActive ) {
		IN_SetCursorSettings( active );
		g_wv.mouseActive = active;
		g_wv.mouseSettingsSet = qtrue;
	}
}


static qbool IN_ShouldBeActive()
{
	// @TODO: move most of this out so shared client code handles this once

	if ( in_noGrab && in_noGrab->integer )
		return qfalse;

	if ( Cvar_VariableIntegerValue( "r_debugInput" ) )
		return qfalse;

	const qbool isConsoleDown = ( cls.keyCatchers & KEYCATCH_CONSOLE ) != 0;
	if ( g_wv.monitorCount >= 2 && isConsoleDown )
		return qfalse;

	if ( !g_wv.activeApp )
		return qfalse;

	return !isConsoleDown || !!Cvar_VariableIntegerValue( "r_fullscreen" );
}


// called every frame, even if not generating commands
void IN_Frame()
{
	PROF_DurationScope();

	// lazily initialize if needed
	if ( !com_dedicated->integer && !g_wv.inputInitialized )
		Sys_InitInput();

	IN_UpdateHotKey();
	IN_Activate( IN_ShouldBeActive() );
}
