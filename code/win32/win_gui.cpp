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
// GUI panels for the Windows platform layer


#include "../qcommon/q_shared.h"
#include "../qcommon/qcommon.h"
#include "win_local.h"
#include "../client/cl_imgui.h"


static float GetPercentage( const spscRingBuffer_t* buffer )
{
	const double usage = (double)buffer->writeIndex / (double)buffer->size;
	const float pc = (float)(100.0 * usage);

	return pc;
}


static void RingBufferRow( const char* title, const spscRingBuffer_t* buffer )
{
	char w2r[256];
	char total[256];
	snprintf(w2r, sizeof(w2r), "%6.1f %%%%", buffer->maxUsagePc);
	snprintf(total, sizeof(total), "%10.1f %%%%", GetPercentage(buffer));
	TableRow(3, title, w2r, total);
}


void Sys_DrawGUI()
{
	static uint64_t prevMoves = 0;
	static int64_t prevTime = INT64_MIN;
	static int mouseRate = 0;
	static int maxMouseRate = 0;
	const int64_t currTime = Sys_Microseconds();
	const uint64_t currMoves = g_wv.mouseMoves;
	if (prevTime == INT64_MIN) {
		prevTime = currTime;
		prevMoves = currMoves;
	}
	if (currTime - prevTime >= 125 * 1000) {
		const uint64_t rate = (uint64_t)1000000 * (currMoves - prevMoves) / (uint64_t)(currTime - prevTime + 1);
		mouseRate = (int)rate;
		maxMouseRate = max(maxMouseRate, mouseRate);
		prevTime = Sys_Microseconds();
		prevMoves = g_wv.mouseMoves;
	}

	static bool windowActive = false;
	GUI_AddMainMenuItem(GUI_MainMenu::Info, "Windows...", "", &windowActive);
	if (!windowActive) {
		return;
	}

	if (ImGui::Begin("Windows", &windowActive, ImGuiWindowFlags_AlwaysAutoResize)) {
		if (BeginTable("Ring buffer stats", 3)) {
			// W2R: max usage between write and read
			TableHeader(3, "Buffer", "W2R", "Total");
			RingBufferRow("Main   Wnd Cmds", &g_wv.mainWndCmdBuffer);
			RingBufferRow("Raw    Inp Cmds", &g_wv.rawInputBuffer);
			RingBufferRow("Legacy Inp Cmds", &g_wv.legacyInputBuffer);
			RingBufferRow("Syscon Wnd Cmds", &g_wv.conCmdBuffer);
			RingBufferRow("Syscon Wnd Data", &g_wv.conCmdStringBuffer);
			RingBufferRow("Main   Thd Cmds", &g_wv.mainCmdBuffer);
			RingBufferRow("Main   Thd Data", &g_wv.mainCmdStringBuffer);
			ImGui::EndTable();
		}
		if (BeginTable("Mouse input", 1)) {
			TableRow1f("     Mouse Rate %5d Hz", mouseRate);
			TableRow1f(" Max Mouse Rate %5d Hz", maxMouseRate);
			ImGui::EndTable();
		}
		if (ImGui::Button("Reset max mouse rate")) {
			maxMouseRate = 0;
		}
	}
	ImGui::End();
}
