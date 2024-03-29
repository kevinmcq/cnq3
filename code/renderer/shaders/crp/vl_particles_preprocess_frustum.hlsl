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
// volumetric lighting: pre-process particles for frustum volume injection


#include "common.hlsli"
#include "scene_view.h.hlsli"


cbuffer RootConstants
{
	uint3 fullResolution;
	uint tileBufferIndex;
	uint3 tileResolution;
	uint particleBufferIndex;
	uint3 tileScale;
	uint particleCount;
}

[numthreads(64, 1, 1)]
void cs(uint3 id : SV_DispatchThreadID)
{
	uint particleIndex = id.x;
	if(particleIndex >= particleCount)
	{
		return;
	}

	StructuredBuffer<Particle> particleBuffer = ResourceDescriptorHeap[particleBufferIndex];
	RWByteAddressBuffer tileBuffer = ResourceDescriptorHeap[tileBufferIndex];
	SceneView scene = GetSceneView();

	Particle particle = particleBuffer[particleIndex];
	float3 P = particle.position;
	float r = particle.radius * 1.0625;
	float3 left = scene.cameraLeft;
	float3 up = scene.cameraUp;
	float3 fwd = scene.cameraForward;
	int3 boxMin;
	int3 boxMax;
	ClearBoundingBox(boxMin, boxMax);
	ExpandBoundingBox(boxMin, boxMax, scene.FroxelWorldSpaceToIndex(P + r * left, fullResolution));
	ExpandBoundingBox(boxMin, boxMax, scene.FroxelWorldSpaceToIndex(P - r * left, fullResolution));
	ExpandBoundingBox(boxMin, boxMax, scene.FroxelWorldSpaceToIndex(P + r * up, fullResolution));
	ExpandBoundingBox(boxMin, boxMax, scene.FroxelWorldSpaceToIndex(P - r * up, fullResolution));
	ExpandBoundingBox(boxMin, boxMax, scene.FroxelWorldSpaceToIndex(P + r * fwd, fullResolution));
	ExpandBoundingBox(boxMin, boxMax, scene.FroxelWorldSpaceToIndex(P - r * fwd, fullResolution));
	boxMin /= int3(tileScale);
	boxMax /= int3(tileScale);
	boxMin = max(boxMin, int3(0, 0, 0));
	boxMax = min(boxMax, int3(tileResolution) - int3(1, 1, 1));
	for(int x = boxMin.x; x <= boxMax.x; x++)
	{
		for(int y = boxMin.y; y <= boxMax.y; y++)
		{
			for(int z = boxMin.z; z <= boxMax.z; z++)
			{
				uint3 tileIndex = uint3(x, y, z);
				uint index = FlattenIndex(tileIndex, tileResolution);
				tileBuffer.Store(index * 4, 1);
			}
		}
	}
}
