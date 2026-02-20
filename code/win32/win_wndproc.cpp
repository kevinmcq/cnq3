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
// main window event handling
// MWT: Main Window Thread
// MT : Main Thread

#include "../client/client.h"
#include "win_local.h"


static cvar_t*	vid_xpos;		// X coordinate of window position
static cvar_t*	vid_ypos;		// Y coordinate of window position
static cvar_t*	in_qwerty;		// forces the QWERTY layout for key bindings
cvar_t*			r_fullscreen;

static int s_windowCenterX;
static int s_windowCenterY;


static void MT_AppActivate( BOOL fActive, BOOL fMinimized )
{
	const qbool active = !!fActive && !fMinimized;

	if ( r_fullscreen->integer )
		SetWindowPos( g_wv.hWnd, active ? HWND_TOPMOST : HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE );

	Key_ClearStates();

	// we don't want to act like we're active if we're minimized
	g_wv.activeApp = active;
}


#if CNQ3_DEBUG_KEYPRESS
static const char* GetKeyName( int q3key )
{
	switch ( q3key )
	{
		case K_TAB: return "TAB";
		case K_ENTER: return "ENTER";
		case K_ESCAPE: return "ESCAPE";
		case K_SPACE: return "SPACE";
		case K_BACKSPACE: return "BACKSPACE";
		case K_COMMAND: return "COMMAND";
		case K_CAPSLOCK: return "CAPSLOCK";
		case K_POWER: return "POWER";
		case K_PAUSE: return "PAUSE";
		case K_UPARROW: return "UPARROW";
		case K_DOWNARROW: return "DOWNARROW";
		case K_LEFTARROW: return "LEFTARROW";
		case K_RIGHTARROW: return "RIGHTARROW";
		case K_ALT: return "ALT";
		case K_CTRL: return "CTRL";
		case K_SHIFT: return "SHIFT";
		case K_INS: return "INS";
		case K_DEL: return "DEL";
		case K_PGDN: return "PGDN";
		case K_PGUP: return "PGUP";
		case K_HOME: return "HOME";
		case K_END: return "END";
		case K_F1: return "F1";
		case K_F2: return "F2";
		case K_F3: return "F3";
		case K_F4: return "F4";
		case K_F5: return "F5";
		case K_F6: return "F6";
		case K_F7: return "F7";
		case K_F8: return "F8";
		case K_F9: return "F9";
		case K_F10: return "F10";
		case K_F11: return "F11";
		case K_F12: return "F12";
		case K_F13: return "F13";
		case K_F14: return "F14";
		case K_F15: return "F15";
		case K_KP_HOME: return "KP_HOME";
		case K_KP_UPARROW: return "KP_UPARROW";
		case K_KP_PGUP: return "KP_PGUP";
		case K_KP_LEFTARROW: return "KP_LEFTARROW";
		case K_KP_5: return "KP_5";
		case K_KP_RIGHTARROW: return "KP_RIGHTARROW";
		case K_KP_END: return "KP_END";
		case K_KP_DOWNARROW: return "KP_DOWNARROW";
		case K_KP_PGDN: return "KP_PGDN";
		case K_KP_ENTER: return "KP_ENTER";
		case K_KP_INS: return "KP_INS";
		case K_KP_DEL: return "KP_DEL";
		case K_KP_SLASH: return "KP_SLASH";
		case K_KP_MINUS: return "KP_MINUS";
		case K_KP_PLUS: return "KP_PLUS";
		case K_KP_NUMLOCK: return "KP_NUMLOCK";
		case K_KP_STAR: return "KP_STAR";
		case K_KP_EQUALS: return "KP_EQUALS";
		case K_MOUSE1: return "MOUSE1";
		case K_MOUSE2: return "MOUSE2";
		case K_MOUSE3: return "MOUSE3";
		case K_MOUSE4: return "MOUSE4";
		case K_MOUSE5: return "MOUSE5";
		case K_MWHEELDOWN: return "MWHEELDOWN";
		case K_MWHEELUP: return "MWHEELUP";
		case K_JOY1: return "JOY1";
		case K_JOY2: return "JOY2";
		case K_JOY3: return "JOY3";
		case K_JOY4: return "JOY4";
		case K_JOY5: return "JOY5";
		case K_JOY6: return "JOY6";
		case K_JOY7: return "JOY7";
		case K_JOY8: return "JOY8";
		case K_JOY9: return "JOY9";
		case K_JOY10: return "JOY10";
		case K_JOY11: return "JOY11";
		case K_JOY12: return "JOY12";
		case K_JOY13: return "JOY13";
		case K_JOY14: return "JOY14";
		case K_JOY15: return "JOY15";
		case K_JOY16: return "JOY16";
		case K_JOY17: return "JOY17";
		case K_JOY18: return "JOY18";
		case K_JOY19: return "JOY19";
		case K_JOY20: return "JOY20";
		case K_JOY21: return "JOY21";
		case K_JOY22: return "JOY22";
		case K_JOY23: return "JOY23";
		case K_JOY24: return "JOY24";
		case K_JOY25: return "JOY25";
		case K_JOY26: return "JOY26";
		case K_JOY27: return "JOY27";
		case K_JOY28: return "JOY28";
		case K_JOY29: return "JOY29";
		case K_JOY30: return "JOY30";
		case K_JOY31: return "JOY31";
		case K_JOY32: return "JOY32";
		case K_AUX1: return "AUX1";
		case K_AUX2: return "AUX2";
		case K_AUX3: return "AUX3";
		case K_AUX4: return "AUX4";
		case K_AUX5: return "AUX5";
		case K_AUX6: return "AUX6";
		case K_AUX7: return "AUX7";
		case K_AUX8: return "AUX8";
		case K_AUX9: return "AUX9";
		case K_AUX10: return "AUX10";
		case K_AUX11: return "AUX11";
		case K_AUX12: return "AUX12";
		case K_AUX13: return "AUX13";
		case K_AUX14: return "AUX14";
		case K_AUX15: return "AUX15";
		case K_AUX16: return "AUX16";
		case K_MOUSE6: return "MOUSE6";
		case K_MOUSE7: return "MOUSE7";
		case K_MOUSE8: return "MOUSE8";
		case K_MOUSE9: return "MOUSE9";
		case K_WIN: return "WIN";
		case K_MENU: return "MENU";
		case K_BACKSLASH: return "BACKSLASH";
		case K_F16: return "F16";
		case K_F17: return "F17";
		case K_F18: return "F18";
		case K_F19: return "F19";
		case K_F20: return "F20";
		case K_F21: return "F21";
		case K_F22: return "F22";
		case K_F23: return "F23";
		case K_F24: return "F24";
		default: return "???";
	}
}
#endif


static const byte s_scantokey[128] =
{
//  0            1       2           3            4        5             6            7 
//  8            9       A           B            C        D             E            F 
	0  ,         27,     '1',        '2',         '3',     '4',          '5',         '6',      // 0
	'7',         '8',    '9',        '0',         '-',     '=',          K_BACKSPACE, 9,        // 0 
	'q',         'w',    'e',        'r',         't',     'y',          'u',         'i',      // 1
	'o',         'p',    '[',        ']',         13,      K_CTRL,       'a',         's',      // 1 
	'd',         'f',    'g',        'h',         'j',     'k',          'l',         ';',      // 2
	'\'',        '`',    K_SHIFT,    '\\',        'z',     'x',          'c',         'v',      // 2 
	'b',         'n',    'm',        ',',         '.',     '/',          K_SHIFT,     '*',      // 3
	K_ALT,       ' ',    K_CAPSLOCK, K_F1,        K_F2,    K_F3,         K_F4,        K_F5,     // 3 
	K_F6,        K_F7,   K_F8,       K_F9,        K_F10,   K_PAUSE,      0,           K_HOME,   // 4
	K_UPARROW,   K_PGUP, K_KP_MINUS, K_LEFTARROW, K_KP_5,  K_RIGHTARROW, K_KP_PLUS,   K_END,    // 4 
	K_DOWNARROW, K_PGDN, K_INS,      K_DEL,       0,       0,            0,           K_F11,    // 5
	K_F12,       0,      0,          0,           0,       0,            0,           0,        // 5
	0,           0,      0,          0,           0,       0,            0,           0,        // 6
	0,           0,      0,          0,           0,       0,            0,           0,        // 6 
	0,           0,      0,          0,           0,       0,            0,           0,        // 7
	0,           0,      0,          0,           0,       0,            0,           0         // 7 
};
static byte s_winVKeyToQ3Key[256];
static qbool s_keyTableValid = qfalse;


