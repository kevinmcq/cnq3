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
// manual instrumentation profiler
// all timestamps/durations are in micro-seconds unless stated otherwise


#if CNQ3_PROFILER

#include "client.h"
#include "cl_imgui.h"

#define INVALID_CORE_INDEX UINT16_MAX

#define Kilo(X) (X << 10)
#define Mega(X) (X << 20)

// clang-format off
#define MAX_EVENTS     Kilo(512)
#define MAX_FRAMES           512
#define MAX_DEPTH             64
#define MAX_FUNCTIONS       1024
#define MAX_THREADS           16
#define MAX_CALLS        Mega(1)
// clang-format on

enum profileEventType_t
{
	PET_DURATION,
	PET_MOMENT,
	PET_COUNT
};

struct profileEvent_t {
	int64_t begin;
	int64_t end;
	const char* name;
	uint32_t frameIndex;
	int32_t userIndex;
	uint16_t depth;
	uint8_t type;
};

struct profileFrame_t {
	int64_t begin;
	int64_t end;
	int32_t values[PFV_COUNT];
	uint32_t firstEventIndex; // not modulo'd
	uint32_t eventCount;
	uint32_t frameIndex;
};

struct profileThread_t {
	profileEvent_t events[MAX_EVENTS];
	profileFrame_t frames[MAX_FRAMES];
	char name[256];
	uint32_t durationIndexStack[MAX_DEPTH]; // index of duration event for each depth level
	profileThread_t* nextThread;
	uint32_t eventWriteIndex;      // the next place to write to, not modulo'd
	uint32_t frameWriteIndex;      // the next frame to write to, not modulo'd
	uint32_t frameFirstEventIndex; // index of first event of the current frame
	uint32_t depth;
	bool mainThread;
	bool drawTimeline;
};

struct profileFunction_t {
	uint64_t durationSum;
	const char* name;
	uint32_t durationMin;
	uint32_t durationMax;
	uint32_t durationAvg;
	uint32_t durationMed;
	uint32_t durationStdDev;
	uint32_t firstCallIndex;
	uint32_t callIndex;
	uint16_t firstParentIndex;
	uint16_t nextParentIndex;
	uint16_t firstChildIndex;
	uint16_t nextChildIndex;
	uint16_t callCount;
};

enum profileTab_t
{
	TAB_GRAPHS,
	TAB_TIMELINE,
	TAB_FUNCTIONS,
	TAB_COUNT
};

enum autoPause_t
{
	AP_INACTIVE,
	AP_CUSTOM_FILTER,
	AP_FULL_DELAY,
	AP_COUNT
};

struct profiler_t {
	uint32_t callDurations[MAX_CALLS];
	profileFunction_t functions[MAX_FUNCTIONS]; // index 0 is invalid
	int sortedFunctionIndices[MAX_FUNCTIONS];   // from 0 to functionCount-2
	char eventNameFilter[256];
	profileThread_t* threads[MAX_THREADS];
	int tabFlags[TAB_COUNT];
	double tlMinUs; // visible range
	double tlMaxUs;
	uint32_t threadCount;
	uint32_t frameIndex;
	uint32_t functionCount;
	int autoPause; // autoPause_t
	int autoPauseThreshold;
	int autoPauseCounter;
	int autoPauseFrameIndex;
	bool autoPauseTimelineSwitch;
	bool paused;
	bool positiveFrameDeltaOnly;
};

static thread_local profileThread_t* cl_profThread = NULL;
static profiler_t cl_prof;


static uint32_t FindFirstVisibleThreadEventIndex(const profileThread_t& thread, int64_t beginUs)
{
	// left = out of view, right = in view
	int left = max((int)thread.eventWriteIndex - MAX_EVENTS, 0);
	int right = max((int)thread.eventWriteIndex - 1, 0);
	const profileEvent_t* const leftEvt = &thread.events[left % MAX_EVENTS];
	const profileEvent_t* const rightEvt = &thread.events[right % MAX_EVENTS];
	if (rightEvt->name == NULL || rightEvt->end < beginUs) {
		return UINT32_MAX;
	}
	if (leftEvt->name != NULL && leftEvt->end >= beginUs) {
		return left;
	}

	while (right - left > 1) {
		const int middle = (left + right) / 2;
		const profileEvent_t* const middleEvt = &thread.events[middle % MAX_EVENTS];
		if (middleEvt->name != NULL && middleEvt->end >= beginUs) {
			right = middle;
		} else {
			left = middle;
		}
	}
	Q_assert(right - left == 1);

	return right;
}

static uint32_t FindFirstVisibleMainThreadEventIndex(const profileThread_t& thread, int64_t beginUs)
{
	for (uint32_t f = 0; f < MAX_FRAMES; f++) {
		const uint32_t frameIndex = (thread.frameWriteIndex + f) % MAX_FRAMES;
		const profileFrame_t& frame = thread.frames[frameIndex];
		if (frame.end > beginUs) {
			for (uint32_t e = 0; e < frame.eventCount; e++) {
				const uint32_t eventIndex = (frame.firstEventIndex + e) % MAX_EVENTS;
				const profileEvent_t& event = thread.events[eventIndex];
				if (event.name != NULL && event.end > beginUs) {
					return frame.firstEventIndex + e;
				}
			}

			return frame.firstEventIndex + frame.eventCount;
		}
	}

	return UINT32_MAX;
}

static uint32_t FindFirstEventIndex(const profileThread_t& thread, int64_t beginUs)
{
	if (thread.mainThread) {
		return FindFirstVisibleMainThreadEventIndex(thread, beginUs);
	}

	return FindFirstVisibleThreadEventIndex(thread, beginUs);
}

static bool DoesEventHaveThisChild(profileFunction_t& parent, uint16_t searchChildIndex)
{
	uint16_t index = parent.firstChildIndex;
	while (index > 0) {
		if (index == searchChildIndex) {
			return true;
		}

		index = cl_prof.functions[index].nextChildIndex;
	}

	return false;
}

static void SetParentChildRelationship(uint16_t parentIndex, uint16_t childIndex)
{
	if (parentIndex == 0 ||
	    childIndex == 0 ||
	    parentIndex == childIndex) {
		return;
	}

	profileFunction_t& parent = cl_prof.functions[parentIndex];
	profileFunction_t& child = cl_prof.functions[childIndex];
	if (!DoesEventHaveThisChild(parent, childIndex)) {
		const uint16_t secondChildIndex = parent.firstChildIndex;
		parent.firstChildIndex = childIndex;
		child.nextChildIndex = secondChildIndex;
	}
}

static int CompareDurations(const void* aPtr, const void* bPtr)
{
	const int32_t diff = *(const int32_t*)aPtr - *(const int32_t*)bPtr;

	return (int)diff;
}


