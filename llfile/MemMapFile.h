//=================================================================================================
// Memory Mapped files access (windows)
//
//
// Author: Dennis Lang - 2015
// http://landenlabs.com/
//
// This file is part of LLFile project.
//
// ----- License ----
//
// Copyright (c) 2026 Dennis Lang
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
// of the Software, and to permit persons to whom the Software is furnished to do
// so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
// FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
// COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
// IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
// CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
//=================================================================================================

#pragma once

#include "llplatform.h"
#include <stddef.h>
#include <stdint.h>
#ifdef HAVE_WIN
#include "Handle.h"
#endif

// Read-only memory-mapped view of a file (Phase 6: portable interface).
// Windows: CreateFileMapping / MapViewOfFile. POSIX (Phase 7): open + mmap.
class MemMapFile
{
	enum
	{
		MinViewLength = 512 * 1024 // 512KB seems reasonable
	};

#ifdef HAVE_WIN
	::SYSTEM_INFO       m_sysInfo;

	Handle              m_hFile;
	Handle              m_hFileMapping;
#else
	int                 m_fd = -1;
	size_t              m_mapLength = 0;    // whole file is mapped on first MapView
#endif

	uint64_t    m_fileSize;
	uint64_t    m_viewOffset;
	size_t              m_viewLength;
	size_t              m_minViewLength;
	char*               m_view;

public:
#ifdef HAVE_WIN
	MemMapFile()
		: m_hFile(), m_hFileMapping(NULL), m_view(NULL)
	{ }
#else
	MemMapFile()
		: m_fileSize(0), m_viewOffset(0), m_viewLength(0), m_minViewLength(0), m_view(NULL)
	{ }
#endif

	MemMapFile(const char* fileName, size_t minViewLength = MinViewLength);
	~MemMapFile(void);

	bool Open(const char* fileName, size_t minViewLength = MinViewLength);
	void Close();

	void* MapView(uint64_t viewOffset, size_t& viewLength);
};
