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
// volumetric lighting: inject particles into the extinction volume


#include "common.hlsli"
#include "scene_view.h.hlsli"
#define VOXEL_SUPERSAMPLING_2X
#include "vl_common.h.hlsli"


cbuffer RootConstants
{
	uint3 tileScale;
	uint particleBufferIndex;
	uint particleCount;
	uint extinctionTextureIndex;
	uint tileBufferIndex;
	uint tileCount;
	float extinctionWorldScale;
}

[numthreads(512, 1, 1)]
void cs(uint3 dtid : SV_DispatchThreadID, uint gidx : SV_GroupIndex)
{
	uint tileIndex = dtid.x / 512;
	if(tileIndex >= tileCount)
	{
		return;
	}

	RWStructuredBuffer<uint3> tileBuffer = ResourceDescriptorHeap[tileBufferIndex];
	RWTexture3D<float> extinctionTexture = ResourceDescriptorHeap[extinctionTextureIndex];
	uint3 textureSize = GetTextureSize(extinctionTexture);
	uint3 tileCornerIndex = tileBuffer[tileIndex];
	uint3 tileThreadIndex = UnflattenIndex(gidx, tileScale);
	uint3 id = tileCornerIndex * tileScale + tileThreadIndex;
	if(any(id >= textureSize))
	{
		return;
	}

	StructuredBuffer<Particle> particleBuffer = ResourceDescriptorHeap[particleBufferIndex];
	SceneView scene = GetSceneView();

	float3 textureSizeF = float3(textureSize);
	float3 tcBase = (float3(id) + float3(0.5, 0.5, 0.5)) / textureSizeF;
	float accumExtinction = 0.0;
	for(uint i = 0; i < particleCount; i++)
	{
		Particle particle = particleBuffer[i];
		float extinction = particle.absorption;
		[flatten]
		if(particle.isEmissive == 0)
		{
			extinction += Brightness(particle.scattering);
		}

		float particleCoverage = 0.0;
		for(uint s = 0; s < VoxelSampleCount; s++)
		{
			float3 tcSample = tcBase + VoxelSamples[s] / textureSizeF;
			float3 position = scene.ExtinctionTCToWorldSpace(tcSample, textureSizeF, extinctionWorldScale);
			float dist = distance(position, particle.position);
			if(dist >= particle.radius)
			{
				continue;
			}

			float coverage = sqrt(saturate(1.0 - dist / particle.radius));
			particleCoverage += coverage;
		}
		particleCoverage /= float(VoxelSampleCount);

		accumExtinction += particleCoverage * extinction;
	}

	if(accumExtinction > 0.0)
	{
		extinctionTexture[id] += accumExtinction;
	}
}