static int CompareFunctions(const void* aPtr, const void* bPtr)
{
	const int32_t aIdx = *(const int32_t*)aPtr;
	const int32_t bIdx = *(const int32_t*)bPtr;

	return Q_stricmp(cl_prof.functions[aIdx].name, cl_prof.functions[bIdx].name);
}


static uint32_t GetFunctionIndex(const char* name)
{
	for (uint32_t i = 1; i < cl_prof.functionCount; i++) {
		if (strcmp(name, cl_prof.functions[i].name) == 0) {
			return i;
		}
	}

	if (cl_prof.functionCount < MAX_FUNCTIONS) {
		const uint32_t i = cl_prof.functionCount++;
		profileFunction_t& function = cl_prof.functions[i];
		function = {};
		function.name = name;
		function.durationMin = UINT32_MAX;

		return i;
	}

	return 0;
}

static void AnalyzeFunctions()
{
	const profileThread_t& mainThread = *cl_prof.threads[0];
	Q_assert(mainThread.mainThread);
	const uint32_t firstFrameIndex = mainThread.frameWriteIndex % MAX_FRAMES;
	const int64_t beginUs = mainThread.frames[firstFrameIndex].begin;
	cl_prof.functionCount = 1; // clear the function list (index 0 is invalid)

	uint32_t firstEventIndices[MAX_THREADS];
	uint32_t endEventIndices[MAX_THREADS]; // 1 past the end
	for (uint32_t t = 0; t < cl_prof.threadCount; t++) {
		const profileThread_t& thread = *cl_prof.threads[t];
		const uint32_t first = FindFirstEventIndex(thread, beginUs);
		if (first == UINT32_MAX) {
			firstEventIndices[t] = 0;
			endEventIndices[t] = 0;
			continue;
		}

		uint32_t end = first + MAX_EVENTS;
		for (uint32_t e = 0; e < MAX_EVENTS; e++) {
			const uint32_t eventIndex = (first + e) % MAX_EVENTS;
			const profileEvent_t& event = thread.events[eventIndex];
			if (event.type != PET_DURATION ||
			    event.frameIndex == PROF_INDEX_FRAME ||
			    event.name == NULL) {
				continue;
			}
			if (event.depth == 0 &&
			    event.end < beginUs) {
				end = first + e;
				break;
			}
		}
		firstEventIndices[t] = first;
		endEventIndices[t] = end;
	}

	for (uint32_t t = 0; t < cl_prof.threadCount; t++) {
		const profileThread_t& thread = *cl_prof.threads[t];
		const profileEvent_t* prevEvents[MAX_DEPTH] = {};

		for (uint32_t e = firstEventIndices[t], end = endEventIndices[t]; e < end; e++) {
			const uint32_t eventIndex = e % MAX_EVENTS;
			const profileEvent_t& event = thread.events[eventIndex];
			if (event.type != PET_DURATION ||
			    event.frameIndex == PROF_INDEX_FRAME ||
			    event.name == NULL) {
				continue;
			}

			const uint32_t index = GetFunctionIndex(event.name);
			if (index == 0) {
				continue;
			}

			const uint32_t duration = event.end - event.begin;
			profileFunction_t& function = cl_prof.functions[index];
			function.callCount++;
			function.durationSum += duration;
			function.durationMin = min(function.durationMin, duration);
			function.durationMax = max(function.durationMax, duration);

			const profileEvent_t* const prevEvent = event.depth == 0 ? NULL : prevEvents[event.depth - 1];
			if (prevEvent != NULL &&
			    event.depth == prevEvent->depth + 1 &&
			    prevEvent->begin <= event.begin &&
			    prevEvent->end >= event.end) {
				SetParentChildRelationship((uint16_t)GetFunctionIndex(prevEvent->name), (uint16_t)index);
			}

			prevEvents[event.depth] = &event;
		}
	}

	// allocate a call array for every function
	uint32_t firstCallIndex = 0;
	for (uint32_t f = 1; f < cl_prof.functionCount; f++) {
		profileFunction_t& function = cl_prof.functions[f];
		function.firstCallIndex = firstCallIndex;
		function.callIndex = firstCallIndex;
		firstCallIndex += (uint32_t)function.callCount;
	}

	if (firstCallIndex > MAX_CALLS) {
		Q_assert(!"MAX_CALLS is too small");
		return;
	}

	for (uint32_t t = 0; t < cl_prof.threadCount; t++) {
		const profileThread_t& thread = *cl_prof.threads[t];
		for (uint32_t e = firstEventIndices[t], end = endEventIndices[t]; e < end; e++) {
			const uint32_t eventIndex = e % MAX_EVENTS;
			const profileEvent_t& event = thread.events[eventIndex];
			if (event.type != PET_DURATION ||
			    event.frameIndex == PROF_INDEX_FRAME ||
			    event.name == NULL) {
				continue;
			}

			const uint32_t index = GetFunctionIndex(event.name);
			if (index == 0) {
				continue;
			}

			const uint32_t duration = event.end - event.begin;
			profileFunction_t& function = cl_prof.functions[index];
			Q_assert(function.callIndex < function.firstCallIndex + (uint32_t)function.callCount);
			cl_prof.callDurations[function.callIndex++] = duration;
		}
	}

#if defined(_DEBUG)
	// make sure each registered function call has been visited
	for (uint32_t f = 1; f < cl_prof.functionCount; f++) {
		profileFunction_t& function = cl_prof.functions[f];
		Q_assert(function.callIndex == function.firstCallIndex + function.callCount);
	}
#endif

	for (uint32_t f = 1; f < cl_prof.functionCount; f++) {
		profileFunction_t& function = cl_prof.functions[f];

		const uint32_t first = function.firstCallIndex;
		const uint32_t end = function.firstCallIndex + (uint32_t)function.callCount;
		const uint32_t durationAvg = (uint32_t)(function.durationSum / (uint64_t)function.callCount);
		qsort(
		    &cl_prof.callDurations[first],
		    (size_t)function.callCount,
		    sizeof(cl_prof.callDurations[0]),
		    &CompareDurations);
		int32_t sqrDiffSum = 0;
		for (uint32_t c = first; c < end; c++) {
			const int32_t diff = (int32_t)cl_prof.callDurations[c] - (int32_t)durationAvg;
			sqrDiffSum += diff * diff;
		}
		const uint32_t durationStdDev = (uint32_t)sqrtf((float)sqrDiffSum / (float)function.callCount);

		function.durationAvg = durationAvg;
		function.durationMed = cl_prof.callDurations[(first + end) / 2];
		function.durationStdDev = durationStdDev;
	}

	if (cl_prof.functionCount >= 2) {
		for (uint32_t f = 0; f < cl_prof.functionCount - 1; f++) {
			cl_prof.sortedFunctionIndices[f] = 1 + (int)f;
		}
		qsort(
		    cl_prof.sortedFunctionIndices,
		    (size_t)cl_prof.functionCount - 1,
		    sizeof(cl_prof.sortedFunctionIndices[0]),
		    &CompareFunctions);
	}
}