static void InitKeyMap()
{
	if ( s_keyTableValid )
	{
		return;
	}

	for ( int c = '0'; c <= '9'; c++ )
	{
		s_winVKeyToQ3Key[c] = c;
	}

	for ( int c = 'A'; c <= 'Z'; c++ )
	{
		s_winVKeyToQ3Key[c] = c + 32;
	}

	struct keyMap_t
	{
		byte winKey;
		byte quakeKey;
	};

#define KEY(WinKey, QuakeKey) { WinKey, QuakeKey }
	static const keyMap_t keys[] =
	{
		KEY(VK_TAB, K_TAB),
		KEY(VK_RETURN, K_ENTER),
		KEY(VK_ESCAPE, K_ESCAPE),
		KEY(VK_SPACE, K_SPACE),
		KEY(VK_BACK, K_BACKSPACE),
		KEY(VK_CAPITAL, K_CAPSLOCK),
		KEY(VK_PAUSE, K_PAUSE),
		KEY(VK_UP, K_UPARROW),
		KEY(VK_DOWN, K_DOWNARROW),
		KEY(VK_LEFT, K_LEFTARROW),
		KEY(VK_RIGHT, K_RIGHTARROW),
		KEY(VK_MENU, K_ALT),
		KEY(VK_CONTROL, K_CTRL),
		KEY(VK_SHIFT, K_SHIFT),
		KEY(VK_INSERT, K_INS),
		KEY(VK_DELETE, K_DEL),
		KEY(VK_NEXT, K_PGDN),
		KEY(VK_PRIOR, K_PGUP),
		KEY(VK_HOME, K_HOME),
		KEY(VK_END, K_END),
		KEY(VK_F1, K_F1),
		KEY(VK_F2, K_F2),
		KEY(VK_F3, K_F3),
		KEY(VK_F4, K_F4),
		KEY(VK_F5, K_F5),
		KEY(VK_F6, K_F6),
		KEY(VK_F7, K_F7),
		KEY(VK_F8, K_F8),
		KEY(VK_F9, K_F9),
		KEY(VK_F10, K_F10),
		KEY(VK_F11, K_F11),
		KEY(VK_F12, K_F12),
		KEY(VK_F13, K_F13),
		KEY(VK_F14, K_F14),
		KEY(VK_F15, K_F15),
		KEY(VK_NUMPAD7, K_KP_HOME),
		KEY(VK_NUMPAD8, K_KP_UPARROW),
		KEY(VK_NUMPAD9, K_KP_PGUP),
		KEY(VK_NUMPAD4, K_KP_LEFTARROW),
		KEY(VK_NUMPAD5, K_KP_5),
		KEY(VK_NUMPAD6, K_KP_RIGHTARROW),
		KEY(VK_NUMPAD1, K_KP_END),
		KEY(VK_NUMPAD2, K_KP_DOWNARROW),
		KEY(VK_NUMPAD3, K_KP_PGDN),
		KEY(VK_NUMPAD0, K_KP_INS),
		KEY(VK_NUMLOCK, K_KP_DEL),
		KEY(VK_DIVIDE, K_KP_SLASH),
		KEY(VK_SUBTRACT, K_KP_MINUS),
		KEY(VK_ADD, K_KP_PLUS),
		KEY(VK_DECIMAL, K_KP_NUMLOCK),
		KEY(VK_MULTIPLY, K_KP_STAR),
		KEY(VK_LBUTTON, K_MOUSE1),
		KEY(VK_RBUTTON, K_MOUSE2),
		KEY(VK_MBUTTON, K_MOUSE3),
		KEY(VK_XBUTTON1, K_MOUSE4),
		KEY(VK_XBUTTON2, K_MOUSE5),
		KEY(VK_F16, K_F16),
		KEY(VK_F17, K_F17),
		KEY(VK_F18, K_F18),
		KEY(VK_F19, K_F19),
		KEY(VK_F20, K_F20),
		KEY(VK_F21, K_F21),
		KEY(VK_F22, K_F22),
		KEY(VK_F23, K_F23),
		KEY(VK_F24, K_F24)
#if 0 // not handled
		K_COMMAND
		K_POWER
		K_BACKSLASH
		K_MOUSE6
		K_MOUSE7
		K_MOUSE8
		K_MOUSE9
		K_KP_ENTER
		K_KP_EQUALS
		K_WIN
		K_MENU
#endif
	};
#undef KEY

	for ( int i = 0; i < ARRAY_LEN( keys ); i++ )
	{
		const byte winKey = keys[i].winKey;
		const byte quakeKey = keys[i].quakeKey;
		s_winVKeyToQ3Key[winKey] = quakeKey;
	}

	s_keyTableValid = qtrue;
}


int IN_GetQuakeKey( int vkCode, int scanCode, qbool isExtended )
{
	// this is needed for the in_qwerty 1 case
	// the K_F13 to K_F24 values are *not* contiguous for mod compatibility reasons
	switch ( vkCode )
	{
		case VK_F13: return K_F13;
		case VK_F14: return K_F14;
		case VK_F15: return K_F15;
		case VK_F16: return K_F16;
		case VK_F17: return K_F17;
		case VK_F18: return K_F18;
		case VK_F19: return K_F19;
		case VK_F20: return K_F20;
		case VK_F21: return K_F21;
		case VK_F22: return K_F22;
		case VK_F23: return K_F23;
		case VK_F24: return K_F24;
		default: break;
	}

#if CNQ3_DEBUG_KEYPRESS
	char keyName[256];
	const int lParam = ( ( scanCode & 0x7F ) << 16 ) | ( isExtended ? ( 1 << 24 ) : 0 );
	if ( GetKeyNameTextA( (LONG)lParam, keyName, (int)sizeof( keyName ) ) > 0 )
	{
		Sys_DebugPrintf( "Win32 key: Scan: 0x%02X | VK: 0x%02X | Name: %s\n", scanCode, vkCode, keyName );
	}
#endif

	const qbool qwerty = in_qwerty != NULL && in_qwerty->integer != 0;
	if ( !qwerty && vkCode < ARRAY_LEN( s_winVKeyToQ3Key ) )
	{
		const int q3key = s_winVKeyToQ3Key[vkCode];
		if ( q3key > 0 )
		{
#if CNQ3_DEBUG_KEYPRESS
			Sys_DebugPrintf( "Mapped key: Win32 %d -> Q3 %d (%c, %s)\n",
				vkCode, q3key, (char)q3key, GetKeyName(q3key) );
#endif
			return q3key;
		}
	}

	if ( (size_t)scanCode >= ARRAY_LEN( s_scantokey ) )
		return 0; // unsupported scan code -> return invalid key

	const int result = s_scantokey[scanCode];

	if ( !isExtended )
	{
		switch ( result )
		{
			case K_HOME: return K_KP_HOME;
			case K_UPARROW: return K_KP_UPARROW;
			case K_PGUP: return K_KP_PGUP;
			case K_LEFTARROW: return K_KP_LEFTARROW;
			case K_RIGHTARROW: return K_KP_RIGHTARROW;
			case K_END: return K_KP_END;
			case K_DOWNARROW: return K_KP_DOWNARROW;
			case K_PGDN: return K_KP_PGDN;
			case K_INS: return K_KP_INS;
			case K_DEL: return K_KP_DEL;
			case '*': return K_KP_STAR;
			case 0x00: return K_BACKSLASH;
			default: return result;
		}
	}
	else
	{
		switch ( result )
		{
			case K_PAUSE: return K_KP_NUMLOCK;
			case 0x0D: return K_KP_ENTER;
			case 0x2F: return K_KP_SLASH;
			case 0xAF: return K_KP_PLUS;
			default: return result;
		}
	}
}


static int MWT_MapKey( WPARAM wParam, LPARAM lParam )
{
	const int vkCode = (int)wParam;
	const int scanCode = ( (int)lParam >> 16 ) & 255;
	const qbool isExtended = ( (int)lParam & ( 1 << 24 ) ) != 0;

	return IN_GetQuakeKey( vkCode, scanCode, isExtended );
}


