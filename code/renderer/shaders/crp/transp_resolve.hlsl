/*
===========================================================================
Copyright (C) 2023-2024 Gian 'myT' Schellenbaum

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
// reads per-pixel fragment linked lists into arrays, sorts them and composites them


#include "common.hlsli"
#include "fullscreen.hlsli"
#include "oit.h.hlsli"
#include "scene_view.h.hlsli"
#include "../common/state_bits.h.hlsli"


cbuffer RootConstants
{
	float2 scissorRectMin;
	float2 scissorRectMax;
	uint renderTargetTexture;
	uint shaderIndexBuffer;
	uint indexTexture;
	uint fragmentBuffer;
	uint centerPixel; // y: 16 - x: 16
	uint scatterTextureIndex;
	uint scatterSamplerIndex;
};

uint GetShaderStage(uint stateBits)
{
	return (stateBits & GLS_STAGEINDEX_BITS) >> GLS_STAGEINDEX_SHIFT;
}

bool IsBehind(float depthA, float depthB, uint stageA, uint stageB)
{
	if(depthA > depthB)
	{
		return true;
	}

	if(depthA == depthB && stageA < stageB)
	{
		return true;
	}

	return false;
}

// from NVIDIA's 2007 "Soft Particles" whitepaper by Tristan Lorach
float Contrast(float d, float power)
{
	bool aboveHalf = d > 0.5;
	float base = saturate(2.0 * (aboveHalf ? (1.0 - d) : d));
	float r = 0.5 * pow(base, power);

	return aboveHalf ? (1.0 - r) : r;
}

float GetBitAsFloat(uint bits, uint bitIndex)
{
	return (bits & (1u << bitIndex)) ? 1.0 : 0.0;
}

float4 DepthFadeFragmentColor(float4 color, OIT_Fragment fragment, float opaqueViewDepth)
{
	if(((fragment.depthFadeScaleBiasPO >> 8) & 1) == 0)
	{
		return color;
	}

#define BIT(Index) GetBitAsFloat(fragment.depthFadeScaleBiasPO, Index)
	float4 dst = color;
	float2 distOffset = UnpackHalf2(fragment.depthFadeDistOffset);
	float4 fadeColorScale = float4(BIT(0), BIT(1), BIT(2), BIT(3));
	float4 fadeColorBias = float4(BIT(4), BIT(5), BIT(6), BIT(7));
	float depthS = opaqueViewDepth; // stored depth, linear
	float depthP = fragment.depth - distOffset.y; // fragment depth, linear
	float fadeScale = Contrast((depthS - depthP) * distOffset.x, 2.0);
	dst = lerp(dst * fadeColorScale + fadeColorBias, dst, fadeScale);
#undef BIT

	return dst;
}

float FragmentImpact(float4 fragColor, uint blendBits)
{
	if(blendBits == GLS_BLEND_ADDITIVE)
	{
		return Brightness(fragColor.rgb);
	}

	if(blendBits == GLS_BLEND_STD_ALPHA || blendBits == GLS_BLEND_PMUL_ALPHA)
	{
		return fragColor.a;
	}

	if(blendBits == GLS_BLEND_FILTER || blendBits == GLS_BLEND_FILTER_V2)
	{
		return abs(1.0 - Brightness(fragColor.rgb));
	}

	return 1.0;
}

struct OIT_Resolve
{
	bool InitScissorRect(VOut input)
	{
		renderTarget = ResourceDescriptorHeap[renderTargetTexture];
		tcPx = int3(input.position.xy, 0);
		opaqueColor = renderTarget.Load(tcPx);
		if(any(input.position.xy < scissorRectMin) ||
			any(input.position.xy > scissorRectMax))
		{
			return true;
		}
		return false;
	}

	void Init(VOut input)
	{
		scene = GetSceneView();
#if defined(VOLUMETRIC_LIGHT)
		scatterTexture = ResourceDescriptorHeap[scatterTextureIndex];
		scatterSampler = SamplerDescriptorHeap[scatterSamplerIndex];
#endif

		RWTexture2D<uint> index = ResourceDescriptorHeap[indexTexture];
		RWStructuredBuffer<OIT_Fragment> fragments = ResourceDescriptorHeap[fragmentBuffer];
		Texture2D depthTex = ResourceDescriptorHeap[scene.depthTextureIndex];
		uint fragmentIndex = index[tcPx.xy];
		fragmentCount = 0;
		float storedDepthZW = depthTex.Load(tcPx).x; // stored depth, z/w
		opaqueViewDepth = scene.LinearDepth(storedDepthZW);

		// grab this pixel's fragments	
		while(fragmentIndex != 0 && fragmentCount < OIT_MAX_FRAGMENTS_PER_PIXEL)
		{
			sorted[fragmentCount] = fragments[fragmentIndex];
			fragmentIndex = sorted[fragmentCount].next;
			invisible[fragmentCount] = false;
			++fragmentCount;
		}

		// sort the fragments using an insertion sort
		for(uint i = 1; i < fragmentCount; ++i)
		{
			OIT_Fragment insert = sorted[i];
			uint stage = GetShaderStage(insert.stateBits);
			uint j = i;
			while(j > 0 && IsBehind(insert.depth, sorted[j - 1].depth, stage, GetShaderStage(sorted[j - 1].stateBits)))
			{
				sorted[j] = sorted[j - 1];
				--j;
			}
			sorted[j] = insert;
		}
	}

	void Resolve(VOut input, float impactThreshold)
	{
		color = opaqueColor;
		smallestImpact = 666.0;

#if defined(VOLUMETRIC_LIGHT)
		// initialize volume traversal
		float3 volumeSize = GetTextureSize(scatterTexture);
		float opaqueFroxelDepth01 = scene.FroxelViewDepthToZ01(opaqueViewDepth, volumeSize.z);
		// @TODO: do the depth bias only when global fog is enabled or a CVar is set
		opaqueFroxelDepth01 = max(opaqueFroxelDepth01 - 1.0 / volumeSize.z, 0.0);
		float3 scatterTC = float3(input.texCoords, opaqueFroxelDepth01);
		float4 scatterData = scatterTexture.SampleLevel(scatterSampler, scatterTC, 0);
		{
			float4 closerScatterData = float4(0, 0, 0, 1);
			for(uint i = 0; i < fragmentCount; ++i)
			{
				// @TODO: fix this loop to account for the depth test
				OIT_Fragment frag = sorted[i];
				float fragDepth = frag.depth;
				float froxelDepth01 = scene.FroxelViewDepthToZ01(fragDepth, volumeSize.z);
				float3 scatterTC = float3(input.texCoords, froxelDepth01);
				closerScatterData = scatterTexture.SampleLevel(scatterSampler, scatterTC, 0);
				break;
			}
			float3 inScattering = scatterData.rgb - closerScatterData.rgb;
			float transmittance = scatterData.a / max(closerScatterData.a, 0.000001);
			color.rgb = color.rgb * transmittance + inScattering;
			scatterData = closerScatterData;
		}
#endif

		// blend the results
		lastFragmentIndex = -1;
		float dstDepth = 1.0;
		for(uint i = 0; i < fragmentCount; ++i)
		{
			OIT_Fragment frag = sorted[i];
			uint stateBits = frag.stateBits;
			float fragDepth = frag.depth;
			if((stateBits & (GLS_DEPTHFUNC_EQUAL | GLS_DEPTHTEST_DISABLE)) == GLS_DEPTHFUNC_EQUAL &&
				fragDepth != dstDepth)
			{
				continue;
			}

			float4 fragColor = UnpackColor(frag.color);
			float4 prevColor = color;
			fragColor = DepthFadeFragmentColor(fragColor, frag, opaqueViewDepth);
			color = Blend(fragColor, color, frag.stateBits);
			if((stateBits & GLS_DEPTHMASK_TRUE) != 0u &&
				fragDepth < dstDepth)
			{
				dstDepth = fragDepth;
			}

			// we have to not include the alpha channel in this test for it to be correct
			if(any(color.rgb != prevColor.rgb))
			{
				lastFragmentIndex = (int)i;
			}

#if defined(VOLUMETRIC_LIGHT)
			float fragmentImpact = FragmentImpact(fragColor, stateBits & GLS_BLEND_BITS);
			invisible[i] = fragmentImpact < impactThreshold;
			smallestImpact = min(smallestImpact, fragmentImpact);
			float4 closerScatterData = float4(0, 0, 0, 1);
			for(uint j = i + 1; j < fragmentCount; ++j)
			{
				// @TODO: fix this loop to account for the depth test
				OIT_Fragment frag = sorted[j];
				float fragDepth = frag.depth;
				float froxelDepth01 = scene.FroxelViewDepthToZ01(fragDepth, volumeSize.z);
				float3 scatterTC = float3(input.texCoords, froxelDepth01);
				closerScatterData = scatterTexture.SampleLevel(scatterSampler, scatterTC, 0);
				break;
			}
			float3 inScattering = scatterData.rgb - closerScatterData.rgb;
			float transmittance = scatterData.a / max(closerScatterData.a, 0.000001);
			color.rgb = color.rgb * transmittance + inScattering;
			scatterData = closerScatterData;
#endif
		}
	}

	void RemoveInvisible()
	{
		uint newCount = 0;
		for(uint i = 0; i < fragmentCount; ++i)
		{
			if(invisible[i])
			{
				continue;
			}
			if(newCount != i)
			{
				sorted[newCount] = sorted[i];
			}
			newCount++;
		}
		fragmentCount = newCount;
	}

	void WriteShaderID(VOut input)
	{
		// write out the fragment shader ID of the closest visible fragment of the center pixel
		if(lastFragmentIndex >= 0)
		{
			OIT_Fragment closest = sorted[lastFragmentIndex];
			uint shaderTrace = closest.shaderTrace;
			if(shaderTrace & 1)
			{
				uint2 fragmentCoords = uint2(input.position.xy);
				uint2 centerCoords = uint2(centerPixel & 0xFFFF, centerPixel >> 16);
				if(all(fragmentCoords == centerCoords))
				{
					RWByteAddressBuffer shaderIdBuf = ResourceDescriptorHeap[shaderIndexBuffer];
					uint shaderIndex = shaderTrace >> 1;
					shaderIdBuf.Store(0, shaderIndex);
				}
			}
		}
	}

	SceneView scene;
	Texture2D renderTarget;
	int3 tcPx;
	float4 opaqueColor;
	float4 color;
	OIT_Fragment sorted[OIT_MAX_FRAGMENTS_PER_PIXEL];
	bool invisible[OIT_MAX_FRAGMENTS_PER_PIXEL];
	uint fragmentCount;
	int lastFragmentIndex;
	float opaqueViewDepth;
	float smallestImpact;
#if defined(VOLUMETRIC_LIGHT)
	Texture3D<float4> scatterTexture;
	SamplerState scatterSampler;
#endif
};

float4 ps(VOut input) : SV_Target
{
	OIT_Resolve resolve;
	if(resolve.InitScissorRect(input))
	{
		return resolve.opaqueColor;
	}

	resolve.Init(input);

#if defined(VOLUMETRIC_LIGHT)
	// To fight off discontinuities between adjacent pixels,
	// we interpolate between the result computed normally
	// and computed by rejecting low-impact fragments
	// using a t value that only depends on the low-impact fragments.
	// It's far from perfect but once we get rid of most sprites
	// in favor of particles, we should be fine.
	const float VL_ImpactThreshold = 4.0 / 255.0;
	resolve.Resolve(input, VL_ImpactThreshold);
	float diff = resolve.smallestImpact;
	float4 color = resolve.color;
	resolve.RemoveInvisible();
	resolve.Resolve(input, 0.0);
	float4 color2 = resolve.color;
	color = lerp(color2, color, saturate(diff / VL_ImpactThreshold));
#else
	resolve.Resolve(input, 666.0);
	float4 color = resolve.color;
#endif

	resolve.WriteShaderID(input);

	return color;
}