static void Pause()
{
	if (!cl_prof.paused) {
		cl_prof.paused = true;
		cl_prof.autoPauseCounter = -1;
		const int64_t start = Sys_Microseconds();
		AnalyzeFunctions();
		Com_DPrintf("AnalyzeFunctions: %d us\n", (int)(Sys_Microseconds() - start));
	}
}

static void Unpause()
{
	if (cl_prof.paused) {
		cl_prof.paused = false;
		cl_prof.autoPauseCounter = -1;
	}
}

static void TogglePause()
{
	if (cl_prof.paused) {
		Unpause();
	} else {
		Pause();
	}
}

static const char* GetEventName(const profileEvent_t& event)
{
	if (event.userIndex == PROF_INDEX_UNUSED) {
		return event.name;
	}

	if (event.userIndex == PROF_INDEX_FRAME) {
		return va("%s %d", event.name, (int)(event.frameIndex % MAX_FRAMES));
	}

	return va("%s %d", event.name, (int)event.userIndex);
}

static bool BeginTabItem(profileTab_t tab, const char* title)
{
	const bool active = ImGui::BeginTabItem(title, NULL, cl_prof.tabFlags[tab]);
	if (active) {
		cl_prof.tabFlags[tab] &= ~ImGuiTabItemFlags_SetSelected;
		return true;
	}

	return false;
}

static void OpenTab(profileTab_t tab)
{
	cl_prof.tabFlags[tab] |= ImGuiTabItemFlags_SetSelected;
}

static void ZoomOnTimeRange(int64_t begin, int64_t end)
{
	const double middle = double(begin + end) / 2.0;
	const double halfDuration = double(end - begin) / 2.0;
	const double adjustedHalfDuration = halfDuration * 1.1;
	cl_prof.tlMinUs = middle - adjustedHalfDuration;
	cl_prof.tlMaxUs = middle + adjustedHalfDuration;
	OpenTab(TAB_TIMELINE);
}

static profileThread_t& GetThreadData()
{
	Q_assert(cl_profThread != NULL); // need to call Prof_InitThread

	return *cl_profThread;
}

static ImPlotPoint ImPlotCb_FrameTimeDelta(int index, void*)
{
	profileThread_t& thread = GetThreadData();
	const uint32_t f = (thread.frameWriteIndex + (uint32_t)index) % MAX_FRAMES;
	const profileFrame_t& frame = thread.frames[f];
	const double targetFrameDurationUs = (double)RE_GetTargetFrameDurationMS() * 1000.0;
	const double delta = ((double)frame.values[PFV_PRESENT_TO_PRESENT] - targetFrameDurationUs) / 1000.0;
	const double value = cl_prof.positiveFrameDeltaOnly ? max(delta, 0.0) : delta;

	return ImPlotPoint(index, fabs(value));
}

template <int ValueIndex>
static ImPlotPoint ImPlotCb_FrameValue(int index, void*)
{
	profileThread_t& thread = GetThreadData();
	const uint32_t f = (thread.frameWriteIndex + (uint32_t)index) % MAX_FRAMES;
	const profileFrame_t& frame = thread.frames[f];
	const double delta = (double)frame.values[ValueIndex] / 1000.0;

	return ImPlotPoint(index, delta);
}