#if CNQ3_PROFILER
static const char* GetWindowMessageName( int id )
{
	switch ( id )
	{
		case 0x0000: return "WM_NULL";
		case 0x0001: return "WM_CREATE";
		case 0x0002: return "WM_DESTROY";
		case 0x0003: return "WM_MOVE";
		case 0x0005: return "WM_SIZE";
		case 0x0006: return "WM_ACTIVATE";
		case 0x0007: return "WM_SETFOCUS";
		case 0x0008: return "WM_KILLFOCUS";
		case 0x000a: return "WM_ENABLE";
		case 0x000b: return "WM_SETREDRAW";
		case 0x000c: return "WM_SETTEXT";
		case 0x000d: return "WM_GETTEXT";
		case 0x000e: return "WM_GETTEXTLENGTH";
		case 0x000f: return "WM_PAINT";
		case 0x0010: return "WM_CLOSE";
		case 0x0011: return "WM_QUERYENDSESSION";
		case 0x0012: return "WM_QUIT";
		case 0x0013: return "WM_QUERYOPEN";
		case 0x0014: return "WM_ERASEBKGND";
		case 0x0015: return "WM_SYSCOLORCHANGE";
		case 0x0016: return "WM_ENDSESSION";
		case 0x0018: return "WM_SHOWWINDOW";
		case 0x0019: return "WM_CTLCOLOR";
		case 0x001a: return "WM_WININICHANGE";
		case 0x001b: return "WM_DEVMODECHANGE";
		case 0x001c: return "WM_ACTIVATEAPP";
		case 0x001d: return "WM_FONTCHANGE";
		case 0x001e: return "WM_TIMECHANGE";
		case 0x001f: return "WM_CANCELMODE";
		case 0x0020: return "WM_SETCURSOR";
		case 0x0021: return "WM_MOUSEACTIVATE";
		case 0x0022: return "WM_CHILDACTIVATE";
		case 0x0023: return "WM_QUEUESYNC";
		case 0x0024: return "WM_GETMINMAXINFO";
		case 0x0026: return "WM_PAINTICON";
		case 0x0027: return "WM_ICONERASEBKGND";
		case 0x0028: return "WM_NEXTDLGCTL";
		case 0x002a: return "WM_SPOOLERSTATUS";
		case 0x002b: return "WM_DRAWITEM";
		case 0x002c: return "WM_MEASUREITEM";
		case 0x002d: return "WM_DELETEITEM";
		case 0x002e: return "WM_VKEYTOITEM";
		case 0x002f: return "WM_CHARTOITEM";
		case 0x0030: return "WM_SETFONT";
		case 0x0031: return "WM_GETFONT";
		case 0x0032: return "WM_SETHOTKEY";
		case 0x0033: return "WM_GETHOTKEY";
		case 0x0037: return "WM_QUERYDRAGICON";
		case 0x0039: return "WM_COMPAREITEM";
		case 0x003d: return "WM_GETOBJECT";
		case 0x0041: return "WM_COMPACTING";
		case 0x0044: return "WM_COMMNOTIFY";
		case 0x0046: return "WM_WINDOWPOSCHANGING";
		case 0x0047: return "WM_WINDOWPOSCHANGED";
		case 0x0048: return "WM_POWER";
		case 0x0049: return "WM_COPYGLOBALDATA";
		case 0x004a: return "WM_COPYDATA";
		case 0x004b: return "WM_CANCELJOURNAL";
		case 0x004e: return "WM_NOTIFY";
		case 0x0050: return "WM_INPUTLANGCHANGEREQUEST";
		case 0x0051: return "WM_INPUTLANGCHANGE";
		case 0x0052: return "WM_TCARD";
		case 0x0053: return "WM_HELP";
		case 0x0054: return "WM_USERCHANGED";
		case 0x0055: return "WM_NOTIFYFORMAT";
		case 0x007b: return "WM_CONTEXTMENU";
		case 0x007c: return "WM_STYLECHANGING";
		case 0x007d: return "WM_STYLECHANGED";
		case 0x007e: return "WM_DISPLAYCHANGE";
		case 0x007f: return "WM_GETICON";
		case 0x0080: return "WM_SETICON";
		case 0x0081: return "WM_NCCREATE";
		case 0x0082: return "WM_NCDESTROY";
		case 0x0083: return "WM_NCCALCSIZE";
		case 0x0084: return "WM_NCHITTEST";
		case 0x0085: return "WM_NCPAINT";
		case 0x0086: return "WM_NCACTIVATE";
		case 0x0087: return "WM_GETDLGCODE";
		case 0x0088: return "WM_SYNCPAINT";
		case 0x00a0: return "WM_NCMOUSEMOVE";
		case 0x00a1: return "WM_NCLBUTTONDOWN";
		case 0x00a2: return "WM_NCLBUTTONUP";
		case 0x00a3: return "WM_NCLBUTTONDBLCLK";
		case 0x00a4: return "WM_NCRBUTTONDOWN";
		case 0x00a5: return "WM_NCRBUTTONUP";
		case 0x00a6: return "WM_NCRBUTTONDBLCLK";
		case 0x00a7: return "WM_NCMBUTTONDOWN";
		case 0x00a8: return "WM_NCMBUTTONUP";
		case 0x00a9: return "WM_NCMBUTTONDBLCLK";
		case 0x00ab: return "WM_NCXBUTTONDOWN";
		case 0x00ac: return "WM_NCXBUTTONUP";
		case 0x00ad: return "WM_NCXBUTTONDBLCLK";
		case 0x00b0: return "EM_GETSEL";
		case 0x00b1: return "EM_SETSEL";
		case 0x00b2: return "EM_GETRECT";
		case 0x00b3: return "EM_SETRECT";
		case 0x00b4: return "EM_SETRECTNP";
		case 0x00b5: return "EM_SCROLL";
		case 0x00b6: return "EM_LINESCROLL";
		case 0x00b7: return "EM_SCROLLCARET";
		case 0x00b8: return "EM_GETMODIFY";
		case 0x00b9: return "EM_SETMODIFY";
		case 0x00ba: return "EM_GETLINECOUNT";
		case 0x00bb: return "EM_LINEINDEX";
		case 0x00bc: return "EM_SETHANDLE";
		case 0x00bd: return "EM_GETHANDLE";
		case 0x00be: return "EM_GETTHUMB";
		case 0x00c1: return "EM_LINELENGTH";
		case 0x00c2: return "EM_REPLACESEL";
		case 0x00c3: return "EM_SETFONT";
		case 0x00c4: return "EM_GETLINE";
		case 0x00c5: return "EM_SETLIMITTEXT";
		case 0x00c6: return "EM_CANUNDO";
		case 0x00c7: return "EM_UNDO";
		case 0x00c8: return "EM_FMTLINES";
		case 0x00c9: return "EM_LINEFROMCHAR";
		case 0x00ca: return "EM_SETWORDBREAK";
		case 0x00cb: return "EM_SETTABSTOPS";
		case 0x00cc: return "EM_SETPASSWORDCHAR";
		case 0x00cd: return "EM_EMPTYUNDOBUFFER";
		case 0x00ce: return "EM_GETFIRSTVISIBLELINE";
		case 0x00cf: return "EM_SETREADONLY";
		case 0x00d0: return "EM_SETWORDBREAKPROC";
		case 0x00d1: return "EM_GETWORDBREAKPROC";
		case 0x00d2: return "EM_GETPASSWORDCHAR";
		case 0x00d3: return "EM_SETMARGINS";
		case 0x00d4: return "EM_GETMARGINS";
		case 0x00d5: return "EM_GETLIMITTEXT";
		case 0x00d6: return "EM_POSFROMCHAR";
		case 0x00d7: return "EM_CHARFROMPOS";
		case 0x00d8: return "EM_SETIMESTATUS";
		case 0x00d9: return "EM_GETIMESTATUS";
		case 0x00e0: return "SBM_SETPOS";
		case 0x00e1: return "SBM_GETPOS";
		case 0x00e2: return "SBM_SETRANGE";
		case 0x00e3: return "SBM_GETRANGE";
		case 0x00e4: return "SBM_ENABLE_ARROWS";
		case 0x00e6: return "SBM_SETRANGEREDRAW";
		case 0x00e9: return "SBM_SETSCROLLINFO";
		case 0x00ea: return "SBM_GETSCROLLINFO";
		case 0x00eb: return "SBM_GETSCROLLBARINFO";
		case 0x00f0: return "BM_GETCHECK";
		case 0x00f1: return "BM_SETCHECK";
		case 0x00f2: return "BM_GETSTATE";
		case 0x00f3: return "BM_SETSTATE";
		case 0x00f4: return "BM_SETSTYLE";
		case 0x00f5: return "BM_CLICK";
		case 0x00f6: return "BM_GETIMAGE";
		case 0x00f7: return "BM_SETIMAGE";
		case 0x00f8: return "BM_SETDONTCLICK";
		case 0x00ff: return "WM_INPUT";
		case 0x0100: return "WM_KEYDOWN";
		case 0x0101: return "WM_KEYUP";
		case 0x0102: return "WM_CHAR";
		case 0x0103: return "WM_DEADCHAR";
		case 0x0104: return "WM_SYSKEYDOWN";
		case 0x0105: return "WM_SYSKEYUP";
		case 0x0106: return "WM_SYSCHAR";
		case 0x0107: return "WM_SYSDEADCHAR";
		case 0x0109: return "WM_UNICHAR|WM_KEYLAST|WM_WNT_CONVERTREQUESTEX";
		case 0x010a: return "WM_CONVERTREQUEST";
		case 0x010b: return "WM_CONVERTRESULT";
		case 0x010c: return "WM_INTERIM";
		case 0x010d: return "WM_IME_STARTCOMPOSITION";
		case 0x010e: return "WM_IME_ENDCOMPOSITION";
		case 0x010f: return "WM_IME_COMPOSITION";
		case 0x0110: return "WM_INITDIALOG";
		case 0x0111: return "WM_COMMAND";
		case 0x0112: return "WM_SYSCOMMAND";
		case 0x0113: return "WM_TIMER";
		case 0x0114: return "WM_HSCROLL";
		case 0x0115: return "WM_VSCROLL";
		case 0x0116: return "WM_INITMENU";
		case 0x0117: return "WM_INITMENUPOPUP";
		case 0x0118: return "WM_SYSTIMER";
		case 0x011f: return "WM_MENUSELECT";
		case 0x0120: return "WM_MENUCHAR";
		case 0x0121: return "WM_ENTERIDLE";
		case 0x0122: return "WM_MENURBUTTONUP";
		case 0x0123: return "WM_MENUDRAG";
		case 0x0124: return "WM_MENUGETOBJECT";
		case 0x0125: return "WM_UNINITMENUPOPUP";
		case 0x0126: return "WM_MENUCOMMAND";
		case 0x0127: return "WM_CHANGEUISTATE";
		case 0x0128: return "WM_UPDATEUISTATE";
		case 0x0129: return "WM_QUERYUISTATE";
		case 0x0131: return "WM_LBTRACKPOINT";
		case 0x0132: return "WM_CTLCOLORMSGBOX";
		case 0x0133: return "WM_CTLCOLOREDIT";
		case 0x0134: return "WM_CTLCOLORLISTBOX";
		case 0x0135: return "WM_CTLCOLORBTN";
		case 0x0136: return "WM_CTLCOLORDLG";
		case 0x0137: return "WM_CTLCOLORSCROLLBAR";
		case 0x0138: return "WM_CTLCOLORSTATIC";
		case 0x0140: return "CB_GETEDITSEL";
		case 0x0141: return "CB_LIMITTEXT";
		case 0x0142: return "CB_SETEDITSEL";
		case 0x0143: return "CB_ADDSTRING";
		case 0x0144: return "CB_DELETESTRING";
		case 0x0145: return "CB_DIR";
		case 0x0146: return "CB_GETCOUNT";
		case 0x0147: return "CB_GETCURSEL";
		case 0x0148: return "CB_GETLBTEXT";
		case 0x0149: return "CB_GETLBTEXTLEN";
		case 0x014a: return "CB_INSERTSTRING";
		case 0x014b: return "CB_RESETCONTENT";
		case 0x014c: return "CB_FINDSTRING";
		case 0x014d: return "CB_SELECTSTRING";
		case 0x014e: return "CB_SETCURSEL";
		case 0x014f: return "CB_SHOWDROPDOWN";
		case 0x0150: return "CB_GETITEMDATA";
		case 0x0151: return "CB_SETITEMDATA";
		case 0x0152: return "CB_GETDROPPEDCONTROLRECT";
		case 0x0153: return "CB_SETITEMHEIGHT";
		case 0x0154: return "CB_GETITEMHEIGHT";
		case 0x0155: return "CB_SETEXTENDEDUI";
		case 0x0156: return "CB_GETEXTENDEDUI";
		case 0x0157: return "CB_GETDROPPEDSTATE";
		case 0x0158: return "CB_FINDSTRINGEXACT";
		case 0x0159: return "CB_SETLOCALE";
		case 0x015a: return "CB_GETLOCALE";
		case 0x015b: return "CB_GETTOPINDEX";
		case 0x015c: return "CB_SETTOPINDEX";
		case 0x015d: return "CB_GETHORIZONTALEXTENT";
		case 0x015e: return "CB_SETHORIZONTALEXTENT";
		case 0x015f: return "CB_GETDROPPEDWIDTH";
		case 0x0160: return "CB_SETDROPPEDWIDTH";
		case 0x0161: return "CB_INITSTORAGE";
		case 0x0163: return "CB_MULTIPLEADDSTRING";
		case 0x0164: return "CB_GETCOMBOBOXINFO";
		case 0x0165: return "CB_MSGMAX";
		case 0x0200: return "WM_MOUSEMOVE";
		case 0x0201: return "WM_LBUTTONDOWN";
		case 0x0202: return "WM_LBUTTONUP";
		case 0x0203: return "WM_LBUTTONDBLCLK";
		case 0x0204: return "WM_RBUTTONDOWN";
		case 0x0205: return "WM_RBUTTONUP";
		case 0x0206: return "WM_RBUTTONDBLCLK";
		case 0x0207: return "WM_MBUTTONDOWN";
		case 0x0208: return "WM_MBUTTONUP";
		case 0x0209: return "WM_MBUTTONDBLCLK";
		case 0x020a: return "WM_MOUSEWHEEL";
		case 0x020b: return "WM_XBUTTONDOWN";
		case 0x020c: return "WM_XBUTTONUP";
		case 0x020d: return "WM_XBUTTONDBLCLK";
		case 0x020e: return "WM_MOUSEHWHEEL";
		case 0x0210: return "WM_PARENTNOTIFY";
		case 0x0211: return "WM_ENTERMENULOOP";
		case 0x0212: return "WM_EXITMENULOOP";
		case 0x0213: return "WM_NEXTMENU";
		case 0x0214: return "WM_SIZING";
		case 0x0215: return "WM_CAPTURECHANGED";
		case 0x0216: return "WM_MOVING";
		case 0x0218: return "WM_POWERBROADCAST";
		case 0x0219: return "WM_DEVICECHANGE";
		case 0x0220: return "WM_MDICREATE";
		case 0x0221: return "WM_MDIDESTROY";
		case 0x0222: return "WM_MDIACTIVATE";
		case 0x0223: return "WM_MDIRESTORE";
		case 0x0224: return "WM_MDINEXT";
		case 0x0225: return "WM_MDIMAXIMIZE";
		case 0x0226: return "WM_MDITILE";
		case 0x0227: return "WM_MDICASCADE";
		case 0x0228: return "WM_MDIICONARRANGE";
		case 0x0229: return "WM_MDIGETACTIVE";
		case 0x0230: return "WM_MDISETMENU";
		case 0x0231: return "WM_ENTERSIZEMOVE";
		case 0x0232: return "WM_EXITSIZEMOVE";
		case 0x0233: return "WM_DROPFILES";
		case 0x0234: return "WM_MDIREFRESHMENU";
		case 0x0280: return "WM_IME_REPORT";
		case 0x0281: return "WM_IME_SETCONTEXT";
		case 0x0282: return "WM_IME_NOTIFY";
		case 0x0283: return "WM_IME_CONTROL";
		case 0x0284: return "WM_IME_COMPOSITIONFULL";
		case 0x0285: return "WM_IME_SELECT";
		case 0x0286: return "WM_IME_CHAR";
		case 0x0288: return "WM_IME_REQUEST";
		case 0x0290: return "WM_IME_KEYDOWN";
		case 0x0291: return "WM_IME_KEYUP";
		case 0x02a0: return "WM_NCMOUSEHOVER";
		case 0x02a1: return "WM_MOUSEHOVER";
		case 0x02a2: return "WM_NCMOUSELEAVE";
		case 0x02a3: return "WM_MOUSELEAVE";
		case 0x02c0: return "WM_TABLET_DEFBASE";
		case 0x02c8: return "WM_TABLET_ADDED";
		case 0x02c9: return "WM_TABLET_DELETED";
		case 0x02cb: return "WM_TABLET_FLICK";
		case 0x02cc: return "WM_TABLET_QUERYSYSTEMGESTURESTATUS";
		case 0x02df: return "WM_TABLET_LAST";
		case 0x0300: return "WM_CUT";
		case 0x0301: return "WM_COPY";
		case 0x0302: return "WM_PASTE";
		case 0x0303: return "WM_CLEAR";
		case 0x0304: return "WM_UNDO";
		case 0x0305: return "WM_RENDERFORMAT";
		case 0x0306: return "WM_RENDERALLFORMATS";
		case 0x0307: return "WM_DESTROYCLIPBOARD";
		case 0x0308: return "WM_DRAWCLIPBOARD";
		case 0x0309: return "WM_PAINTCLIPBOARD";
		case 0x030a: return "WM_VSCROLLCLIPBOARD";
		case 0x030b: return "WM_SIZECLIPBOARD";
		case 0x030c: return "WM_ASKCBFORMATNAME";
		case 0x030d: return "WM_CHANGECBCHAIN";
		case 0x030e: return "WM_HSCROLLCLIPBOARD";
		case 0x030f: return "WM_QUERYNEWPALETTE";
		case 0x0310: return "WM_PALETTEISCHANGING";
		case 0x0311: return "WM_PALETTECHANGED";
		case 0x0312: return "WM_HOTKEY";
		case 0x0317: return "WM_PRINT";
		case 0x0318: return "WM_PRINTCLIENT";
		case 0x0319: return "WM_APPCOMMAND";
		case 0x0358: return "WM_HANDHELDFIRST";
		case 0x035f: return "WM_HANDHELDLAST";
		case 0x0360: return "WM_AFXFIRST";
		case 0x037f: return "WM_AFXLAST";
		case 0x0380: return "WM_PENWINFIRST";
		case 0x0381: return "WM_RCRESULT";
		case 0x0382: return "WM_HOOKRCRESULT";
		case 0x0383: return "WM_GLOBALRCCHANGE|WM_PENMISCINFO";
		case 0x0384: return "WM_SKB";
		case 0x0385: return "WM_HEDITCTL|WM_PENCTL";
		case 0x0386: return "WM_PENMISC";
		case 0x0387: return "WM_CTLINIT";
		case 0x0388: return "WM_PENEVENT";
		case 0x038f: return "WM_PENWINLAST";
		case 0x048c: return "MCIWNDM_GET_SOURCE";
		case 0x048d: return "MCIWNDM_PUT_SOURCE";
		case 0x048e: return "MCIWNDM_GET_DEST";
		case 0x048f: return "MCIWNDM_PUT_DEST";
		case 0x0490: return "MCIWNDM_CAN_PLAY";
		case 0x0491: return "MCIWNDM_CAN_WINDOW";
		case 0x0492: return "MCIWNDM_CAN_RECORD";
		case 0x0493: return "MCIWNDM_CAN_SAVE";
		case 0x0494: return "MCIWNDM_CAN_EJECT";
		case 0x0495: return "MCIWNDM_CAN_CONFIG";
		case 0x0496: return "IE_GETINK|IE_MSGFIRST|MCIWNDM_PALETTEKICK";
		case 0x0497: return "IE_SETINK";
		case 0x0498: return "IE_GETPENTIP";
		case 0x0499: return "IE_SETPENTIP";
		case 0x049a: return "IE_GETERASERTIP";
		case 0x049b: return "IE_SETERASERTIP";
		case 0x049c: return "IE_GETBKGND";
		case 0x049d: return "IE_SETBKGND";
		case 0x049e: return "IE_GETGRIDORIGIN";
		case 0x049f: return "IE_SETGRIDORIGIN";
		case 0x04a0: return "IE_GETGRIDPEN";
		case 0x04a1: return "IE_SETGRIDPEN";
		case 0x04a2: return "IE_GETGRIDSIZE";
		case 0x04a3: return "IE_SETGRIDSIZE";
		case 0x04a4: return "IE_GETMODE";
		case 0x04a5: return "IE_SETMODE";
		case 0x04a6: return "WM_CAP_SET_MCI_DEVICEW|IE_GETINKRECT";
		case 0x04a7: return "WM_CAP_GET_MCI_DEVICEW";
		case 0x04b4: return "WM_CAP_PAL_OPENW";
		case 0x04b5: return "WM_CAP_PAL_SAVEW";
		case 0x04b8: return "IE_GETAPPDATA";
		case 0x04b9: return "IE_SETAPPDATA";
		case 0x04ba: return "IE_GETDRAWOPTS";
		case 0x04bb: return "IE_SETDRAWOPTS";
		case 0x04bc: return "IE_GETFORMAT";
		case 0x04bd: return "IE_SETFORMAT";
		case 0x04be: return "IE_GETINKINPUT";
		case 0x04bf: return "IE_SETINKINPUT";
		case 0x04c0: return "IE_GETNOTIFY";
		case 0x04c1: return "IE_SETNOTIFY";
		case 0x04c2: return "IE_GETRECOG";
		case 0x04c3: return "IE_SETRECOG";
		case 0x04c4: return "IE_GETSECURITY";
		case 0x04c5: return "IE_SETSECURITY";
		case 0x04c6: return "IE_GETSEL";
		case 0x04c7: return "IE_SETSEL";
		case 0x04c8: return "CDM_LAST";
		case 0x04ce: return "IE_GETPDEVENT";
		case 0x04cf: return "IE_GETSELCOUNT";
		case 0x04d0: return "IE_GETSELITEMS";
		case 0x04d1: return "IE_GETSTYLE";
		case 0x04db: return "MCIWNDM_SETTIMEFORMATW";
		case 0x04dd: return "EM_GETSCROLLPOS";
		case 0x04df: return "EM_SETFONTSIZE";
		case 0x04e2: return "EM_GETVIEWKIND";
		case 0x04e3: return "EM_SETVIEWKIND";
		case 0x04e5: return "EM_SETPAGE";
		case 0x04e6: return "EM_GETHYPHENATEINFO";
		case 0x04e7: return "EM_SETHYPHENATEINFO";
		case 0x04eb: return "EM_GETPAGEROTATE";
		case 0x04ec: return "EM_SETPAGEROTATE";
		case 0x04ed: return "EM_GETCTFMODEBIAS";
		case 0x04ee: return "EM_SETCTFMODEBIAS";
		case 0x04f0: return "EM_GETCTFOPENSTATUS";
		case 0x04f1: return "EM_SETCTFOPENSTATUS";
		case 0x04f2: return "EM_GETIMECOMPTEXT";
		case 0x04f3: return "EM_ISIME";
		case 0x04f4: return "EM_GETIMEPROPERTY";
		case 0x050d: return "EM_GETQUERYRTFOBJ";
		case 0x050e: return "EM_SETQUERYRTFOBJ";
		case 0x0600: return "FM_GETFOCUS";
		case 0x0601: return "FM_GETDRIVEINFOA";
		case 0x0602: return "FM_GETSELCOUNT";
		case 0x0603: return "FM_GETSELCOUNTLFN";
		case 0x0604: return "FM_GETFILESELA";
		case 0x0605: return "FM_GETFILESELLFNA";
		case 0x0606: return "FM_REFRESH_WINDOWS";
		case 0x0607: return "FM_RELOAD_EXTENSIONS";
		case 0x0611: return "FM_GETDRIVEINFOW";
		case 0x0614: return "FM_GETFILESELW";
		case 0x0615: return "FM_GETFILESELLFNW";
		case 0x0659: return "WLX_WM_SAS";
		case 0x07ee: return "UM_GETCURFOCUSW";
		case 0x07ef: return "UM_GETOPTIONS";
		case 0x07f0: return "UM_GETOPTIONS2";
		case 0x1000: return "LVM_GETBKCOLOR";
		case 0x1001: return "LVM_SETBKCOLOR";
		case 0x1002: return "LVM_GETIMAGELIST";
		case 0x1003: return "LVM_SETIMAGELIST";
		case 0x1004: return "LVM_GETITEMCOUNT";
		case 0x1005: return "LVM_GETITEMA";
		case 0x1006: return "LVM_SETITEMA";
		case 0x1007: return "LVM_INSERTITEMA";
		case 0x1008: return "LVM_DELETEITEM";
		case 0x1009: return "LVM_DELETEALLITEMS";
		case 0x100a: return "LVM_GETCALLBACKMASK";
		case 0x100b: return "LVM_SETCALLBACKMASK";
		case 0x100c: return "LVM_GETNEXTITEM";
		case 0x100d: return "LVM_FINDITEMA";
		case 0x100e: return "LVM_GETITEMRECT";
		case 0x100f: return "LVM_SETITEMPOSITION";
		case 0x1010: return "LVM_GETITEMPOSITION";
		case 0x1011: return "LVM_GETSTRINGWIDTHA";
		case 0x1012: return "LVM_HITTEST";
		case 0x1013: return "LVM_ENSUREVISIBLE";
		case 0x1014: return "LVM_SCROLL";
		case 0x1015: return "LVM_REDRAWITEMS";
		case 0x1016: return "LVM_ARRANGE";
		case 0x1017: return "LVM_EDITLABELA";
		case 0x1018: return "LVM_GETEDITCONTROL";
		case 0x1019: return "LVM_GETCOLUMNA";
		case 0x101a: return "LVM_SETCOLUMNA";
		case 0x101b: return "LVM_INSERTCOLUMNA";
		case 0x101c: return "LVM_DELETECOLUMN";
		case 0x101d: return "LVM_GETCOLUMNWIDTH";
		case 0x101e: return "LVM_SETCOLUMNWIDTH";
		case 0x101f: return "LVM_GETHEADER";
		case 0x1021: return "LVM_CREATEDRAGIMAGE";
		case 0x1022: return "LVM_GETVIEWRECT";
		case 0x1023: return "LVM_GETTEXTCOLOR";
		case 0x1024: return "LVM_SETTEXTCOLOR";
		case 0x1025: return "LVM_GETTEXTBKCOLOR";
		case 0x1026: return "LVM_SETTEXTBKCOLOR";
		case 0x1027: return "LVM_GETTOPINDEX";
		case 0x1028: return "LVM_GETCOUNTPERPAGE";
		case 0x1029: return "LVM_GETORIGIN";
		case 0x102a: return "LVM_UPDATE";
		case 0x102b: return "LVM_SETITEMSTATE";
		case 0x102c: return "LVM_GETITEMSTATE";
		case 0x102d: return "LVM_GETITEMTEXTA";
		case 0x102e: return "LVM_SETITEMTEXTA";
		case 0x102f: return "LVM_SETITEMCOUNT";
		case 0x1030: return "LVM_SORTITEMS";
		case 0x1031: return "LVM_SETITEMPOSITION32";
		case 0x1032: return "LVM_GETSELECTEDCOUNT";
		case 0x1033: return "LVM_GETITEMSPACING";
		case 0x1034: return "LVM_GETISEARCHSTRINGA";
		case 0x1035: return "LVM_SETICONSPACING";
		case 0x1036: return "LVM_SETEXTENDEDLISTVIEWSTYLE";
		case 0x1037: return "LVM_GETEXTENDEDLISTVIEWSTYLE";
		case 0x1038: return "LVM_GETSUBITEMRECT";
		case 0x1039: return "LVM_SUBITEMHITTEST";
		case 0x103a: return "LVM_SETCOLUMNORDERARRAY";
		case 0x103b: return "LVM_GETCOLUMNORDERARRAY";
		case 0x103c: return "LVM_SETHOTITEM";
		case 0x103d: return "LVM_GETHOTITEM";
		case 0x103e: return "LVM_SETHOTCURSOR";
		case 0x103f: return "LVM_GETHOTCURSOR";
		case 0x1040: return "LVM_APPROXIMATEVIEWRECT";
		case 0x1041: return "LVM_SETWORKAREAS";
		case 0x1042: return "LVM_GETSELECTIONMARK";
		case 0x1043: return "LVM_SETSELECTIONMARK";
		case 0x1044: return "LVM_SETBKIMAGEA";
		case 0x1045: return "LVM_GETBKIMAGEA";
		case 0x1046: return "LVM_GETWORKAREAS";
		case 0x1047: return "LVM_SETHOVERTIME";
		case 0x1048: return "LVM_GETHOVERTIME";
		case 0x1049: return "LVM_GETNUMBEROFWORKAREAS";
		case 0x104a: return "LVM_SETTOOLTIPS";
		case 0x104b: return "LVM_GETITEMW";
		case 0x104c: return "LVM_SETITEMW";
		case 0x104d: return "LVM_INSERTITEMW";
		case 0x104e: return "LVM_GETTOOLTIPS";
		case 0x1053: return "LVM_FINDITEMW";
		case 0x1057: return "LVM_GETSTRINGWIDTHW";
		case 0x105f: return "LVM_GETCOLUMNW";
		case 0x1060: return "LVM_SETCOLUMNW";
		case 0x1061: return "LVM_INSERTCOLUMNW";
		case 0x1073: return "LVM_GETITEMTEXTW";
		case 0x1074: return "LVM_SETITEMTEXTW";
		case 0x1075: return "LVM_GETISEARCHSTRINGW";
		case 0x1076: return "LVM_EDITLABELW";
		case 0x108b: return "LVM_GETBKIMAGEW";
		case 0x108c: return "LVM_SETSELECTEDCOLUMN";
		case 0x108d: return "LVM_SETTILEWIDTH";
		case 0x108e: return "LVM_SETVIEW";
		case 0x108f: return "LVM_GETVIEW";
		case 0x1091: return "LVM_INSERTGROUP";
		case 0x1093: return "LVM_SETGROUPINFO";
		case 0x1095: return "LVM_GETGROUPINFO";
		case 0x1096: return "LVM_REMOVEGROUP";
		case 0x1097: return "LVM_MOVEGROUP";
		case 0x109a: return "LVM_MOVEITEMTOGROUP";
		case 0x109b: return "LVM_SETGROUPMETRICS";
		case 0x109c: return "LVM_GETGROUPMETRICS";
		case 0x109d: return "LVM_ENABLEGROUPVIEW";
		case 0x109e: return "LVM_SORTGROUPS";
		case 0x109f: return "LVM_INSERTGROUPSORTED";
		case 0x10a0: return "LVM_REMOVEALLGROUPS";
		case 0x10a1: return "LVM_HASGROUP";
		case 0x10a2: return "LVM_SETTILEVIEWINFO";
		case 0x10a3: return "LVM_GETTILEVIEWINFO";
		case 0x10a4: return "LVM_SETTILEINFO";
		case 0x10a5: return "LVM_GETTILEINFO";
		case 0x10a6: return "LVM_SETINSERTMARK";
		case 0x10a7: return "LVM_GETINSERTMARK";
		case 0x10a8: return "LVM_INSERTMARKHITTEST";
		case 0x10a9: return "LVM_GETINSERTMARKRECT";
		case 0x10aa: return "LVM_SETINSERTMARKCOLOR";
		case 0x10ab: return "LVM_GETINSERTMARKCOLOR";
		case 0x10ad: return "LVM_SETINFOTIP";
		case 0x10ae: return "LVM_GETSELECTEDCOLUMN";
		case 0x10af: return "LVM_ISGROUPVIEWENABLED";
		case 0x10b0: return "LVM_GETOUTLINECOLOR";
		case 0x10b1: return "LVM_SETOUTLINECOLOR";
		case 0x10b3: return "LVM_CANCELEDITLABEL";
		case 0x10b4: return "LVM_MAPINDEXTOID";
		case 0x10b5: return "LVM_MAPIDTOINDEX";
		case 0x10b6: return "LVM_ISITEMVISIBLE";
		case 0x10cc: return "LVM_GETEMPTYTEXT";
		case 0x10cd: return "LVM_GETFOOTERRECT";
		case 0x10ce: return "LVM_GETFOOTERINFO";
		case 0x10cf: return "LVM_GETFOOTERITEMRECT";
		case 0x10d0: return "LVM_GETFOOTERITEM";
		case 0x10d1: return "LVM_GETITEMINDEXRECT";
		case 0x10d2: return "LVM_SETITEMINDEXSTATE";
		case 0x10d3: return "LVM_GETNEXTITEMINDEX";
		case 0x1100: return "TVM_INSERTITEMA";
		case 0x1101: return "TVM_DELETEITEM";
		case 0x1102: return "TVM_EXPAND";
		case 0x1104: return "TVM_GETITEMRECT";
		case 0x1105: return "TVM_GETCOUNT";
		case 0x1106: return "TVM_GETINDENT";
		case 0x1107: return "TVM_SETINDENT";
		case 0x1108: return "TVM_GETIMAGELIST";
		case 0x1109: return "TVM_SETIMAGELIST";
		case 0x110a: return "TVM_GETNEXTITEM";
		case 0x110b: return "TVM_SELECTITEM";
		case 0x110c: return "TVM_GETITEMA";
		case 0x110d: return "TVM_SETITEMA";
		case 0x110e: return "TVM_EDITLABELA";
		case 0x110f: return "TVM_GETEDITCONTROL";
		case 0x1110: return "TVM_GETVISIBLECOUNT";
		case 0x1111: return "TVM_HITTEST";
		case 0x1112: return "TVM_CREATEDRAGIMAGE";
		case 0x1113: return "TVM_SORTCHILDREN";
		case 0x1114: return "TVM_ENSUREVISIBLE";
		case 0x1115: return "TVM_SORTCHILDRENCB";
		case 0x1116: return "TVM_ENDEDITLABELNOW";
		case 0x1117: return "TVM_GETISEARCHSTRINGA";
		case 0x1118: return "TVM_SETTOOLTIPS";
		case 0x1119: return "TVM_GETTOOLTIPS";
		case 0x111a: return "TVM_SETINSERTMARK";
		case 0x111b: return "TVM_SETITEMHEIGHT";
		case 0x111c: return "TVM_GETITEMHEIGHT";
		case 0x111d: return "TVM_SETBKCOLOR";
		case 0x111e: return "TVM_SETTEXTCOLOR";
		case 0x111f: return "TVM_GETBKCOLOR";
		case 0x1120: return "TVM_GETTEXTCOLOR";
		case 0x1121: return "TVM_SETSCROLLTIME";
		case 0x1122: return "TVM_GETSCROLLTIME";
		case 0x1123: return "TVM_SETBORDER";
		case 0x1125: return "TVM_SETINSERTMARKCOLOR";
		case 0x1126: return "TVM_GETINSERTMARKCOLOR";
		case 0x1127: return "TVM_GETITEMSTATE";
		case 0x1128: return "TVM_SETLINECOLOR";
		case 0x1129: return "TVM_GETLINECOLOR";
		case 0x112a: return "TVM_MAPACCIDTOHTREEITEM";
		case 0x112b: return "TVM_MAPHTREEITEMTOACCID";
		case 0x112c: return "TVM_SETEXTENDEDSTYLE";
		case 0x112d: return "TVM_GETEXTENDEDSTYLE";
		case 0x1132: return "TVM_INSERTITEMW";
		case 0x113b: return "TVM_SETAUTOSCROLLINFO";
		case 0x113e: return "TVM_GETITEMW";
		case 0x113f: return "TVM_SETITEMW";
		case 0x1140: return "TVM_GETISEARCHSTRINGW";
		case 0x1141: return "TVM_EDITLABELW";
		case 0x1146: return "TVM_GETSELECTEDCOUNT";
		case 0x1147: return "TVM_SHOWINFOTIP";
		case 0x1148: return "TVM_GETITEMPARTRECT";
		case 0x2000: return "OCM_BASE";
		case 0x2001: return "CCM_SETBKCOLOR";
		case 0x2002: return "CCM_SETCOLORSCHEME";
		case 0x2003: return "CCM_GETCOLORSCHEME";
		case 0x2004: return "CCM_GETDROPTARGET";
		case 0x2005: return "BLA_SETUNICODEFORMAT";
		case 0x2006: return "BLA_GETUNICODEFORMAT";
		case 0x2007: return "CCM_SETVERSION";
		case 0x2008: return "CCM_GETVERSION";
		case 0x2009: return "CCM_SETNOTIFYWINDOW";
		case 0x200b: return "CCM_SETWINDOWTHEME";
		case 0x200c: return "CCM_DPISCALE";
		case 0x2019: return "OCM_CTLCOLOR";
		case 0x202b: return "OCM_DRAWITEM";
		case 0x202c: return "OCM_MEASUREITEM";
		case 0x202d: return "OCM_DELETEITEM";
		case 0x202e: return "OCM_VKEYTOITEM";
		case 0x202f: return "OCM_CHARTOITEM";
		case 0x2039: return "OCM_COMPAREITEM";
		case 0x204e: return "OCM_NOTIFY";
		case 0x2111: return "OCM_COMMAND";
		case 0x2114: return "OCM_HSCROLL";
		case 0x2115: return "OCM_VSCROLL";
		case 0x2132: return "OCM_CTLCOLORMSGBOX";
		case 0x2133: return "OCM_CTLCOLOREDIT";
		case 0x2134: return "OCM_CTLCOLORLISTBOX";
		case 0x2135: return "OCM_CTLCOLORBTN";
		case 0x2136: return "OCM_CTLCOLORDLG";
		case 0x2137: return "OCM_CTLCOLORSCROLLBAR";
		case 0x2138: return "OCM_CTLCOLORSTATIC";
		case 0x2200: return "OCM_PARENTNOTIFY";
		case 0x2210: return "OCM_PARENTNOTIFY";
		case 0x8000: return "WM_APP";
		case 0xcccd: return "WM_RASDIALEVENT";
		default: return "???";
	}
}
#endif


