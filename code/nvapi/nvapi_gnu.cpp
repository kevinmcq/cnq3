/*
===========================================================================
Copyright (C) 2026 Gian 'myT' Schellenbaum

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
// Lightweight dynamic loader for nvapi64.dll when linking with MinGW/GNU toolchains
// (the prebuilt nvapi64.lib targets MSVC CRT/RTTI and is incompatible with GNU lld).


#include <Windows.h>
#include "../renderer/d3d12/d3d12.h"
#include <dxgi1_6.h>
#include "nvapi.h"


typedef void* (*PFN_nvapi_QueryInterface)(unsigned int id);

static HMODULE s_nvapiDll = NULL;
static PFN_nvapi_QueryInterface s_queryInterface = NULL;

template <typename FnPtr>
static FnPtr QueryNvAPI(unsigned int id)
{
	if (s_queryInterface == NULL)
	{
		return NULL;
	}
	return (FnPtr)s_queryInterface(id);
}


extern "C" {

NvAPI_Status __cdecl NvAPI_Initialize()
{
	if (s_nvapiDll == NULL)
	{
		s_nvapiDll = LoadLibraryA("nvapi64.dll");
		if (s_nvapiDll == NULL)
		{
			return NVAPI_LIBRARY_NOT_FOUND;
		}
		s_queryInterface = (PFN_nvapi_QueryInterface)GetProcAddress(s_nvapiDll, "nvapi_QueryInterface");
		if (s_queryInterface == NULL)
		{
			FreeLibrary(s_nvapiDll);
			s_nvapiDll = NULL;
			return NVAPI_LIBRARY_NOT_FOUND;
		}
	}

	typedef NvAPI_Status (__cdecl *PFN_Initialize)();
	PFN_Initialize pfn = QueryNvAPI<PFN_Initialize>(0x0150e828u);
	return pfn ? pfn() : NVAPI_API_NOT_INITIALIZED;
}

NvAPI_Status __cdecl NvAPI_Unload()
{
	typedef NvAPI_Status (__cdecl *PFN_Unload)();
	PFN_Unload pfn = QueryNvAPI<PFN_Unload>(0xd22bdd7eu);
	NvAPI_Status status = pfn ? pfn() : NVAPI_API_NOT_INITIALIZED;
	if (status == NVAPI_OK && s_nvapiDll != NULL)
	{
		FreeLibrary(s_nvapiDll);
		s_nvapiDll = NULL;
		s_queryInterface = NULL;
	}
	return status;
}

NvAPI_Status __cdecl NvAPI_GetErrorMessage(NvAPI_Status nr, NvAPI_ShortString szDesc)
{
	typedef NvAPI_Status (__cdecl *PFN_GetErrorMessage)(NvAPI_Status, NvAPI_ShortString);
	PFN_GetErrorMessage pfn = QueryNvAPI<PFN_GetErrorMessage>(0x6c2d048cu);
	return pfn ? pfn(nr, szDesc) : NVAPI_API_NOT_INITIALIZED;
}

NvAPI_Status __cdecl NvAPI_GetInterfaceVersionString(NvAPI_ShortString szDesc)
{
	typedef NvAPI_Status (__cdecl *PFN_GetInterfaceVersionString)(NvAPI_ShortString);
	PFN_GetInterfaceVersionString pfn = QueryNvAPI<PFN_GetInterfaceVersionString>(0x01053fa5u);
	return pfn ? pfn(szDesc) : NVAPI_NO_IMPLEMENTATION;
}

NvAPI_Status __cdecl NvAPI_D3D12_QueryCpuVisibleVidmem(ID3D12Device* pDevice, NvU64* pTotalBytes, NvU64* pFreeBytes)
{
	typedef NvAPI_Status (__cdecl *PFN_Query)(ID3D12Device*, NvU64*, NvU64*);
	PFN_Query pfn = QueryNvAPI<PFN_Query>(0x26322bc3u);
	return pfn ? pfn(pDevice, pTotalBytes, pFreeBytes) : NVAPI_NO_IMPLEMENTATION;
}

NvAPI_Status __cdecl NvAPI_D3D12_EnableRaytracingValidation(ID3D12Device5* pDevice, NVAPI_D3D12_RAYTRACING_VALIDATION_FLAGS flags)
{
	typedef NvAPI_Status (__cdecl *PFN_Enable)(ID3D12Device5*, NVAPI_D3D12_RAYTRACING_VALIDATION_FLAGS);
	PFN_Enable pfn = QueryNvAPI<PFN_Enable>(0x1de5991bu);
	return pfn ? pfn(pDevice, flags) : NVAPI_NO_IMPLEMENTATION;
}

NvAPI_Status __cdecl NvAPI_D3D12_RegisterRaytracingValidationMessageCallback(
	ID3D12Device5* pDevice,
	NVAPI_D3D12_RAYTRACING_VALIDATION_MESSAGE_CALLBACK pfnMessageCallback,
	void* pUserData,
	void** pHandle)
{
	typedef NvAPI_Status (__cdecl *PFN_Register)(ID3D12Device5*, NVAPI_D3D12_RAYTRACING_VALIDATION_MESSAGE_CALLBACK, void*, void**);
	PFN_Register pfn = QueryNvAPI<PFN_Register>(0x8554eb38u);
	return pfn ? pfn(pDevice, pfnMessageCallback, pUserData, pHandle) : NVAPI_NO_IMPLEMENTATION;
}

NvAPI_Status __cdecl NvAPI_D3D12_FlushRaytracingValidationMessages(ID3D12Device5* pDevice)
{
	typedef NvAPI_Status (__cdecl *PFN_Flush)(ID3D12Device5*);
	PFN_Flush pfn = QueryNvAPI<PFN_Flush>(0xb8fb1fcbu);
	return pfn ? pfn(pDevice) : NVAPI_NO_IMPLEMENTATION;
}

}