static void DrawTimeline()
{
	profileThread_t& mainThread = GetThreadData();
	double& tlMinUs = cl_prof.tlMinUs;
	double& tlMaxUs = cl_prof.tlMaxUs;

	const uint32_t oldestFrameIndex = mainThread.frameWriteIndex % MAX_FRAMES;
	const uint32_t newestFrameIndex = (mainThread.frameWriteIndex + MAX_FRAMES - 1) % MAX_FRAMES;
	const int64_t recordedMaxUs = mainThread.frames[newestFrameIndex].end;
	const int64_t recordedMinUs = mainThread.frames[oldestFrameIndex].begin;
	const int64_t recordedUs = recordedMaxUs - recordedMinUs;
	const int64_t frameUs = recordedUs / MAX_FRAMES;
	const bool isZoomedOut = (tlMaxUs - tlMinUs) > (double)(8 * frameUs); // 8+ frames visible

	if (!cl_prof.paused) {
		Pause();
		tlMaxUs = Sys_Microseconds();
		tlMinUs = tlMaxUs - 7 * frameUs;
	}

	if (tlMaxUs == tlMinUs) {
		tlMinUs -= 1.0;
	}

	struct timeUnit_t {
		double us;
		const char* label;
	};

	const bool hasDebugger = Sys_IsDebuggerAttached();
	if (hasDebugger) {
		if (ImGui::Button("Break Debugger")) {
			__debugbreak();
		}
		ImGui::SameLine();
	}

	for (uint32_t t = 0; t < cl_prof.threadCount; t++) {
		profileThread_t& thread = *cl_prof.threads[t];
		if (t == 0 && hasDebugger) {
			ImGui::Dummy(ImVec2(ImGui::GetFontSize() * 4.0f, 0.0f));
			ImGui::SameLine();
		}
		ImGui::Checkbox(thread.name, &thread.drawTimeline);
		ImGui::SameLine();
	}
	ImGui::NewLine();

	const int64_t tlMinUsI64 = (int64_t)floor(tlMinUs);
	const int64_t tlMaxUsI64 = (int64_t)ceil(tlMaxUs);
	const ImVec2 avail = ImGui::GetContentRegionAvail();
	const ImVec2 cursorPosWs = ImGui::GetCursorPos();
	const ImVec2 windowPosSs = ImGui::GetWindowPos();
	const ImVec2 minSs = ImVec2(windowPosSs.x + cursorPosWs.x, windowPosSs.y + cursorPosWs.y);
	const ImVec2 maxSs = ImVec2(minSs.x + avail.x, minSs.y + avail.y);
	const float availPx = avail.x;
	const float pxPerUs = (maxSs.x - minSs.x) / (float)(tlMaxUs - tlMinUs);
	const float usPerPx = 1.0f / pxPerUs;
	const float fontHeight = ImGui::GetFontSize();
	const float lineDY = ceilf(0.75f * fontHeight);
	const float lineHeight = fontHeight + 2.0f * lineDY;
	const float lineSpacing = fontHeight / 2.0f;
	const ImU32 bgColors[2] = {
		IM_COL32(127, 127, 127, 127),
		IM_COL32(63, 63, 63, 127)
	};
	const timeUnit_t timeUnits[] = {
		{ 0.1, "100 ns" },
		{ 1.0, "1 us" },
		{ 10.0, "10 us" },
		{ 100.0, "100 us" },
		{ 1000.0, "1 ms" },
		{ 10000.0, "10 ms" },
		{ 100000.0, "100 ms" },
		{ 1000000.0, "1 s" },
		{ 10000000.0, "10 s" },
		{ 100000000.0, "100 s" },
		{ 1000000000.0, "1000 s" }
	};

	const char* bgColumnLabel = "1 ms";
	double bgColumnUs = 1000.0;
	for (int i = 0; i < ARRAY_LEN(timeUnits); i++) {
		const double lineCount = (tlMaxUs - tlMinUs) / timeUnits[i].us;
		if (lineCount < 10.0) {
			int index = i;
			if (lineCount < 2.5) {
				index = max(i - 1, 0);
			}
			bgColumnUs = timeUnits[index].us;
			bgColumnLabel = timeUnits[index].label;
			break;
		}
	}
	const float bgColumLabelWidth = ImGui::GetFont()->CalcTextSizeA(fontHeight, FLT_MAX, 0.0f, bgColumnLabel).x;
	int bgColorIndex = (int)floor(tlMinUs / bgColumnUs) % 2;

	ImDrawList* const drawList = ImGui::GetWindowDrawList();
	drawList->PushClipRect(minSs, maxSs, false);

	const int bgColumnCount = (int)ceil((tlMaxUs - tlMinUs) / bgColumnUs);
	if (bgColumnCount <= 25) {
		// background time columns
		for (double us = floor(tlMinUs / bgColumnUs) * bgColumnUs; us < tlMaxUs; us += bgColumnUs) {
			const float x1 = (float)((double)minSs.x + ((us - tlMinUs) * (double)pxPerUs));
			const float x2 = (float)((double)minSs.x + ((us + bgColumnUs - tlMinUs) * (double)pxPerUs));
			const float xText = 0.5f * (x1 + x2 - bgColumLabelWidth);
			drawList->AddRectFilled(ImVec2(x1, minSs.y), ImVec2(x2, maxSs.y), bgColors[bgColorIndex], 0.0f, ImDrawFlags_None);
			drawList->AddText(ImVec2(xText, maxSs.y - 2.0f * fontHeight), IM_COL32_WHITE, bgColumnLabel);
			bgColorIndex ^= 1;
		}
	}

#if 0
	// frame delimiters
	for(int f = 0; f < MAX_FRAMES; f++)
	{
		const profileFrame_t& frame = cl_prof.frames[f];
		if(frame.end < tlMinUsI64 || frame.begin > tlMaxUsI64)
		{
			continue;
		}

		const double minUs = (double)frame.begin;
		const float x1 = (float)((double)minSs.x + ((minUs - tlMinUs) * (double)pxPerUs));
		const char* const label = va("%d", (int)frame.frameIndex);
		const float y1 = maxSs.y - 5.0f * fontHeight;
		const ImU32 color = IM_COL32(255, 255, 0, 255);
		drawList->AddRectFilled(ImVec2(x1 - 1.0f, minSs.y), ImVec2(x1 + 1.0f, maxSs.y), color, 0.0f, ImDrawFlags_None);
		drawList->AddText(ImVec2(x1 + 2.0f * fontHeight, y1), color, label);
	}
#endif

	// main thread moment events
	if (!isZoomedOut && mainThread.drawTimeline) {
		for (int f = 0; f < MAX_FRAMES; f++) {
			const profileFrame_t& frame = mainThread.frames[f];
			if (frame.end < tlMinUsI64 || frame.begin > tlMaxUsI64) {
				continue;
			}

			for (uint32_t e = 0; e < frame.eventCount; e++) {
				const uint32_t eventIndex = (frame.firstEventIndex + e) % MAX_EVENTS;
				const profileEvent_t& event = mainThread.events[eventIndex];
				if (event.type != PET_MOMENT) {
					continue;
				}

				const float w = 2.0f;
				const float x1 = (float)((double)minSs.x + ((double)event.begin - tlMinUs) * (double)pxPerUs);
				drawList->AddRectFilled(ImVec2(x1 - w, minSs.y), ImVec2(x1 + w, maxSs.y), IM_COL32(255, 127, 0, 255), 0.0f, ImDrawFlags_None);
				if (ImGui::IsMouseHoveringRect(ImVec2(x1 - 2.0f * w, minSs.y), ImVec2(x1 + 2.0f * w, maxSs.y), false)) {
					ImGui::BeginTooltip();
					ImGui::Text(GetEventName(event));
					ImGui::EndTooltip();
				}
			}
		}
	}

	// duration events for all threads
	static int verticalOffset = 0;
	int threadBaseDepth = verticalOffset;
	int maxDepth = 0;
	for (uint32_t t = 0; t < cl_prof.threadCount; t++) {
		profileThread_t& thread = *cl_prof.threads[t];
		if (!thread.drawTimeline) {
			continue;
		}

		const uint32_t firstEventIndex = FindFirstEventIndex(thread, tlMinUsI64);
		if (firstEventIndex == UINT32_MAX) {
			continue;
		}

		// annotate threads
		{
			const float x1 = minSs.x;
			const float x2 = maxSs.x;
			const float y1 = minSs.y + threadBaseDepth * (lineHeight + lineSpacing) + 0.5f * lineHeight;
			const float y2 = y1 + 1.0f;
			drawList->AddRectFilled(ImVec2(x1, y1), ImVec2(x2, y2), IM_COL32(255, 255, 0, 255), 0.0f, ImDrawFlags_None);
			drawList->AddText(ImVec2(x1, y1 + 2.0f), IM_COL32_WHITE, thread.name);
			threadBaseDepth++;
			maxDepth++;
		}

		int threadMaxDepth = 0;
		for (uint32_t e = firstEventIndex; e < thread.eventWriteIndex; e++) {
			const uint32_t eventIndex = e % MAX_EVENTS;
			const profileEvent_t& event = thread.events[eventIndex];
			if (event.type != PET_DURATION || event.name == NULL) {
				continue;
			}
			if (event.begin > tlMaxUsI64) {
				break;
			}

			threadMaxDepth = max(threadMaxDepth, (int)event.depth);
			const float x1f = (float)((double)minSs.x + ((double)event.begin - tlMinUs) * (double)pxPerUs);
			const float x2f = (float)((double)minSs.x + ((double)event.end - tlMinUs) * (double)pxPerUs);
			const float x1 = floorf(x1f);
			const float x2 = max(ceilf(x2f), x1 + 1.0f);
			const float y1 = minSs.y + (threadBaseDepth + (int)event.depth) * (lineHeight + lineSpacing);
			const float y2 = y1 + lineHeight;
			const float x1c = max(x1, minSs.x);
			const float x2c = min(x2, maxSs.x);
			const char* const eventName = GetEventName(event);
			float w = ImGui::GetFont()->CalcTextSizeA(fontHeight, FLT_MAX, 0.0f, eventName).x;
			bool drawText = w < (x2c - x1c - fontHeight);
			const char* text = eventName;
			char truncatedText[256];
			const int l = min((int)strlen(text), (int)sizeof(truncatedText) - 1);
			if (!drawText && l >= 2) {
				text = truncatedText;
				Q_strncpyz(truncatedText, eventName, sizeof(truncatedText));
				for (int i = 1; i < l; i++) {
					truncatedText[l - 1 - i] = '\0';
					w = ImGui::GetFont()->CalcTextSizeA(fontHeight, FLT_MAX, 0.0f, truncatedText).x;
					if (w < (x2c - x1c - fontHeight)) {
						drawText = true;
						break;
					}
				}
			}
			if (!isZoomedOut || event.depth == 0) {
				drawList->AddRectFilled(ImVec2(x1, y1), ImVec2(x2, y2), IM_COL32(63, 31, 31, 255), 0.0f, ImDrawFlags_None);
				if (drawText) {
					const float xText = 0.5f * (x1c + x2c - w);
					drawList->PushClipRect(ImVec2(x1, y1), ImVec2(x2, y2), true);
					drawList->AddText(ImVec2(xText, y1 + lineDY), IM_COL32_WHITE, text, NULL);
					drawList->PopClipRect();
				}
				drawList->AddRect(ImVec2(x1, y1), ImVec2(x2, y2), IM_COL32(255, 127, 0, 255), 0.0f, ImDrawFlags_None, 1.0f);
			}
			const bool hovered = ImGui::IsMouseHoveringRect(ImVec2(x1, y1), ImVec2(x2, y2), false);
			if (!isZoomedOut && hovered) {
				ImGui::BeginTooltip();
				ImGui::Text("%s: %.3f ms", eventName, (event.end - event.begin) / 1000.0f);
				ImGui::Text("EID: %d", (int)eventIndex);
				ImGui::EndTooltip();
			}
			// as of v1.92.4, IsMouseDoubleClicked doesn't return true only on the frame when the button was released
			// this is why using IsMouseClicked is needed
			if (hovered &&
			    ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) &&
			    ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
				ZoomOnTimeRange(event.begin, event.end);
			}
		}

		threadBaseDepth += threadMaxDepth + 1;
		maxDepth += threadMaxDepth + 1;
	}

	drawList->PopClipRect();

	if (ImGui::IsMouseHoveringRect(minSs, maxSs, false)) {
		const ImVec2 cursorPosSs = ImGui::GetMousePos();
		const float cursorPosPc = saturate((cursorPosSs.x - minSs.x) / availPx);
		const double cursorPosUs = tlMinUs + (tlMaxUs - tlMinUs) * (double)cursorPosPc;
		const float wheelDelta = ImGui::GetIO().MouseWheel;
		const bool shiftDown = ImGui::IsKeyDown(ImGuiMod_Shift);

		if ((tlMaxUs - tlMinUs) != recordedUs &&
		    ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
			const float px = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x;
			const double us = (double)px * (double)usPerPx;
			tlMinUs -= us;
			tlMaxUs -= us;
			ImGui::ResetMouseDragDelta(ImGuiMouseButton_Left);
		}

		if (ImGui::IsKeyPressed(ImGuiKey_KeypadAdd) ||
		    (wheelDelta > 0.0f && !shiftDown)) {
			const double oldRangeUs = tlMaxUs - tlMinUs;
			const double newRangeUs = max(oldRangeUs / 1.5, 1.0);
			const double leftSideUs = (double)cursorPosPc * newRangeUs;
			tlMinUs = cursorPosUs - leftSideUs;
			tlMaxUs = tlMinUs + newRangeUs;
		} else if (ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract) ||
		           (wheelDelta < 0.0f && !shiftDown)) {
			const double oldRangeUs = tlMaxUs - tlMinUs;
			const double newRangeUs = min(oldRangeUs * 1.5, (double)recordedUs);
			const double leftSideUs = (double)cursorPosPc * newRangeUs;
			tlMinUs = cursorPosUs - leftSideUs;
			tlMaxUs = tlMinUs + newRangeUs;
		} else if (wheelDelta > 0.0f && shiftDown) {
			verticalOffset++;
			verticalOffset = min(verticalOffset, 0);
		} else if (wheelDelta < 0.0f && shiftDown) {
			const int maxVerticalOffset = max(maxDepth - 1, 0);
			verticalOffset--;
			verticalOffset = max(verticalOffset, -maxVerticalOffset);
		} else if (ImGui::IsKeyPressed(ImGuiKey_G, false) ||
		           ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
			OpenTab(TAB_GRAPHS);
		}
	}

	tlMinUs = max(tlMinUs, (double)recordedMinUs);
	tlMaxUs = min(tlMaxUs, (double)recordedMaxUs);
}