static void MT_ProcessMainWindowMessage( HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, int userData )
{
	switch ( uMsg )
	{
		case WM_CREATE:

			vid_xpos = Cvar_Get( "vid_xpos", "3", CVAR_ARCHIVE );
			vid_ypos = Cvar_Get( "vid_ypos", "22", CVAR_ARCHIVE );
			r_fullscreen = Cvar_Get( "r_fullscreen", "1", CVAR_ARCHIVE | CVAR_LATCH );
			Cvar_Get( "r_monitor", "0", CVAR_ARCHIVE | CVAR_LATCH ); // 1-based monitor index, 0 means primary
			in_qwerty = Cvar_Get( "in_qwerty", "1", CVAR_ARCHIVE );
			Cvar_SetRange( "in_qwerty", CVART_BOOL, NULL, NULL );
			Cvar_SetHelp( "in_qwerty", "forces the QWERTY layout for key bindings" );

			WIN_RegisterLastValidHotKey();
			InitKeyMap();

			break;

		case WM_DESTROY:
			WIN_UnregisterHotKey();
			break;

		case WM_CLOSE:
			Cbuf_AddText( "quit\n" );
			break;

		case WM_ACTIVATE:
			MT_AppActivate( ( LOWORD( wParam ) != WA_INACTIVE ), !!(BOOL)HIWORD( wParam ) );
			WIN_S_Mute( !g_wv.activeApp );
			break;

		case WM_MOVE:

			WIN_UpdateMonitorIndexFromMainWindow();
			if ( !r_fullscreen->integer )
			{
				RECT r;
				r.left   = 0;
				r.top    = 0;
				r.right  = 1;
				r.bottom = 1;
				AdjustWindowRect( &r, GetWindowLong( hWnd, GWL_STYLE ), FALSE );

				const RECT& monRect = g_wv.monitorRects[g_wv.monitor];
				const int x = (int)(short)LOWORD( lParam );
				const int y = (int)(short)HIWORD( lParam );
				Cvar_SetValue( "vid_xpos", x + r.left - monRect.left );
				Cvar_SetValue( "vid_ypos", y + r.top - monRect.top );
				vid_xpos->modified = qfalse;
				vid_ypos->modified = qfalse;
			}

			break;

		case WM_SIZE:
			if ( wParam == SIZE_RESTORED || wParam == SIZE_MAXIMIZED )
			{
				WIN_UpdateMonitorIndexFromMainWindow();

				// note that WM_SIZE can be called with no actual size change
				const int w = (int)LOWORD( lParam );
				const int h = (int)HIWORD( lParam );
				if ( g_wv.duringCreateWindow )
					WIN_UpdateResolution( w, h );
			}
			break;

		case WM_WINDOWPOSCHANGED:
		{
			const int prevMon = g_wv.monitor;
			WIN_UpdateMonitorIndexFromMainWindow();
			const int currMon = g_wv.monitor;
			const qbool draggingWindow = userData != 0;

			if ( !g_wv.duringCreateWindow && !draggingWindow && currMon != prevMon )
				Cbuf_AddText( "vid_restart\n" );
		}
		break;

		case WM_HOTKEY:
			// we already checked it's the right one
			if ( g_wv.activeApp && !CL_VideoRecording() )
			{
				ShowWindow( hWnd, SW_MINIMIZE );
			}
			else
			{
				ShowWindow( hWnd, SW_RESTORE );
				SetForegroundWindow( hWnd );
				SetFocus( hWnd );
			}
			break;

		case WM_SETFOCUS:
			if ( g_wv.cdsDevModeValid ) // is there a valid mode to restore?
			{
				WIN_SetGameDisplaySettings();
				if ( g_wv.cdsDevModeValid ) // was the mode successfully restored?
				{
					const RECT& rect = g_wv.monitorRects[g_wv.monitor];
					const DEVMODE& dm = g_wv.cdsDevMode;
					SetWindowPos( hWnd, NULL, (int)rect.left, (int)rect.top, (int)dm.dmPelsWidth, (int)dm.dmPelsHeight, SWP_NOZORDER );
				}
			}
			g_wv.activeApp = (qbool)!IsIconic( hWnd );
			g_wv.forceUnmute = qfalse;
			break;

		case WM_KILLFOCUS:
			g_wv.activeApp = qfalse;
			if ( g_wv.cdsDevModeValid )
				WIN_SetDesktopDisplaySettings();
			break;

		default:
			break;
	}
}


