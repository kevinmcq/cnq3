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
// volumetric lighting: inject particles into the material textures


#include "common.hlsli"
#include "scene_view.h.hlsli"
#define VOXEL_SUPERSAMPLING_2X
#include "vl_common.h.hlsli"


cbuffer RootConstants
{
	uint3 tileScale;
	uint particleBufferIndex;
	uint particleCount;
	uint materialTextureAIndex;
	uint materialTextureBIndex;
	uint materialTextureCIndex;
	uint tileBufferIndex;
	uint tileCount;
}

[numthreads(1024, 1, 1)]
void cs(uint3 dtid : SV_DispatchThreadID, uint gidx : SV_GroupIndex)
{
	uint tileIndex = dtid.x / 1024;
	if(tileIndex >= tileCount)
	{
		return;
	}

	RWStructuredBuffer<uint3> tileBuffer = ResourceDescriptorHeap[tileBufferIndex];
	RWTexture3D<float4> materialTextureA = ResourceDescriptorHeap[materialTextureAIndex];
	uint3 textureSize = GetTextureSize(materialTextureA);
	uint3 tileCornerIndex = tileBuffer[tileIndex];
	uint3 tileThreadIndex = UnflattenIndex(gidx, tileScale);
	uint3 id = tileCornerIndex * tileScale + tileThreadIndex;
	if(any(id >= textureSize))
	{
		return;
	}

	RWTexture3D<float4> materialTextureB = ResourceDescriptorHeap[materialTextureBIndex];
	RWTexture3D<float> materialTextureC = ResourceDescriptorHeap[materialTextureCIndex];
	StructuredBuffer<Particle> particleBuffer = ResourceDescriptorHeap[particleBufferIndex];
	SceneView scene = GetSceneView();

	float3 textureSizeF = float3(textureSize);
	float3 tcBase = (float3(id) + float3(0.5, 0.5, 0.5)) / textureSizeF;
	float4 accumScatterAbs = float4(0, 0, 0, 0);
	float4 accumEmissiveAniso = float4(0, 0, 0, 0);
	float accumCoverage = 0.0;
	for(uint i = 0; i < particleCount; i++)
	{
		Particle particle = particleBuffer[i];
		float3 scattering;
		float3 emissive;
		[flatten]
		if(particle.isEmissive != 0)
		{
			scattering = float3(0, 0, 0);
			emissive = particle.scattering;
		}
		else
		{
			scattering = particle.scattering;
			emissive = float3(0, 0, 0);
		}

		float particleCoverage = 0.0;
		for(uint s = 0; s < VoxelSampleCount; s++)
		{
			float3 tcSample = tcBase + VoxelSamples[s] / textureSizeF;
			float3 position = scene.FroxelTCToWorldSpace(tcSample, textureSizeF);
			float dist = distance(position, particle.position);
			if(dist >= particle.radius)
			{
				continue;
			}

			float coverage = sqrt(saturate(1.0 - dist / particle.radius));
			particleCoverage += coverage;
		}
		particleCoverage /= float(VoxelSampleCount);

		accumScatterAbs += particleCoverage * float4(scattering, particle.absorption);
		accumEmissiveAniso += particleCoverage * float4(emissive, particle.anisotropy);
		accumCoverage += particleCoverage;
	}

	if(accumCoverage > 0.0)
	{
		materialTextureA[id] += accumScatterAbs;
		materialTextureB[id] += accumEmissiveAniso;
		materialTextureC[id] += accumCoverage;
	}
}