static void DrawGraphs(double& tlMinUs, double& tlMaxUs)
{
	struct FrameValueComboEntry {
		int index;
		const char* title;
	};
	const FrameValueComboEntry frameValueComboEntries[] = {
		// PFV_PRESENT_TO_PRESENT is excluded on purpose...
		{ PFV_CAP_SLEEP_DELAY, "Cap sleep" },
		{ PFV_CAP_TO_INPUT_DELAY, "Cap to input" },
		{ PFV_CAP_TO_CL_DELAY, "Cap to client" },
		{ PFV_CUSTOM, "Custom##stats" }
	};

	static bool autoFitX = true;
	static bool autoFitY = false;
	static int frameValueIndex = PFV_CAP_SLEEP_DELAY;
	static bool drawControls = true;

	int comboTitleIndex = 0;
	for (int i = 0; i < ARRAY_LEN(frameValueComboEntries); i++) {
		if (frameValueComboEntries[i].index == frameValueIndex) {
			comboTitleIndex = i;
			break;
		}
	}

	profileThread_t& mainThread = GetThreadData();

	stats_t stats = {};
	int delays[MAX_FRAMES];
	for (int f = 0; f < MAX_FRAMES; f++) {
		delays[f] = mainThread.frames[f].values[frameValueIndex];
	}
	Com_StatsFromArray(delays, MAX_FRAMES, &stats);

	if (drawControls) {
		ImGui::BeginGroup();
		ImGui::Checkbox("Paused", &cl_prof.paused);
		ImGui::SameLine();
		ImGui::Checkbox("Positive deltas only", &cl_prof.positiveFrameDeltaOnly);
		ImGui::SameLine();
		ImGui::Checkbox("Auto-fit X", &autoFitX);
		ImGui::SameLine();
		ImGui::Checkbox("Auto-fit Y", &autoFitY);
		ImGui::SameLine(0.0f, ImGui::GetFontSize() * 4.0f);
		if (ImGui::Button("Hide controls")) {
			drawControls = false;
		}
		DrawSearchFilter(cl_prof.eventNameFilter, sizeof(cl_prof.eventNameFilter), false);
		ImGui::SameLine();
		ImGui::Text("(Main thread only)");
		ImGui::Text("Auto-pause mode: ");
		ImGui::SameLine();
		ImGui::RadioButton("Inactive", &cl_prof.autoPause, AP_INACTIVE);
		ImGui::SameLine();
		ImGui::RadioButton("Full delay", &cl_prof.autoPause, AP_FULL_DELAY);
		ImGui::SameLine();
		ImGui::RadioButton("Custom filter##pause", &cl_prof.autoPause, AP_CUSTOM_FILTER);
		ImGui::Indent();
		ImGui::Text("Threshold: ");
		ImGui::SameLine();
		ImGui::InputInt("##auto-pause threshold", &cl_prof.autoPauseThreshold, 100, 1000, ImGuiInputTextFlags_None);
		ImGui::Checkbox("Open timeline", &cl_prof.autoPauseTimelineSwitch);
		ImGui::Unindent();
		ImGui::EndGroup();

		ImGui::SameLine();

		ImGui::BeginGroup();
		ImGui::Text("Stats: ");
		ImGui::SameLine();
		if (ImGui::BeginCombo("##ComboStats", frameValueComboEntries[comboTitleIndex].title, ImGuiComboFlags_WidthFitPreview)) {
			for (int i = 0; i < ARRAY_LEN(frameValueComboEntries); i++) {
				if (ImGui::Selectable(frameValueComboEntries[i].title, frameValueComboEntries[i].index == frameValueIndex, ImGuiSelectableFlags_None)) {
					frameValueIndex = frameValueComboEntries[i].index;
				}
			}

			ImGui::EndCombo();
		}
		const int tableFlags =
		    ImGuiTableFlags_RowBg |
		    ImGuiTableFlags_Borders |
		    ImGuiTableFlags_SizingFixedFit;
		if (ImGui::BeginTable("Stats", 1, tableFlags)) {
			//TableRow(1, va("Minimum  %7d us", (int)stats.minimum));
			//TableRow(1, va("Maximum  %7d us", (int)stats.maximum));
			TableRow(1, va("Average  %7d us", (int)stats.average));
			TableRow(1, va("Median   %7d us", (int)stats.median));
			TableRow(1, va("Std Dev  %7d us", (int)stats.stdDev));
			//TableRow(1, va("99th Pc  %7d us", (int)stats.percentile99));
			TableRow(1, va("1 rej    %7d us", (int)delays[1]));
			TableRow(1, va("2 rej    %7d us", (int)delays[2]));
			TableRow(1, va("3 rej    %7d us", (int)delays[3]));
			ImGui::EndTable();
		}
		ImGui::EndGroup();
	} else {
		if (ImGui::Button("Show controls")) {
			drawControls = true;
		}
	}

	int pxTotal = -1;
	if (!autoFitX) {
		const int pxPerFrame = 6;
		pxTotal = MAX_FRAMES * pxPerFrame;
	}
	if (ImPlot::BeginPlot("Frame Times", ImVec2(pxTotal, -1), ImPlotFlags_NoMenus | ImPlotFlags_NoMouseText)) {
		static double maxDurationMS = 1.0;
		const double barSize = 0.75;
		//const int linePlotFlags = ImPlotLineFlags_Segments | ImPlotLineFlags_Shaded;
		const int barPlotFlags = ImPlotBarsFlags_None;
		const int axisFlags = 0; // ImPlotAxisFlags_NoTickLabels
		const int axisFlagsY = ImPlotAxisFlags_AutoFit;
		ImPlot::SetupAxes(NULL, NULL, axisFlags, axisFlagsY);
		ImPlot::SetupAxisLimits(ImAxis_X1, 0, MAX_FRAMES, ImGuiCond_Always);
		if (!autoFitY) {
			ImPlot::SetupAxisLimits(ImAxis_Y1, 0.0, maxDurationMS, ImGuiCond_Always);
		}

		//ImPlot::SetNextFillStyle(IMPLOT_AUTO_COL, 1.0f);
		//ImPlot::SetNextLineStyle(IMPLOT_AUTO_COL, 1.0f);

		ImPlot::PlotBarsG(" Frame Delta", &ImPlotCb_FrameTimeDelta, NULL, MAX_FRAMES, barSize, barPlotFlags);
		ImPlot::PlotBarsG(" Cap Sleep", &ImPlotCb_FrameValue<PFV_CAP_SLEEP_DELAY>, NULL, MAX_FRAMES, barSize, barPlotFlags);
		ImPlot::PlotBarsG(" Cap to Input", &ImPlotCb_FrameValue<PFV_CAP_TO_INPUT_DELAY>, NULL, MAX_FRAMES, barSize, barPlotFlags);
		ImPlot::PlotBarsG(" Cap to Client", &ImPlotCb_FrameValue<PFV_CAP_TO_CL_DELAY>, NULL, MAX_FRAMES, barSize, barPlotFlags);
		ImPlot::PlotBarsG(" Custom", &ImPlotCb_FrameValue<PFV_CUSTOM>, NULL, MAX_FRAMES, barSize, barPlotFlags);

		if (ImPlot::IsPlotHovered()) {
			const int x = (int)ImPlot::GetPlotMousePos().x;
			if (x >= 0 && x < MAX_FRAMES) {
				ImPlotPoint mouse = ImPlot::GetPlotMousePos();
				mouse.x = floor(mouse.x);
				const float edgeL = ImPlot::PlotToPixels(mouse.x - 0.5, mouse.y).x;
				const float edgeR = ImPlot::PlotToPixels(mouse.x + 0.5, mouse.y).x;
				const float edgeT = ImPlot::GetPlotPos().y;
				const float edgeB = edgeT + ImPlot::GetPlotSize().y;
				ImPlot::PushPlotClipRect();
				ImDrawList* const drawList = ImPlot::GetPlotDrawList();
				drawList->AddRectFilled(ImVec2(edgeL, edgeT), ImVec2(edgeR, edgeB), IM_COL32(255, 255, 0, 64));
				ImPlot::PopPlotClipRect();

				const int frameIndex = ((int)mainThread.frameWriteIndex + x) % MAX_FRAMES;
				const profileFrame_t& frame = mainThread.frames[frameIndex];
				ImGui::BeginTooltip();
				ImGui::Text("Frame: %d (%d)", (int)frame.frameIndex, (int)frame.frameIndex % (int)ARRAY_LEN(mainThread.frames));
				ImGui::Text("Full frame   : %6d us", (int)(frame.end - frame.begin));
				ImGui::Text("Cap sleep    : %6d us", (int)frame.values[PFV_CAP_SLEEP_DELAY]);
				ImGui::Text("Cap to input : %6d us", (int)frame.values[PFV_CAP_TO_INPUT_DELAY]);
				ImGui::Text("Cap to client: %6d us", (int)frame.values[PFV_CAP_TO_CL_DELAY]);
				ImGui::Text("Present to Pr: %6d us", (int)frame.values[PFV_PRESENT_TO_PRESENT]);
				ImGui::Text("Custom       : %6d us", (int)frame.values[PFV_CUSTOM]);
				ImGui::EndTooltip();

				if (cl_prof.paused && ImGui::IsMouseClicked(ImGuiMouseButton_Left, false)) {
					ZoomOnTimeRange(frame.begin, frame.end);
				}
			}

			if (ImGui::IsKeyPressed(ImGuiKey_P, false) ||
			    ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
				TogglePause();
			}

			if (ImGui::IsKeyPressed(ImGuiKey_T, false)) {
				OpenTab(TAB_TIMELINE);
			}

			if (ImGui::IsKeyPressed(ImGuiKey_KeypadAdd)) {
				if (maxDurationMS > 0.125) {
					maxDurationMS /= 2.0;
				}
			} else if (ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract)) {
				if (maxDurationMS < 8.0) {
					maxDurationMS *= 2.0;
				}
			}
		}

		ImPlot::EndPlot();
	}
}