void WIN_ProcessMainWindowEvents()
{
	ringBufferIter_t iter;
	WIN_BeginReading( &iter, &g_wv.mainWndCmdBuffer );
	for ( uint64_t i = iter.begin; i < iter.end; i++ )
	{
		const windowCommand_t& msg = g_wv.mainWndCmdBuffer.commands[i % ARRAY_LEN( g_wv.mainWndCmdBuffer.commands )];
		if ( msg.type == WCMD_WINDOW_MESSAGE )
		{
			MT_ProcessMainWindowMessage( msg.hWnd, msg.uMsg, msg.wParam, msg.lParam, msg.userData );
		}
		else if ( msg.type == WCMD_TOGGLE_FULLSCREEN )
		{
			if ( r_fullscreen != NULL )
			{
				Cvar_SetValue( "r_fullscreen", !r_fullscreen->integer );
				Cbuf_AddText( "vid_restart\n" );
			}
		}
	}
	WIN_EndReading( &iter );
}


static void MWT_QueueWindowMessage( HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, uint64_t userData = 0 )
{
	WIN_PushWindowEvent( &g_wv.mainWndCmdBuffer, hWnd, uMsg, wParam, lParam, userData );
}


static void MWT_QueueInputEvent( sysEventType_t type, int arg1, int arg2 )
{
	WIN_PushInputEvent( &g_wv.legacyInputBuffer, g_wv.sysMsgTime, (int)type, arg1, arg2 );
}


