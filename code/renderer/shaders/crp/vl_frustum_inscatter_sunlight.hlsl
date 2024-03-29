/*
===========================================================================
Copyright (C) 2024 Gian 'myT' Schellenbaum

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
// volumetric lighting: accumulates in-scattered sunlight


#include "common.hlsli"
#include "scene_view.h.hlsli"
#include "raytracing.h.hlsli"


cbuffer RootConstants
{
	uint materialTextureAIndex;
	uint materialTextureBIndex;
	uint scatterExtTextureIndex;
	uint sunlightVisTextureIndex;
}

float FroxelSize(uint3 index, float3 textureSize, SceneView scene)
{
	float3 tcBase = (float3(index) + float3(0.5, 0.5, 0.5)) / textureSize;
	float3 halfTexel = float3(0.5, 0.5, 0.5) / textureSize;
	float3 posL = scene.FroxelTCToWorldSpace(tcBase + float3(-halfTexel.x, 0, 0), textureSize);
	float3 posR = scene.FroxelTCToWorldSpace(tcBase + float3( halfTexel.x, 0, 0), textureSize);
	float w = distance(posL, posR);
	float3 posU = scene.FroxelTCToWorldSpace(tcBase + float3(0,  halfTexel.y, 0), textureSize);
	float3 posD = scene.FroxelTCToWorldSpace(tcBase + float3(0, -halfTexel.y, 0), textureSize);
	float h = distance(posU, posD);
	float3 posF = scene.FroxelTCToWorldSpace(tcBase + float3(0, 0,  halfTexel.z), textureSize);
	float3 posB = scene.FroxelTCToWorldSpace(tcBase + float3(0, 0, -halfTexel.z), textureSize);
	float d = distance(posF, posB);
	float size = max3(w, h, d);

	return size;
}

[numthreads(4, 4, 4)]
void cs(uint3 id : SV_DispatchThreadID)
{
	RWTexture3D<float4> scatterExtTexture = ResourceDescriptorHeap[scatterExtTextureIndex];
	uint3 textureSize = GetTextureSize(scatterExtTexture);
	if(any(id >= textureSize))
	{
		return;
	}

	RWTexture3D<float4> materialTextureA = ResourceDescriptorHeap[materialTextureAIndex];
	RWTexture3D<float4> materialTextureB = ResourceDescriptorHeap[materialTextureBIndex];
	RWTexture3D<float> sunlightVisTexture = ResourceDescriptorHeap[sunlightVisTextureIndex];
	SceneView scene = GetSceneView();
	float froxelSize = FroxelSize(id, float3(textureSize), scene);
	SunVShadowCascade cascade = scene.GetSunVShadowCascade(froxelSize);

	float3 positionWS = scene.FroxelIndexToWorldSpace(id, textureSize);
	float visOpaque = sunlightVisTexture[id];
	float visVolume = cascade.TransmittanceAt(positionWS);
	float vis = visOpaque * visVolume;
	float2 tc = (float2(id.xy) + float2(0.5, 0.5)) / float2(textureSize.xy);
	float2 ndc = TCToNDC(tc);
	float3 cameraRay = scene.CamerayRay(ndc);
	float cosTheta = dot(-scene.sunDirection, -cameraRay);
	float3 scattering = materialTextureA[id].rgb;
	float anisotropy = materialTextureB[id].a;
	float phase = HenyeyGreenstein(cosTheta, anisotropy);
	float3 inScattering = vis * scene.sunColor * scene.sunIntensity * scattering * phase;

	scatterExtTexture[id].rgb += inScattering;
}