static void DrawFunctions()
{
	if (cl_prof.functionCount <= 1) {
		ImGui::Text("No functions found");
		return;
	}

	ImGui::BeginGroup();

	ImGui::Text("Functions:");

	static uint32_t selectedIndex = 0;
	const char* const longestName = "XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX";
	const float maxWidth = ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), FLT_MAX, 0.0f, longestName).x;
	const int childWidth = (int)ceilf(maxWidth);
	const int childFlags = ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeX;
	const int windowFlags = ImGuiWindowFlags_None;
	if (ImGui::BeginChild("Duration Events", ImVec2(childWidth, 0), childFlags | ImGuiChildFlags_FrameStyle, windowFlags)) {
		for (uint32_t f = 0; f < cl_prof.functionCount - 1; f++) {
			const profileFunction_t& function = cl_prof.functions[cl_prof.sortedFunctionIndices[f]];
			const bool selected = f == selectedIndex;
			const int selectableFlags = selected ? ImGuiSelectableFlags_Highlight : ImGuiSelectableFlags_None;
			if (ImGui::Selectable(function.name, selected, selectableFlags)) {
				selectedIndex = f;
			}
		}

		ImGui::EndChild();
	}

	ImGui::EndGroup();

	ImGui::SameLine();

	if (selectedIndex >= 0 && selectedIndex < cl_prof.functionCount - 1) {
		if (ImGui::BeginChild("Function", ImVec2(0, 0), childFlags, windowFlags)) {
			const profileFunction_t& function = cl_prof.functions[cl_prof.sortedFunctionIndices[selectedIndex]];

			ImGui::Text("Function: ");
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.5f, 1.0f), function.name);

			ImGui::Text("Children:");
			uint16_t childIndex = function.firstChildIndex;
			while (childIndex > 0) {
				ImGui::SameLine();
				if (ImGui::Button(cl_prof.functions[childIndex].name)) {
					for (uint32_t f = 0; f < cl_prof.functionCount - 1; f++) {
						if (cl_prof.sortedFunctionIndices[f] == childIndex) {
							selectedIndex = f;
							break;
						}
					}
				}
				childIndex = cl_prof.functions[childIndex].nextChildIndex;
			}

			const int tableFlags =
			    ImGuiTableFlags_RowBg |
			    ImGuiTableFlags_Borders |
			    ImGuiTableFlags_SizingFixedFit;
			if (ImGui::BeginTable("Stats", 1, tableFlags)) {
				TableRow(1, va("Calls    %7d", (int)function.callCount));
				TableRow(1, va("Total    %7d us", (int)function.durationSum));
				TableRow(1, va("Minimum  %7d us", (int)function.durationMin));
				TableRow(1, va("Average  %7d us", (int)function.durationAvg));
				TableRow(1, va("Maximum  %7d us", (int)function.durationMax));
				TableRow(1, va("Median   %7d us", (int)function.durationMed));
				TableRow(1, va("Std Dev  %7d us", (int)function.durationStdDev));
				TableRow(1, va("Avg/Frm  %7d us", (int)function.durationSum / MAX_FRAMES));

				ImGui::EndTable();
			}
		}
		ImGui::EndChild();
	}
}