static void MWT_QueueFullscreenToggle()
{
	WIN_PushWindowCommand( &g_wv.mainWndCmdBuffer, WCMD_TOGGLE_FULLSCREEN );
}


static void MWT_QueueMouseWheel( int delta )
{
	if ( delta == 0 )
	{
		return;
	}

	inputBuffer_t& inputBuffer = g_wv.legacyInputBuffer;
	uint64_t writeIndex = inputBuffer.writeIndex;
	if ( delta > 0 )
	{
		while ( delta >= WHEEL_DELTA )
		{
			WIN_PushInputEvent( &inputBuffer, &writeIndex, g_wv.sysMsgTime, SE_KEY, K_MWHEELUP, qtrue );
			WIN_PushInputEvent( &inputBuffer, &writeIndex, g_wv.sysMsgTime, SE_KEY, K_MWHEELUP, qfalse );
			delta -= WHEEL_DELTA;
		}
	}
	else
	{
		while ( delta <= -WHEEL_DELTA )
		{
			WIN_PushInputEvent( &inputBuffer, &writeIndex, g_wv.sysMsgTime, SE_KEY, K_MWHEELDOWN, qtrue );
			WIN_PushInputEvent( &inputBuffer, &writeIndex, g_wv.sysMsgTime, SE_KEY, K_MWHEELDOWN, qfalse );
			delta += WHEEL_DELTA;
		}
	}
	inputBuffer.writeIndex = writeIndex;
}


