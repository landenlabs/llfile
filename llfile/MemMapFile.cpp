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

#include "llplatform.h"

#include "MemMapFile.h"

#ifndef HAVE_WIN
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

//=================================================================================================
#ifdef HAVE_WIN
MemMapFile::MemMapFile(const char* fileName, size_t minViewLength) :
    m_hFile(), 
    m_hFileMapping(NULL), m_view(NULL)
{
	Open(fileName, minViewLength);		
}


//=================================================================================================
MemMapFile::~MemMapFile()
{
	Close();
}

//=================================================================================================
bool MemMapFile::Open(const char* fileName, size_t minViewLength)
{
	Close();

	m_minViewLength = minViewLength;
	::GetSystemInfo(&m_sysInfo);

	m_hFile = ::CreateFile(
		    fileName,
		    GENERIC_READ,
		    FILE_SHARE_READ,
		    NULL,
		    OPEN_EXISTING,
		    FILE_ATTRIBUTE_NORMAL,
		    NULL);

	bool ok = false;
	m_fileSize = 0;
	LARGE_INTEGER fileSize;

    if (m_hFile.IsValid() && ::GetFileSizeEx(m_hFile, &fileSize) != 0)
	{
		// Store the file size.		
		m_fileSize = fileSize.QuadPart;

		m_hFileMapping = ::CreateFileMappingW(
			    m_hFile,
			    NULL,
			    PAGE_READONLY,
			    0,
			    0,
			    NULL);

        ok = m_hFileMapping.IsValid();
	}

	return ok;
}


//=================================================================================================
void MemMapFile::Close()
{
	if (m_view != NULL)
	{
		::UnmapViewOfFile(m_view);
		m_view = NULL;
	}

    m_hFileMapping.Close();
    m_hFile.Close();
}

//=================================================================================================
void* MemMapFile::MapView(uint64_t viewOffset, size_t& viewLength)
{
	char* pChar = 0;

    if (m_hFileMapping.IsValid())
	{
		// If viewLength is 0 we will try to map to the end of the file.
		// Also ensure we don't go beyond the end of the file.
		if (viewLength == 0 ||
			viewOffset + viewLength > m_fileSize)
		{
			// We have to do a few tricks here because of 32bit, 64bit issues.
			uint64_t fileViewLength = m_fileSize - viewOffset;
			viewLength = (size_t)~0;

			if (viewLength >= fileViewLength)
			{
				// The cast is safe!
				viewLength = (size_t)fileViewLength;
			}
			else
			{
				// We can't satisfy the request.
				return NULL;
			}
		}

		// Maybe we don't need to re-map the view?!
		if (m_view != NULL &&
			viewOffset >= m_viewOffset &&
			viewOffset + viewLength <= m_viewOffset + m_viewLength)
		{
			pChar = m_view + (viewOffset - m_viewOffset);
		}
		else // We are out of luck. Remap!
		{
			// Align on a 64k boundary.
			uint64_t offset = viewOffset / m_sysInfo.dwAllocationGranularity;
			offset *= m_sysInfo.dwAllocationGranularity;

			// Adjust the length of the view.
			uint64_t fileViewLength = viewLength + viewOffset - offset;

			if (fileViewLength <= (size_t)~0)
			{
				viewLength = (size_t)fileViewLength;
			}
			else
			{
				return NULL;
			}

			LARGE_INTEGER li;
			li.QuadPart = offset;

			// Honor the minimum view length.
			if (viewLength < MinViewLength)
			{
				viewLength = MinViewLength;

				if (offset + viewLength > m_fileSize)
				{
					// We have to do a few tricks here because of 32bit, 64bit issues.
					// The cast is always safe because of the check above.
					viewLength = (size_t)(m_fileSize - offset);
				}
			}

			::UnmapViewOfFile(m_view);

			m_view = (char*)::MapViewOfFile(
				    m_hFileMapping,
				    FILE_MAP_READ,
				    li.HighPart,
				    li.LowPart,
				    viewLength);

			::MEMORY_BASIC_INFORMATION mbi;
			::VirtualQuery(m_view, &mbi, sizeof(mbi));

			if (m_view != NULL)
			{
				// SUCCESS!
				m_viewOffset = offset;
				m_viewLength = mbi.RegionSize > 0 ? mbi.RegionSize : viewLength;
				pChar = &m_view[viewOffset - offset];
			}
		}
	}

	return pChar;
}

#else

MemMapFile::MemMapFile(const char* fileName, size_t minViewLength) :
    m_fileSize(0), m_viewOffset(0), m_viewLength(0), m_minViewLength(0), m_view(NULL)
{
	Open(fileName, minViewLength);
}


MemMapFile::~MemMapFile()
{
	Close();
}

// Same results as the Windows version: Open fails for a missing or empty file
// (CreateFileMapping can't map 0 bytes); MapView(offset, len=0) maps to the end.
bool MemMapFile::Open(const char* fileName, size_t minViewLength)
{
	Close();

	m_minViewLength = minViewLength;
	m_fileSize = 0;
	m_fd = open(fileName, O_RDONLY);
	if (m_fd < 0)
		return false;
	struct stat st;
	if (fstat(m_fd, &st) != 0 || st.st_size == 0)
	{
		Close();
		return false;
	}
	m_fileSize = (uint64_t)st.st_size;
	return true;
}


void MemMapFile::Close()
{
	if (m_view != NULL)
	{
		munmap(m_view, m_mapLength);
		m_view = NULL;
		m_mapLength = 0;
	}
	if (m_fd >= 0)
	{
		close(m_fd);
		m_fd = -1;
	}
}

void* MemMapFile::MapView(uint64_t viewOffset, size_t& viewLength)
{
	if (m_fd < 0 || viewOffset >= m_fileSize)
		return NULL;
	if (viewLength == 0 || viewOffset + viewLength > m_fileSize)
	{
		uint64_t fileViewLength = m_fileSize - viewOffset;
		if (fileViewLength > (uint64_t)(size_t)~0)
			return NULL;
		viewLength = (size_t)fileViewLength;
	}
	if (m_view == NULL)
	{
		if (m_fileSize > (uint64_t)(size_t)~0)
			return NULL;
		void* view = mmap(NULL, (size_t)m_fileSize, PROT_READ, MAP_SHARED, m_fd, 0);
		if (view == MAP_FAILED)
			return NULL;
		m_view = (char*)view;
		m_mapLength = (size_t)m_fileSize;
		m_viewOffset = 0;
		m_viewLength = m_mapLength;
	}
	return m_view + viewOffset;
}
#endif