void Prof_Init()
{
	memset(&cl_prof, 0, sizeof(cl_prof));
	cl_prof.functionCount = 1; // index 0 is invalid
	cl_prof.autoPauseCounter = -1;

	Prof_InitThread("Main thread");
	cl_profThread->mainThread = true;
}

static const cmdTableItem_t prof_cmds[] = {
	{ "prof_togglePause", TogglePause, NULL, NULL }
};

void Prof_RegisterCommands()
{
	Cmd_RegisterTable(prof_cmds, ARRAY_LEN(prof_cmds), MODULE_CLIENT);
}

void Prof_InitThread(const char* name)
{
	Q_assert(cl_profThread == NULL);
	profileThread_t* const thread = (profileThread_t*)malloc(sizeof(profileThread_t));
	memset(thread, 0, sizeof(*thread));
	Q_strncpyz(thread->name, name, sizeof(thread->name));
	thread->drawTimeline = true;
	cl_prof.threads[cl_prof.threadCount++] = thread;
	cl_profThread = thread;
}

void Prof_ShutDownThread()
{
	profileThread_t* const threadPtr = &GetThreadData();
	const uint32_t threadCount = cl_prof.threadCount;
	for (uint32_t t = 0; t < threadCount; t++) {
		if (cl_prof.threads[t] == threadPtr) {
			if (t < threadCount - 1) {
				cl_prof.threads[t] = cl_prof.threads[threadCount - 1];
			}
			cl_prof.threadCount = threadCount - 1;
			break;
		}
	}
}

