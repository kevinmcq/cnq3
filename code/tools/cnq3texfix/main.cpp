/*
===========================================================================
Copyright (C) 2025 Gian 'myT' Schellenbaum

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
// CNQ3 Texture Fixer: detects and fixes image issues so maps can be opened by id's original 1.32c executable

#if defined(_MSC_VER)
#pragma warning(disable : 4505) // unused function
#endif

#define _CRT_SECURE_NO_WARNINGS

#include "git.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_PNG
#define STBI_NO_BMP
#define STBI_NO_PSD
#define STBI_NO_GIF
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <malloc.h>
#include <math.h>
#include <emmintrin.h>
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#if defined(_WIN32)
#include <Windows.h>
#include <shlwapi.h>
#include <Shlobj.h>
#else
#include <sys/stat.h>
#include <libgen.h>
#include <dirent.h>
#include <stdlib.h>
#include <time.h>
#endif

#define MAX_DIMENSION   2048
#define MAX_PIXEL_COUNT (2048 * 1024)
#define SIMD_ALIGNMENT  32

#define SIMD_ALIGNMENT_MASK (SIMD_ALIGNMENT - 1)

#define countof(x) (sizeof(x) / sizeof(x[0]))

#if !defined(M_PI)
#define M_PI 3.14159265358979323846f
#endif

#if !defined(MAX_PATH)
#define MAX_PATH 260
#endif

#if !defined(min)
#define min(a, b) ((a) < (b) ? (a) : (b))
#endif

#if !defined(max)
#define max(a, b) ((a) > (b) ? (a) : (b))
#endif

namespace cnq3 // for avoiding clashes with the MS headers
{
	struct Allocator
	{
		uint8_t* buffer; // aligned
		uint8_t* bufferRaw; // original
		int byteCount;
		int top;
		int bottom;
		int side;
	};

	struct RoundingMode
	{
		enum Id
		{
			Invalid,
			Up,
			Nearest,
			Down,
			Count
		};
	};

	static const char* g_roundingModeStrings[RoundingMode::Count] =
	{
		"Invalid",
		"Up",
		"Nearest",
		"Down"
	};

	struct FileFormat
	{
		enum Id
		{
			Unknown,
			Targa,
			JPEG,
			InvalidImage,
			Count
		};
	};

	typedef float (*FilterFunction)(float x);

	struct Filter
	{
		FilterFunction function;
		float support;
	};

	struct ImageU8
	{
		uint8_t* data;
		int width;
		int height;
		int channels;
	};

	struct ImageF32
	{
		float* data;
		int width;
		int height;
	};

	struct WrapMode
	{
		enum Id
		{
			Clamp,
			Repeat
		};
	};

	struct Contrib
	{
		int byteOffset;
		float weight;
	};

	struct ContribList
	{
		int firstIndex;
	};

	struct ImageContribs
	{
		Contrib* contribs;
		ContribList* contribLists;
		int contribsPerPixel;
	};

	struct File
	{
		const char* inputPath;
		const char* outputPath;
		FileFormat::Id format;
	};

	struct Folder
	{
		const char* inputPath;
		const char* outputPath;
	};

	struct FileList
	{
		char stringBuffer[1 << 22];
		File files[1 << 16];
		Folder folders[1 << 12];
		int stringByteCount;
		int fileCount;
		int folderCount;
	};

	template<int S>
	static float Lanczos(float x);

	struct Options
	{
		Filter filter = { &Lanczos<4>, 4.0f };
		RoundingMode::Id roundingMode = RoundingMode::Up;
		WrapMode::Id wrapMode = WrapMode::Repeat;
		int jpegQuality = 100;
		bool isReadOnly = false;
		bool usesSeparateDirs = false;
	};

	struct Stats
	{
		int badFormatCount;
		int badJpegCount;
		int badResCount;
		int errorCount;
	};

	static Allocator g_allocator; // two-sided linear allocator
	static FileList g_fileList;
	static Options g_options;
	static Stats g_stats;
	static uint8_t* g_outputBuffer = NULL;
	static int g_outputBufferBytes = 0;

	static const char* va(const char* fmt, ...);
	static const char* ClonePathString(const char* string);
	static FileFormat::Id GetFormatFromPath(const char* path);

#if defined(_WIN32)

	static bool SYS_DoesDirectoryExist(const char* dirPath)
	{
		const DWORD attribs = GetFileAttributesA(dirPath);

		return
			attribs != INVALID_FILE_ATTRIBUTES &&
			(attribs & FILE_ATTRIBUTE_DIRECTORY) != 0;
	}

	static void SYS_CreateDirectoryPathRecursive(const char* dirPath)
	{
		SHCreateDirectoryExA(NULL, dirPath, NULL);
	}

	static void SYS_GetDirectoryPath(char* outputDirPath, const char* filePath)
	{
		strcpy(outputDirPath, filePath);
		PathRemoveFileSpecA(outputDirPath);
	}

	static void SYS_BuildFileList(const char* inputDirPath, const char* outputDirPath)
	{
		FileList& fileList = g_fileList;

		fileList.folderCount = 1;
		fileList.fileCount = 0;
		fileList.folders[0].inputPath = inputDirPath;
		fileList.folders[0].outputPath = outputDirPath;
		while(fileList.folderCount > 0)
		{
			// @NOTE: not a reference on purpose, don't want to point to a Folder that gets trampled...
			const Folder folder = fileList.folders[fileList.folderCount - 1];
			fileList.folderCount--;

			const char* const searchPattern = va("%s\\*", folder.inputPath);
			WIN32_FIND_DATAA find;
			HANDLE handle = FindFirstFileA(searchPattern, &find);
			if(handle == INVALID_HANDLE_VALUE)
			{
				fprintf(stderr, "Can't open the input directory: %s\n", folder.inputPath);
				continue;
			}

			do
			{
				if(find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				{
					// filter out "." and ".."
					if(find.cFileName[0] == '.')
					{
						if(find.cFileName[1] == '\0' ||
							(find.cFileName[1] == '.' && find.cFileName[2] == '\0'))
						{
							continue;
						}
					}

					if(fileList.folderCount < countof(fileList.folders))
					{
						Folder& newFolder = fileList.folders[fileList.folderCount++];
						newFolder.inputPath = ClonePathString(va("%s\\%s", folder.inputPath, find.cFileName));
						newFolder.outputPath = ClonePathString(va("%s\\%s", folder.outputPath, find.cFileName));
					}
				}
				else
				{
					if(fileList.fileCount < countof(fileList.files))
					{
						const char* inputFilePath = va("%s\\%s", folder.inputPath, find.cFileName);
						const FileFormat::Id fileFormat = GetFormatFromPath(inputFilePath);
						if(fileFormat == FileFormat::JPEG || fileFormat == FileFormat::Targa)
						{
							const char* outputFilePath = va("%s\\%s", folder.outputPath, find.cFileName);
							File& newFile = fileList.files[fileList.fileCount++];
							newFile.inputPath = ClonePathString(inputFilePath);
							newFile.outputPath = ClonePathString(outputFilePath);
							newFile.format = fileFormat;
						}
						else if(fileFormat == FileFormat::InvalidImage)
						{
							printf("Processing %s... unsupported image file format\n", inputFilePath);
							g_stats.badFormatCount++;
						}
					}
				}
			} while(FindNextFileA(handle, &find));

			FindClose(handle);
		}
	}

	static void SYS_ResetCurrentDirectory(const char* exePath)
	{
		if(!IsDebuggerPresent())
		{
			return;
		}

		const size_t length = strlen(exePath);
		if(length == 0 || length >= MAX_PATH)
		{
			return;
		}

		char dirPath[MAX_PATH];
		strcpy(dirPath, exePath);
		for(int l = (int)length - 1; l >= 0; --l)
		{
			const char c = dirPath[l];
			if(c == '\\' || c == '/')
			{
				dirPath[l] = '\0';
				break;
			}
		}
		SetCurrentDirectoryA(dirPath);
	}

	static int64_t SYS_MilliSeconds()
	{
		static bool isValid = false;
		static ULONGLONG start;

		if(!isValid)
		{
			isValid = true;
			start = GetTickCount64();
			return 0;
		}

		return (int64_t)(GetTickCount64() - start);
	}

	static void SYS_CanonicalizePath(char* output, const char* input)
	{
		//PathCanonicalizeA(output, input); // turns "." into "\\"... not very useful
		GetFullPathNameA(input, MAX_PATH, output, NULL);
	}

#else

	static bool SYS_DoesDirectoryExist(const char* dirPath)
	{
		struct stat dstat;
		if(stat(dirPath, &dstat) == 0)
		{
			return S_ISDIR(dstat.st_mode);
		}

		return false;
	}

	static void SYS_CreateDirectoryPathRecursive(const char* dirPath)
	{
		system(va("mkdir -p %s", dirPath)); // yeah... not great
	}

	static void SYS_GetDirectoryPath(char* outputDirPath, const char* filePath)
	{
		strcpy(outputDirPath, filePath);
		dirname(outputDirPath);
	}

	static void SYS_BuildFileList(const char* inputDirPath, const char* outputDirPath)
	{
		FileList& fileList = g_fileList;

		fileList.folderCount = 1;
		fileList.fileCount = 0;
		fileList.folders[0].inputPath = inputDirPath;
		fileList.folders[0].outputPath = outputDirPath;
		while(fileList.folderCount > 0)
		{
			// @NOTE: not a reference on purpose, don't want to point to a Folder that gets trampled...
			const Folder folder = fileList.folders[fileList.folderCount - 1];
			fileList.folderCount--;

			DIR* dir = opendir(folder.inputPath);
			if(dir == NULL)
			{
				fprintf(stderr, "Can't open the input directory: %s\n", folder.inputPath);
				continue;
			}

			for(;;)
			{
				struct dirent* const entry = readdir(dir);
				if(entry == NULL)
				{
					break;
				}

				if(entry->d_type == DT_DIR)
				{
					// filter out "." and ".."
					if(entry->d_name[0] == '.')
					{
						if(entry->d_name[1] == '\0' ||
							(entry->d_name[1] == '.' && entry->d_name[2] == '\0'))
						{
							continue;
						}
					}

					if(fileList.folderCount < countof(fileList.folders))
					{
						Folder& newFolder = fileList.folders[fileList.folderCount++];
						newFolder.inputPath = ClonePathString(va("%s/%s", folder.inputPath, entry->d_name));
						newFolder.outputPath = ClonePathString(va("%s/%s", folder.outputPath, entry->d_name));
					}
				}
				else if(entry->d_type == DT_REG)
				{
					if(fileList.fileCount < countof(fileList.files))
					{
						const char* inputFilePath = va("%s/%s", folder.inputPath, entry->d_name);
						const FileFormat::Id fileFormat = GetFormatFromPath(inputFilePath);
						if(fileFormat == FileFormat::JPEG || fileFormat == FileFormat::Targa)
						{
							const char* outputFilePath = va("%s/%s", folder.outputPath, entry->d_name);
							File& newFile = fileList.files[fileList.fileCount++];
							newFile.inputPath = ClonePathString(inputFilePath);
							newFile.outputPath = ClonePathString(outputFilePath);
							newFile.format = fileFormat;
						}
						else if(fileFormat == FileFormat::InvalidImage)
						{
							printf("Processing %s... unsupported image file format\n", inputFilePath);
							g_stats.badFormatCount++;
						}
					}
				}
			}

			closedir(dir);
		}
	}

	static int64_t SYS_MilliSeconds()
	{
		static bool isValid = false;
		static struct timespec start;

		if(!isValid)
		{
			isValid = true;
			clock_gettime(CLOCK_MONOTONIC, &start);
			return 0;
		}

		struct timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		const int64_t sec = (int64_t)now.tv_sec - (int64_t)start.tv_sec;
		const int64_t ns = (int64_t)now.tv_nsec - (int64_t)start.tv_nsec;
	
		return sec * 1000 + ns / 1000000;
	}

	static void SYS_CanonicalizePath(char* output, const char* input)
	{
		realpath(input, output);
	}

#endif

	static const char* va(const char* fmt, ...)
	{
		const int BufferCount = 4;
		static char buffer[BufferCount][4096];
		static int index = 0;

		index = (index + 1) % BufferCount;
		va_list args;
		va_start(args, fmt);
		vsprintf(buffer[index], fmt, args);
		va_end(args);

		return buffer[index];
	}

	static char ToLower(char c)
	{
		if(c >= 'A' && c <= 'Z')
		{
			return c + 32;
		}

		return c;
	}

	static bool STR_StartsWith(const char* string, const char* pattern)
	{
		for(;;)
		{
			const char s = ToLower(*string++);
			const char p = ToLower(*pattern++);
			if(p == '\0')
			{
				return true;
			}
			if(s != p || s == '\0')
			{
				return false;
			}
		}
	}

	static bool STR_CaseInsEqual(const char* sa, const char* sb)
	{
		for(;;)
		{
			const char a = ToLower(*sa++);
			const char b = ToLower(*sb++);
			if(a != b)
			{
				return false;
			}
			if(a == '\0')
			{
				return true;
			}
		}
	}

	static const char* ClonePathString(const char* string)
	{
		FileList& fileList = g_fileList;

		const int byteCount = (int)strlen(string) + 1;
		if(fileList.stringByteCount + byteCount > (int)sizeof(fileList.stringBuffer))
		{
			assert(!"Out of memory!");
			return "";
		}

		char* const dest = fileList.stringBuffer + fileList.stringByteCount;
		memcpy(dest, string, byteCount - 1);
		dest[byteCount - 1] = '\0';
		fileList.stringByteCount += byteCount;

		return dest;
	}

	static FileFormat::Id GetFormatFromPath(const char* path)
	{
		const char* dot = strrchr(path, '.');
		if(dot == NULL)
		{
			return FileFormat::Unknown;
		}

		if(STR_CaseInsEqual(dot, ".tga"))
		{
			return FileFormat::Targa;
		}

		if(STR_CaseInsEqual(dot, ".jpg") ||
			STR_CaseInsEqual(dot, ".jpeg"))
		{
			return FileFormat::JPEG;
		}

		if(STR_CaseInsEqual(dot, ".png") ||
			STR_CaseInsEqual(dot, ".bmp"))
		{
			return FileFormat::InvalidImage;
		}

		return FileFormat::Unknown;
	}

	static RoundingMode::Id GetRoundingModeFromString(const char* mode)
	{
		for(int i = 0; i < RoundingMode::Count; i++)
		{
			if(STR_CaseInsEqual(mode, g_roundingModeStrings[i]))
			{
				return (RoundingMode::Id)i;
			}
		}

		return RoundingMode::Invalid;
	}

	static const char* GetRoundingModeString(RoundingMode::Id mode)
	{
		if(mode >= 0 && mode < RoundingMode::Count)
		{
			return g_roundingModeStrings[mode];
		}

		return g_roundingModeStrings[RoundingMode::Invalid];
	}

	static void FatalError(const char* fmt, ...)
	{
		fprintf(stderr, "Fatal error: ");
		va_list args;
		va_start(args, fmt);
		vfprintf(stderr, fmt, args);
		va_end(args);
#if defined(_WIN32)
		if(IsDebuggerPresent())
		{
			char msg[256];
			va_start(args, fmt);
			vsprintf(msg, fmt, args);
			va_end(args);
			DebugBreak();
		}
#endif
		exit(666);
	}

	static void MEM_Init(int byteCount)
	{
		byteCount = (byteCount + SIMD_ALIGNMENT_MASK) & (~SIMD_ALIGNMENT_MASK);
		g_allocator.bufferRaw = (uint8_t*)malloc(byteCount + SIMD_ALIGNMENT_MASK);
		g_allocator.buffer = (uint8_t*)(size_t(g_allocator.bufferRaw + SIMD_ALIGNMENT_MASK) & size_t(~SIMD_ALIGNMENT_MASK));
		g_allocator.byteCount = byteCount;
		g_allocator.top = 0;
		g_allocator.bottom = 0;
		g_allocator.side = 0;
	}

	static void* MEM_Alloc(int byteCount)
	{
		byteCount = (byteCount + SIMD_ALIGNMENT_MASK) & (~SIMD_ALIGNMENT_MASK);
		const int freeCount = g_allocator.byteCount - g_allocator.top - g_allocator.bottom;
		if(byteCount > freeCount)
		{
			FatalError("Couldn't allocate %d bytes, only %d bytes free!", byteCount, freeCount);
		}

		if(g_allocator.side == 0)
		{
			void* result = g_allocator.buffer + g_allocator.bottom;
			g_allocator.bottom += byteCount;
			return result;
		}

		g_allocator.top += byteCount;
		return g_allocator.buffer + g_allocator.byteCount - g_allocator.top;
	}

	static void MEM_ClearAll()
	{
		g_allocator.bottom = 0;
		g_allocator.top = 0;
	}

	static void MEM_FlipAndClearSide()
	{
		g_allocator.side ^= 1;
		if(g_allocator.side == 0)
		{
			g_allocator.bottom = 0;
		}
		else
		{
			g_allocator.top = 0;
		}
	}

	static bool IsPowerOfTwo(int x)
	{
		return x > 0 && (x & (x - 1)) == 0;
	}

	// nearest power of 2 that's equal or lower
	static int flp2(int x)
	{
		int y = 0x40000000;
		while(y > x)
		{
			y >>= 1;
		}

		return y;
	}

	// nearest power of 2 that's equal or higher
	static int clp2(int x)
	{
		int y = 1;
		while(y < x)
		{
			y <<= 1;
		}

		return y;
	}

	// nearest power of 2
	static int nlp2(int x)
	{
		const int f = flp2(x);
		const int c = clp2(x);
		const int m = (f + c) / 2;
		if(x <= m)
		{
			return f;
		}

		return c;
	}

	static int ComputeNewDimension(int x)
	{
		if(g_options.roundingMode == RoundingMode::Down)
		{
			return flp2(x);
		}
		else if(g_options.roundingMode == RoundingMode::Nearest)
		{
			return nlp2(x);
		}

		return clp2(x);
	}

	// returns true if a rescaling operation is needed
	static bool ComputeNewDimensions(int* dw, int* dh, int sw, int sh)
	{
		if(IsPowerOfTwo(sw))
		{
			*dw = sw;
		}
		else
		{
			*dw = ComputeNewDimension(sw);
		}
		if(IsPowerOfTwo(sh))
		{
			*dh = sh;
		}
		else
		{
			*dh = ComputeNewDimension(sh);
		}

		while(*dw > MAX_DIMENSION || *dh > MAX_DIMENSION)
		{
			*dw = *dw / 2;
			*dh = *dh / 2;
		}

		if((*dw) * (*dh) > MAX_PIXEL_COUNT)
		{
			*dh = *dh / 2;
		}

		if(*dw > MAX_DIMENSION || *dh > MAX_DIMENSION)
		{
			FatalError("Max. dimension exceeded! %dx%d -> %dx%d", sw, sh, *dw, *dh);
		}

		return *dw != sw || *dh != sh;
	}

	static int clamp(int val, int min, int max)
	{
		return val < min ? min : (val > max ? max : val);
	}

	static float sinc(float x)
	{
		x *= M_PI;

		if((x < 0.01f) && (x > -0.01f))
		{
			return 1.0f + x*x*(-1.0f / 6.0f + x*x*1.0f / 120.0f);
		}

		return sinf(x) / x;
	}

	static float clean(float t)
	{
		const float EPSILON = 0.0000125f;
		if(fabsf(t) < EPSILON)
		{
			return 0.0f;
		}

		return t;
	}

	template<int S>
	static float Lanczos(float x)
	{
		x = fabsf(x);

		if(x < (float)S)
		{
			return clean(sinc(x) * sinc(x / (float)S));
		}

		return 0.0f;
	}

	template<int S>
	static float BlackmanHarris(float x)
	{
		const float a0 = 0.35875f;
		const float a1 = 0.48829f;
		const float a2 = 0.14128f;
		const float a3 = 0.01168f;
		const float N = (float)S;
		x = 2.0f * M_PI * (x / N + 0.5f);

		return a0 - a1 * cosf(x) + a2 * cosf(2.0f * x) - a3 * cosf(3.0f * x);
	}

	static float srgb_to_linear(float f)
	{
		if(f <= 0.04045f)
		{
			return f / 12.92f;
		}

		return powf((f + 0.055f) / 1.055f, 2.4f);
	}

	static float linear_to_srgb(float f)
	{
		if(f <= 0.0031308f)
		{
			return f * 12.92f;
		}

		return 1.055f * powf(f, 1.0f / 2.4f) - 0.055f;
	}

	static void IMG_U8_Load(ImageU8* image, const char* path)
	{
		image->data = stbi_load(path, &image->width, &image->height, &image->channels, 4);
	}

	static void IMG_U8_Save(const ImageU8* image, const char* filePath, FileFormat::Id format)
	{
		if(g_options.isReadOnly)
		{
			return;
		}

		if(g_options.usesSeparateDirs)
		{
			char outputDirPath[MAX_PATH];
			SYS_GetDirectoryPath(outputDirPath, filePath);
			SYS_CreateDirectoryPathRecursive(outputDirPath);
			if(!SYS_DoesDirectoryExist(outputDirPath))
			{
				fprintf(stderr, "Directory creation failed\n");
				g_stats.errorCount++;
				return;
			}
		}

		if(format == FileFormat::Targa)
		{
			if(image->channels == 3)
			{
				const int pixelCount = image->width * image->height;
				const int byteCount = pixelCount * 3;
				if(byteCount > g_outputBufferBytes)
				{
					if(g_outputBuffer != NULL)
					{
						free(g_outputBuffer);
						g_outputBuffer = NULL;
					}
					const int newByteCount = max(byteCount, 16 << 20);
					g_outputBuffer = (uint8_t*)malloc(newByteCount);
					g_outputBufferBytes = newByteCount;
				}
				const uint8_t* input = image->data;
				const uint8_t* inputEnd = input + pixelCount * 4;
				uint8_t* outputFixed = g_outputBuffer;
				uint8_t* output = outputFixed;
				while(input < inputEnd)
				{
					output[0] = input[0];
					output[1] = input[1];
					output[2] = input[2];
					input += 4;
					output += 3;
				}
				if(stbi_write_tga(filePath, image->width, image->height, 3, outputFixed) == 0)
				{
					fprintf(stderr, "stbi_write_tga failed\n");
					g_stats.errorCount++;
				}
				else
				{
					printf("    Saved to %s\n", filePath);
				}
			}
			else
			{
				if(stbi_write_tga(filePath, image->width, image->height, 4, image->data) == 0)
				{
					fprintf(stderr, "stbi_write_tga failed\n");
					g_stats.errorCount++;
				}
				else
				{
					printf("    Saved to %s\n", filePath);
				}
			}
		}
		else if(format == FileFormat::JPEG)
		{
			if(stbi_write_jpg(filePath, image->width, image->height, 4, image->data, g_options.jpegQuality) == 0)
			{
				fprintf(stderr, "stbi_write_jpg failed\n");
				g_stats.errorCount++;
			}
			else
			{
				printf("    Saved to %s\n", filePath);
			}
		}
	}

	static void IMG_U8_Allocate(ImageU8* output, int width, int height)
	{
		output->data = (uint8_t*)MEM_Alloc(width * height * 4 * sizeof(uint8_t));
		output->width = width;
		output->height = height;
	}

	static void IMG_F32_Allocate(ImageF32* output, int width, int height)
	{
		output->data = (float*)MEM_Alloc(width * height * 4 * sizeof(float));
		output->width = width;
		output->height = height;
	}

	static void IMG_U8toF32(ImageF32* output, const ImageU8* input)
	{
		float* out = output->data;
		const uint8_t* in = input->data;
		const uint8_t* inEnd = input->data + input->width * input->height * 4;

		const float scaleArray[4] = { 1.0f / 255.0f, 1.0f / 255.0f, 1.0f / 255.0f, 1.0f / 255.0f };
		const __m128i zero = _mm_setzero_si128();
		const __m128 scale = _mm_loadu_ps(scaleArray);

		while(in < inEnd)
		{
			const __m128i inputu8 = _mm_cvtsi32_si128(*(const int*)in);
			const __m128i inputu16 = _mm_unpacklo_epi8(inputu8, zero);
			const __m128i inputu32 = _mm_unpacklo_epi8(inputu16, zero);
			const __m128 inputf32 = _mm_cvtepi32_ps(inputu32);
			const __m128 scaledf32 = _mm_mul_ps(inputf32, scale);
			_mm_store_ps(out, scaledf32);

			out += 4;
			in += 4;
		}
	}

	static void IMG_U8toF32_InvGamma_PreMul(ImageF32* output, const ImageU8* input)
	{
		float* out = output->data;
		const uint8_t* in = input->data;
		const uint8_t* inEnd = input->data + input->width * input->height * 4;

		const float scaleArray[4] = { 1.0f / 255.0f, 1.0f / 255.0f, 1.0f / 255.0f, 1.0f / 255.0f };
		const __m128 scale = _mm_loadu_ps(scaleArray);
		const __m128i zero = _mm_setzero_si128();
		const __m128 zero3one = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f);
		const __m128 alphaMask = _mm_castsi128_ps(_mm_set_epi32(0, -1, -1, -1));

		while(in < inEnd)
		{
			const __m128i inputu8 = _mm_cvtsi32_si128(*(const int*)in);
			const __m128i inputu16 = _mm_unpacklo_epi8(inputu8, zero);
			const __m128i inputu32 = _mm_unpacklo_epi8(inputu16, zero);
			const __m128 inputf32 = _mm_cvtepi32_ps(inputu32);
			const __m128 srgb = _mm_mul_ps(inputf32, scale); // [A Bs Gs Rs] non-linear space
			const __m128 linearX = _mm_mul_ps(srgb, srgb); // [? B G R]
			const __m128 alpha = _mm_shuffle_ps(srgb, srgb, 0xFF); // [A A A A]
			const __m128 linear0 = _mm_and_ps(linearX, alphaMask); // [0 B G R]
			const __m128 linear1 = _mm_or_ps(linear0, zero3one); // [1 B G R]
			const __m128 result = _mm_mul_ps(linear1, alpha); // [A B*A G*A R*A] pre-multiplied alpha in linear space
			_mm_stream_ps(out, result);

			out += 4;
			in += 4;
		}

		_mm_sfence();
	}

	static void IMG_F32toU8(ImageU8* output, const ImageF32* input)
	{
		uint8_t* out = output->data;
		const float* in = input->data;
		const float* inEnd = input->data + input->width * input->height * 4;

		const float scaleArray[4] = { 255.0f, 255.0f, 255.0f, 255.0f };
		const __m128 scale = _mm_loadu_ps(scaleArray);

		while(in < inEnd)
		{
			const __m128 inputData = _mm_load_ps(in);
			const __m128 scaled = _mm_mul_ps(inputData, scale);
			const __m128i scaledu32 = _mm_cvtps_epi32(scaled);
			const __m128i scaledu16 = _mm_packs_epi32(scaledu32, scaledu32);
			const __m128i scaledu8 = _mm_packus_epi16(scaledu16, scaledu16);
			*(int*)out = _mm_cvtsi128_si32(scaledu8);

			out += 4;
			in += 4;
		}
	}

	static void IMG_DeMul_Gamma_F32toU8(ImageU8* output, const ImageF32* input)
	{
		uint8_t* out = output->data;
		const float* in = input->data;
		const float* inEnd = input->data + input->width * input->height * 4;

		const float scaleArray[4] = { 255.0f, 255.0f, 255.0f, 255.0f };
		const __m128 scale = _mm_loadu_ps(scaleArray);
		const __m128 alphaMask = _mm_castsi128_ps(_mm_set_epi32(0, -1, -1, -1)); // [0 -1 -1 -1]
		const __m128 alphaScale = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f); // [1 0 0 0]

		while(in < inEnd)
		{
			const __m128 inputData = _mm_load_ps(in); // [A B*A G*A R*A] pre-multiplied alpha in linear space
			const __m128 alpha = _mm_shuffle_ps(inputData, inputData, 0xFF); // [A A A A]
			const __m128 linear1 = _mm_div_ps(inputData, alpha); // [1 B G R]
			const __m128 zero3alpha = _mm_mul_ps(alpha, alphaScale); // [A 0 0 0]
			const __m128 srgb1 = _mm_sqrt_ps(linear1); // [1 Bs Gs Rs]
			const __m128 srgb0 = _mm_and_ps(srgb1, alphaMask); // [0 Bs Gs Rs]
			const __m128 srgb = _mm_or_ps(srgb0, zero3alpha); // [A Bs Gs Rs] non-linear space
			const __m128 outputf32 = _mm_mul_ps(srgb, scale);
			const __m128i outputu32 = _mm_cvtps_epi32(outputf32);
			const __m128i outputu16 = _mm_packs_epi32(outputu32, outputu32);
			const __m128i outputu8 = _mm_packus_epi16(outputu16, outputu16);
			*(int*)out = _mm_cvtsi128_si32(outputu8);

			out += 4;
			in += 4;
		}
	}

	static void IMG_F32_PreMultiply(ImageF32* output, const ImageF32* input)
	{
		float* out = output->data;
		const float* in = input->data;
		const float* inEnd = input->data + input->width * input->height * 4;

		while(in < inEnd)
		{
			out[0] = in[0] * in[3];
			out[1] = in[1] * in[3];
			out[2] = in[2] * in[3];
			out[3] = in[3];
			out += 4;
			in += 4;
		}
	}

	static void IMG_F32_DeMultiply(ImageF32* output, const ImageF32* input)
	{
		float* out = output->data;
		const float* in = input->data;
		const float* inEnd = input->data + input->width * input->height * 4;

		while(in < inEnd)
		{
			const float recAlpha = in[3] == 0.0f ? 1.0f : (1.0f / in[3]);
			out[0] = in[0] * recAlpha;
			out[1] = in[1] * recAlpha;
			out[2] = in[2] * recAlpha;
			out[3] = in[3];
			out += 4;
			in += 4;
		}
	}

	static int IMG_WrapPixel(int p, int size, WrapMode::Id wrapMode)
	{
		if(wrapMode == WrapMode::Clamp)
		{
			return clamp(p, 0, size - 1);
		}

		return (p + size * 1024) % size;
	}

	static void IMG_CreateContribs(ImageContribs* contribs, int srcSize, int dstSize, int byteScale, const Filter* filter)
	{
		const WrapMode::Id wrapMode = g_options.wrapMode;
		const float scale = (float)srcSize / (float)dstSize;
		const float recScale = 1.0f / (float)scale;
		const float filterHalfWidth = filter->support * (float)scale / 2.0f;
		const int maxContribsPerPixel = 2 + (int)ceilf(filterHalfWidth * 2.0f);

		contribs->contribLists = (ContribList*)MEM_Alloc(2 * dstSize * sizeof(ContribList));
		contribs->contribs = (Contrib*)MEM_Alloc(2 * dstSize * maxContribsPerPixel * sizeof(Contrib));
		contribs->contribsPerPixel = 0;

		ContribList* contribList = contribs->contribLists;
		Contrib* contrib = contribs->contribs;

		for(int dstPos = 0; dstPos < dstSize; ++dstPos)
		{
			const int center = (int)(dstPos * scale);
			const int start = (int)floorf(center - filterHalfWidth);
			const int end = (int)ceilf(center + filterHalfWidth);
			const int firstIndex = (int)(contrib - contribs->contribs);

			float totalWeight = 0.0f;
			for(int k = start; k <= end; ++k)
			{
				const float delta = (float)(k - center) * recScale;
				totalWeight += filter->function(delta) * recScale;
			}
			const float recWeight = 1.0f / totalWeight;

			int contribCount = 0;

			for(int k = start; k <= end; ++k)
			{
				const int srcPos = IMG_WrapPixel(k, srcSize, wrapMode);
				const float delta = (float)(k - center) * recScale;
				const float weight = filter->function(delta) * recScale * recWeight;

				if(weight == 0.0f)
				{
					continue;
				}

				contrib->byteOffset = srcPos * byteScale;
				contrib->weight = weight;
				contrib++;
				contribCount++;
			}

			const int onePastLastIndex = (int)(contrib - contribs->contribs);
			contribList->firstIndex = firstIndex;
			if(contribs->contribsPerPixel != 0 && contribs->contribsPerPixel != onePastLastIndex - firstIndex)
			{
				FatalError("Couldn't create a valid contribution list!");
			}
			contribs->contribsPerPixel = onePastLastIndex - firstIndex;
			contribList++;
		}
	}

	static void IMG_F32_DownScaleX(ImageF32* output, const ImageF32* input, const Filter* filter)
	{
		ImageContribs contribs;
		IMG_CreateContribs(&contribs, input->width, output->width, 4 * sizeof(float), filter);

		float* outFloat = output->data;
		const int height = output->height;
		const int sw = input->width;
		const int contribsPerPixel = contribs.contribsPerPixel;

		for(int y = 0; y < height; ++y)
		{
			const char* inChar = (const char*)(input->data + (y * sw * 4));
			const ContribList* contribList = contribs.contribLists;
			const ContribList* contribListEnd = contribList + output->width;

			while(contribList < contribListEnd)
			{
				__m128 sum = _mm_setzero_ps();
				const Contrib* contrib = contribs.contribs + contribList->firstIndex;
				const Contrib* contribEnd = contrib + contribsPerPixel;

				while(contrib < contribEnd)
				{
					const float* in = (const float*)(inChar + contrib->byteOffset);
					const __m128 pixel = _mm_load_ps(in);
					const __m128 weights = _mm_set_ps1(contrib->weight);
					const __m128 weighted = _mm_mul_ps(pixel, weights);
					sum = _mm_add_ps(sum, weighted);

					contrib++;
				}

				_mm_stream_ps(outFloat, sum);

				contribList++;
				outFloat += 4;
			}
		}

		_mm_sfence();
	}

	static void IMG_F32_DownScaleY(ImageF32* output, const ImageF32* input, const Filter* filter)
	{
		ImageContribs contribs;
		IMG_CreateContribs(&contribs, input->height, output->height, input->width * 4 * sizeof(float), filter);

		const int width = output->width;

		float* outFloat = output->data;
		const ContribList* contribList = contribs.contribLists;
		const ContribList* contribListEnd = contribList + output->height;
		const int contribsPerPixel = contribs.contribsPerPixel;

		while(contribList < contribListEnd)
		{
			for(int x = 0; x < width; ++x)
			{
				const char* inChar = (const char*)(input->data + (x * 4));

				__m128 sum = _mm_setzero_ps();
				const Contrib* contrib = contribs.contribs + contribList->firstIndex;
				const Contrib* contribEnd = contrib + contribsPerPixel;

				while(contrib < contribEnd)
				{
					const float* inFloat = (const float*)(inChar + contrib->byteOffset);
					const __m128 pixel = _mm_load_ps(inFloat);
					const __m128 weights = _mm_set_ps1(contrib->weight);
					const __m128 weighted = _mm_mul_ps(pixel, weights);
					sum = _mm_add_ps(sum, weighted);

					contrib++;
				}

				_mm_stream_ps(outFloat, sum);

				outFloat += 4;
			}

			contribList++;
		}

		_mm_sfence();
	}

	static bool IsBadJPEG()
	{
		return stbi_jpeg_info_progressive != 0;
	}

	static void ProcessImage(const char* inputPath, const char* outputPath, FileFormat::Id fileFormat)
	{
		MEM_ClearAll();

		ImageU8 inputU8;
		IMG_U8_Load(&inputU8, inputPath);
		MEM_FlipAndClearSide();
		if(inputU8.data == NULL)
		{
			fprintf(stderr, "Failed to open %s\n", inputPath);
			g_stats.errorCount++;
			return;
		}

		int newW, newH;
		if(!ComputeNewDimensions(&newW, &newH, inputU8.width, inputU8.height))
		{
			if(fileFormat == FileFormat::JPEG && IsBadJPEG())
			{
				printf("Processing %s... bad JPEG encoding\n", inputPath);
				g_stats.badJpegCount++;
				if(!g_options.isReadOnly)
				{
					IMG_U8_Save(&inputU8, outputPath, fileFormat);
				}
			}
			free(inputU8.data);
			return;
		}

		printf("Processing %s... %dx%d -> %dx%d\n", inputPath, inputU8.width, inputU8.height, newW, newH);
		g_stats.badResCount++;

		if(g_options.isReadOnly)
		{
			free(inputU8.data);
			return;
		}

		ImageF32 inputF32;
		IMG_F32_Allocate(&inputF32, inputU8.width, inputU8.height);
		MEM_FlipAndClearSide();
		IMG_U8toF32_InvGamma_PreMul(&inputF32, &inputU8);

		const Filter filter = g_options.filter;

		// X-axis
		ImageF32 tempF32;
		if(newW != inputU8.width)
		{
			IMG_F32_Allocate(&tempF32, newW, inputU8.height);
			IMG_F32_DownScaleX(&tempF32, &inputF32, &filter);
			MEM_FlipAndClearSide();
		}
		else
		{
			tempF32 = inputF32;
		}

		// Y-axis
		ImageF32 outputF32;
		if(newH != inputU8.height)
		{
			IMG_F32_Allocate(&outputF32, newW, newH);
			IMG_F32_DownScaleY(&outputF32, &tempF32, &filter);
			MEM_FlipAndClearSide();
		}
		else
		{
			outputF32 = tempF32;
		}

		ImageU8 outputU8;
		IMG_U8_Allocate(&outputU8, outputF32.width, outputF32.height);
		MEM_FlipAndClearSide();
		IMG_DeMul_Gamma_F32toU8(&outputU8, &outputF32);
		outputU8.channels = inputU8.channels;
		IMG_U8_Save(&outputU8, outputPath, fileFormat);

		free(inputU8.data);
	}

	static void ProcessFolder(const char* inputDirPath, const char* outputDirPath)
	{
		if(g_options.usesSeparateDirs)
		{
			SYS_CreateDirectoryPathRecursive(outputDirPath);
			if(!SYS_DoesDirectoryExist(outputDirPath))
			{
				FatalError("The output directory doesn't exist or can't be created.\n");
				return;
			}
		}

		SYS_BuildFileList(inputDirPath, outputDirPath);

		FileList& fileList = g_fileList;
		for(int i = 0; i < fileList.fileCount; i++)
		{
			const File& file = fileList.files[i];
			ProcessImage(file.inputPath, file.outputPath, file.format);
		}
	}

	static void printArg0(const char* arg)
	{
		printf("    %s\n", arg);
	}

	static void printArg1(const char* desc)
	{
		printf("        %s\n", desc);
	}

	static void PrintHelp()
	{
		printf("cnq3texfix --indir=dir [--outdir=dir] [--jpeg=quality] [--roundmode=mode]\n");
		printf("           [--readonly] [--filter=resize]\n");
		printf("Arguments in brackets are optional. All arguments are case-insensitive:\n");
		printArg0("--indir=dir");
		printArg1("The folder with potentially 'bad' images.");
		printArg0("[--outdir=dir]");
		printArg1("If the output path is missing, the input directory is used.");
		printArg0("[--jpeg=quality]");
		printArg1("JPEG quality must be in the [1;100] range. Default: 100.");
		printArg0("[--roundmode=mode]");
		printArg1("Rounding mode must be one of: 'up', 'down', 'nearest'. Default: 'up'.");
		printArg0("[--readonly]");
		printArg1("Read-only mode disables writing to files. It reports work items only.");
		printArg0("[--filter=resize]");
		printArg1("Filter must be one of: 'Lanczos4', 'BlackmanHarris4',");
		printArg1("                       'Lanczos3', 'BlackmanHarris3'.");
		printArg1("Default: 'Lanczos4'.");
		printArg1("Lanczos is the sharper filter.");
		printArg1("The digit is the support 'radius':");
		printArg1("4 means the filter uses 8 pixels from the source along each axis.");
		printArg1("3 means the filter uses 6 pixels from the source along each axis.");
	}
}

int main(int argc, char** argv)
{
	using namespace cnq3;

	stbi_write_tga_with_rle = 0;
	MEM_Init(256 << 20);

	const char* filterName = "Lanczos4";
	const char* inDir = NULL;
	const char* outDir = NULL;
	if(argc >= 2)
	{
		if(STR_CaseInsEqual(argv[1], "--version") ||
			STR_CaseInsEqual(argv[1], "/version"))
		{
			printf("%s\n", GIT_COMMIT);
			return 0;
		}

		if(STR_CaseInsEqual(argv[1], "--help") ||
			STR_CaseInsEqual(argv[1], "-h") ||
			STR_CaseInsEqual(argv[1], "/?"))
		{
			PrintHelp();
			return 0;
		}
	}
	const char* inDirPrefix = "--indir=";
	const char* outDirPrefix = "--outdir=";
	const char* jpegPrefix = "--jpeg="; // quality: 1-100
	const char* roundModePrefix = "--roundmode="; // up|down|nearest
	const char* filterPrefix = "--filter=";
	for(int i = 1; i < argc; i++)
	{
		const char* arg = argv[i];
		if(STR_StartsWith(arg, inDirPrefix))
		{
			inDir = arg + strlen(inDirPrefix);
		}
		else if(STR_StartsWith(arg, outDirPrefix))
		{
			outDir = arg + strlen(outDirPrefix);
		}
		else if(STR_StartsWith(arg, jpegPrefix))
		{
			const int quality = atoi(arg + strlen(jpegPrefix));
			if(quality > 0 && quality <= 100)
			{
				g_options.jpegQuality = quality;
			}
		}
		else if(STR_StartsWith(arg, roundModePrefix))
		{
			const int mode = GetRoundingModeFromString(arg + strlen(roundModePrefix));
			if(mode >= 0 && mode < (int)RoundingMode::Count)
			{
				g_options.roundingMode = (RoundingMode::Id)mode;
			}
		}
		else if(STR_StartsWith(arg, filterPrefix))
		{
			const char* const name = arg + strlen(filterPrefix);
			Filter& filter = g_options.filter;
			if(STR_CaseInsEqual(name, "Lanczos4"))
			{
				filter.function = &Lanczos<4>;
				filter.support = 4.0f;
				filterName = "Lanczos 4";
			}
			else if(STR_CaseInsEqual(name, "Lanczos3"))
			{
				filter.function = &Lanczos<3>;
				filter.support = 3.0f;
				filterName = "Lanczos 3";
			}
			else if(STR_CaseInsEqual(name, "BlackmanHarris4"))
			{
				filter.function = &BlackmanHarris<4>;
				filter.support = 4.0f;
				filterName = "Blackman-Harris 4";
			}
			else if(STR_CaseInsEqual(name, "BlackmanHarris3"))
			{
				filter.function = &BlackmanHarris<3>;
				filter.support = 3.0f;
				filterName = "Blackman-Harris 3";
			}
		}
		else if(STR_CaseInsEqual(arg, "--readonly"))
		{
			g_options.isReadOnly = true;
		}
	}
	if(inDir == NULL)
	{
		fprintf(stderr, "Missing input directory!\n");
		PrintHelp();
		return 1;
	}
	if(outDir == NULL)
	{
		outDir = inDir;
	}

	char inputDirPath[MAX_PATH];
	char outputDirPath[MAX_PATH];
	SYS_CanonicalizePath(inputDirPath, inDir);
	SYS_CanonicalizePath(outputDirPath, outDir);
	g_options.usesSeparateDirs = !STR_CaseInsEqual(inputDirPath, outputDirPath);
	if(!SYS_DoesDirectoryExist(inputDirPath))
	{
		fprintf(stderr, "Invalid input directory!\n");
		fprintf(stderr, "Received: %s\n", inDir);
		fprintf(stderr, "Resolved: %s\n", inputDirPath);
		return 2;
	}

	printf("Input directory : %s\n", inputDirPath);
	printf("Output directory: %s\n", outputDirPath);
	printf("Read-only mode  : %s\n", g_options.isReadOnly ? "ON" : "OFF");
	printf("Image filter    : %s\n", filterName);
	printf("Rounding mode   : %s\n", GetRoundingModeString(g_options.roundingMode));
	printf("JPEG quality    : %d\n", g_options.jpegQuality);

	const int64_t startTimeMS = SYS_MilliSeconds();
	ProcessFolder(inputDirPath, outputDirPath);
	const int64_t durationMS = SYS_MilliSeconds() - startTimeMS;

	printf("\n");
	printf("Bad JPEG files   : %3d\n", g_stats.badJpegCount);
	printf("Bad resolution   : %3d\n", g_stats.badResCount);
	printf("Bad image formats: %3d\n", g_stats.badFormatCount);
	printf("Processing errors: %3d\n", g_stats.errorCount);
	printf("\n");
	printf("Duration: %d.%03d seconds\n", (int)(durationMS / 1000), (int)(durationMS % 1000));

	return 0;
}