static void MWT_UpdateWindowCenter( HWND hWnd )
{
	Q_assert( hWnd != NULL );

	RECT rect;
	GetClientRect( hWnd, &rect );
	POINT center;
	center.x = rect.right / 2;
	center.y = rect.bottom / 2;
	MapWindowPoints( hWnd, HWND_DESKTOP, &center, 1 );
	s_windowCenterX = (int)center.x;
	s_windowCenterY = (int)center.y;
}


static qbool MWT_ProcessLegacyMouseMessage( UINT msg, WPARAM wParam, LPARAM lParam )
{
#define QUEUE_WM_BUTTON( qbutton, mask ) \
	MWT_QueueInputEvent( SE_KEY, qbutton, ( wParam & mask ) != 0 )

	POINT p;
	GetCursorPos( &p );
	const int dx = p.x - s_windowCenterX;
	const int dy = p.y - s_windowCenterY;
	if ( dx != 0 || dy != 0 )
	{
		MWT_QueueInputEvent( SE_MOUSE, dx, dy );
		if ( g_wv.mouseActive )
			SetCursorPos( s_windowCenterX, s_windowCenterY );
	}

	switch ( msg )
	{
		case WM_LBUTTONDOWN:
		case WM_LBUTTONUP:
			QUEUE_WM_BUTTON( K_MOUSE1, MK_LBUTTON );
			break;
		case WM_RBUTTONDOWN:
		case WM_RBUTTONUP:
			QUEUE_WM_BUTTON( K_MOUSE2, MK_RBUTTON );
			break;
		case WM_MBUTTONDOWN:
		case WM_MBUTTONUP:
			QUEUE_WM_BUTTON( K_MOUSE3, MK_MBUTTON );
			break;
		case WM_XBUTTONDOWN:
		case WM_XBUTTONUP:
			if ( GET_XBUTTON_WPARAM( wParam ) == XBUTTON1 )
				QUEUE_WM_BUTTON( K_MOUSE4, MK_XBUTTON1 );
			if ( GET_XBUTTON_WPARAM( wParam ) == XBUTTON2 )
				QUEUE_WM_BUTTON( K_MOUSE5, MK_XBUTTON2 );
			break;
		case WM_MOUSEWHEEL:
			MWT_QueueMouseWheel( GET_WHEEL_DELTA_WPARAM( wParam ) );
			break;
		case WM_MOUSEMOVE:
			g_wv.mouseMoves++;

		default:
			return qfalse;
	}

#undef QUEUE_WM_BUTTON

	return qtrue;
}