void Prof_NewFrame()
{
	if (cl_prof.paused) {
		return;
	}

	profileThread_t& thread = GetThreadData();
	if (!thread.mainThread) {
		Q_assert(!"Prof_NewFrame called outside the main thread");
		return;
	}
	Q_assert(thread.depth == 0);

	static int64_t prevFrameStart = INT64_MIN;
	const int64_t now = Sys_Microseconds();
	const uint32_t f = thread.frameWriteIndex % MAX_FRAMES;

	profileFrame_t& frame = thread.frames[f];
	frame.begin = prevFrameStart != INT64_MIN ? prevFrameStart : now;
	frame.end = now;
	frame.firstEventIndex = thread.frameFirstEventIndex;
	frame.eventCount = thread.eventWriteIndex - thread.frameFirstEventIndex;
	frame.frameIndex = cl_prof.frameIndex;
	frame.values[PFV_CUSTOM] = 0;
	for (uint32_t i = 0; i < frame.eventCount; i++) {
		const uint32_t e = (frame.firstEventIndex + i) % MAX_EVENTS;
		const profileEvent_t& event = thread.events[e];
		if (event.type == PET_DURATION && ApplySearchFilter(event.name, cl_prof.eventNameFilter, false)) {
			frame.values[PFV_CUSTOM] += (int32_t)(event.end - event.begin);
		}
	}

	thread.frameWriteIndex++;
	thread.frameFirstEventIndex = thread.eventWriteIndex;
	thread.depth = 0;

	prevFrameStart = frame.end;

	cl_prof.frameIndex++;

	if (!cl_prof.paused) {
		if (cl_prof.autoPauseCounter >= 0) {
			cl_prof.autoPauseCounter--;
		}
		if (cl_prof.autoPauseCounter == 0) {
			Pause();
			if (cl_prof.autoPauseTimelineSwitch) {
				profileFrame_t& badFrame = thread.frames[cl_prof.autoPauseFrameIndex];
				ZoomOnTimeRange(badFrame.begin, badFrame.end);
			}
		}
	}

	if (!cl_prof.paused) {
		bool wantPause = false;
		if (cl_prof.autoPause == AP_CUSTOM_FILTER &&
		    cl_prof.autoPauseThreshold > 0 &&
		    frame.values[PFV_CUSTOM] >= cl_prof.autoPauseThreshold) {
			wantPause = true;
		} else if (cl_prof.autoPause == AP_FULL_DELAY &&
		           cl_prof.autoPauseThreshold > 0 &&
		           frame.values[PFV_CAP_TO_INPUT_DELAY] >= cl_prof.autoPauseThreshold) {
			wantPause = true;
		}
		if (wantPause && cl_prof.autoPauseCounter < 0) {
			cl_prof.autoPauseFrameIndex = (int)f;
			cl_prof.autoPauseCounter = 2;
		}
	}
}

void Prof_BeginDuration(const char* name, int32_t index)
{
	if (cl_prof.paused) {
		return;
	}

	profileThread_t& thread = GetThreadData();
	const int64_t time = Sys_Microseconds();
	const uint32_t e = thread.eventWriteIndex % MAX_EVENTS;

	profileEvent_t& event = thread.events[e];
	event.frameIndex = cl_prof.frameIndex;
	event.depth = (uint16_t)thread.depth;
	event.name = name;
	event.begin = time;
	event.end = time;
	event.type = PET_DURATION;
	event.userIndex = index;

	thread.depth = min(thread.depth, (uint32_t)MAX_DEPTH - 1);
	thread.durationIndexStack[thread.depth] = e;
	thread.eventWriteIndex++;
	thread.depth++;
}

void Prof_EndDuration()
{
	if (cl_prof.paused) {
		return;
	}

	profileThread_t& thread = GetThreadData();
	thread.depth = (uint32_t)max((int)thread.depth - 1, 0);
	const uint32_t e = thread.durationIndexStack[thread.depth];

	profileEvent_t& event = thread.events[e];
	event.end = Sys_Microseconds();
}

void Prof_Moment(const char* name, int64_t timeUS, int32_t index)
{
	if (cl_prof.paused) {
		return;
	}

	profileThread_t& thread = GetThreadData();
	const int64_t time = timeUS > 0 ? timeUS : Sys_Microseconds();
	const uint32_t e = thread.eventWriteIndex % MAX_EVENTS;

	profileEvent_t& event = thread.events[e];
	event.frameIndex = cl_prof.frameIndex;
	event.depth = 0;
	event.name = name;
	event.begin = time;
	event.end = time; // no need to check for the type before accessing end
	event.type = PET_MOMENT;
	event.userIndex = index;

	thread.eventWriteIndex++;
}

void Prof_SetFrameValue(profilerFrameValue_t index, int value)
{
	if (cl_prof.paused) {
		return;
	}

	if ((uint32_t)index >= (uint32_t)PFV_COUNT) {
		Q_assert(!"Prof_SetFrameValue called with invalid value index");
		return;
	}

	profileThread_t& thread = GetThreadData();
	if (!thread.mainThread) {
		Q_assert(!"Prof_SetFrameValue called outside the main thread");
		return;
	}

	const uint32_t f = thread.frameWriteIndex % MAX_FRAMES;
	thread.frames[f].values[index] = value;
}

void Prof_DrawGUI()
{
	PROF_DurationScope();

	static bool windowActive = false;
	ToggleBooleanWithShortcut(windowActive, ImGuiKey_P, ShortcutOptions::Global);
	GUI_AddMainMenuItem(GUI_MainMenu::Perf, "Profiler...", "Ctrl+Shift+P", &windowActive);
	if (!windowActive) {
		return;
	}

	static bool fullScreen = false;
	const ImGuiViewport* const viewport = ImGui::GetMainViewport();
	if (fullScreen) {
		ImGui::SetNextWindowPos(viewport->WorkPos);
		ImGui::SetNextWindowSize(viewport->WorkSize);
	} else {
		const float dy = floorf(viewport->WorkSize.y / 2.0f);
		ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x, viewport->WorkPos.y + dy));
		ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, viewport->WorkSize.y - dy));
	}

	const int windowFlags =
	    ImGuiWindowFlags_NoTitleBar |
	    ImGuiWindowFlags_NoResize |
	    ImGuiWindowFlags_NoMove |
	    ImGuiWindowFlags_NoCollapse |
	    ImGuiWindowFlags_HorizontalScrollbar;
	if (ImGui::Begin("Profiler", NULL, windowFlags)) {
		if (ImGui::BeginTabBar("Profiler Tabs", ImGuiTabBarFlags_None)) {
			if (BeginTabItem(TAB_GRAPHS, "Graphs")) {
				DrawGraphs(cl_prof.tlMinUs, cl_prof.tlMaxUs);
				ImGui::EndTabItem();
			}

			if (BeginTabItem(TAB_TIMELINE, "Timeline")) {
				Pause();
				DrawTimeline();
				ImGui::EndTabItem();
			}

			if (BeginTabItem(TAB_FUNCTIONS, "Functions")) {
				Pause();
				DrawFunctions();
				ImGui::EndTabItem();
			}

			if (ImGui::TabItemButton(fullScreen ? "Minimize" : "Maximize", ImGuiTabItemFlags_Trailing)) {
				fullScreen = !fullScreen;
			}

			if (ImGui::TabItemButton("Close", ImGuiTabItemFlags_Trailing)) {
				windowActive = false;
			}

			ImGui::EndTabBar();
		}
	}
	ImGui::End();
}

#endif