LRESULT CALLBACK MWT_MainWndProc( HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam )
{
	PROF_DurationScopeNI( GetWindowMessageName( (int)uMsg ), (int32_t)uMsg );

	static qbool draggingWindow = qfalse;

	if ( g_wv.rawInput )
	{
		switch ( uMsg )
		{
			// never received
			case WM_INPUT:
			// received but ignored in favor of raw input
			case WM_MOUSEMOVE:
			case WM_MOUSEWHEEL:
			case WM_LBUTTONDOWN:
			case WM_LBUTTONUP:
			case WM_RBUTTONDOWN:
			case WM_RBUTTONUP:
			case WM_MBUTTONDOWN:
			case WM_MBUTTONUP:
			case WM_XBUTTONDOWN:
			case WM_XBUTTONUP:
			case WM_KEYDOWN:
			case WM_KEYUP:
				return 0; // consider it handled
			case WM_SYSKEYDOWN:
			case WM_SYSKEYUP:
				if ( uMsg == WM_SYSKEYDOWN && wParam == VK_RETURN )
				{
					MWT_QueueFullscreenToggle();
					return 0;
				}
				goto def_wnd_proc;
			default:
				break;
		}
	}

	switch ( uMsg )
	{
		case WM_CREATE:
		case WM_DESTROY:
		case WM_CLOSE:
		case WM_ACTIVATE:
		case WM_SIZE:
		case WM_SETFOCUS:
		case WM_KILLFOCUS:
			MWT_QueueWindowMessage( hWnd, uMsg, wParam, lParam );
			break;

		case WM_MOVING:
			draggingWindow = qtrue;
			MWT_UpdateWindowCenter( hWnd );
			break;

		case WM_MOVE:
			MWT_UpdateWindowCenter( hWnd );
			MWT_QueueWindowMessage( hWnd, uMsg, wParam, lParam );
			draggingWindow = qfalse;
			break;

		case WM_WINDOWPOSCHANGED:
			MWT_UpdateWindowCenter( hWnd );
			MWT_QueueWindowMessage( hWnd, uMsg, wParam, lParam, draggingWindow );
			break;

		case WM_SYSCOMMAND:
			if ( wParam == SC_SCREENSAVE )
				return 0;
			break;

		case WM_HOTKEY:
			if ( g_wv.minimizeHotKeyValid && (int)wParam == g_wv.minimizeHotKeyId )
			{
				MWT_QueueWindowMessage( hWnd, uMsg, wParam, lParam );
			}
			break;

		case WM_INPUT:
			return 0;

		// they happen rarely
		case WM_ERASEBKGND:
		case WM_PAINT:
			break;

		case WM_SETCURSORVIS:
			if ( wParam )
			{
				while ( ShowCursor( TRUE ) < 0 )
				{
				}
			}
			else
			{
				while ( ShowCursor( FALSE ) >= 0 )
				{
				}
			}
			return 0;

		case WM_REGISTERHOTKEY:
			return RegisterHotKey( hWnd, g_wv.minimizeHotKeyId, g_wv.minimizeHotKeyMods, g_wv.minimizeHotKeyKey ) != 0;

		case WM_UNREGISTERHOTKEY:
			UnregisterHotKey( hWnd, g_wv.minimizeHotKeyId );
			return 0;

		case WM_SYSKEYDOWN:
		case WM_KEYDOWN:
			if ( uMsg == WM_SYSKEYDOWN && wParam == VK_RETURN )
			{
				MWT_QueueFullscreenToggle();
				return 0;
			}
			MWT_QueueInputEvent( SE_KEY, MWT_MapKey( wParam, lParam ), qtrue );
			break;

		case WM_SYSKEYUP:
		case WM_KEYUP:
			MWT_QueueInputEvent( SE_KEY, MWT_MapKey( wParam, lParam ), qfalse );
			break;

		case WM_CHAR:
		{
			const char scanCode = (char)( ( lParam >> 16 ) & 0xFF );
			if ( scanCode != 0x29 ) // never send an event for the console key ('~' or '`')
				MWT_QueueInputEvent( SE_CHAR, (int)wParam, 0 );
		}
		break;

		default:
			if ( !g_wv.rawInput && MWT_ProcessLegacyMouseMessage( uMsg, wParam, lParam ) )
			{
				return 0;
			}
			break;
	}

def_wnd_proc:
	PROF_DurationScopeN( "DefWindowProc" );
	return DefWindowProc( hWnd, uMsg, wParam, lParam );
}
