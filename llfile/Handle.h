//-----------------------------------------------------------------------------
// Handle - Support routines shared by LL files files.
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
//-----------------------------------------------------------------------------

#pragma once

#include "llplatform.h"

// Owns a Win32 HANDLE. POSIX code uses LLFile (platform/llfs.h) instead; there a
// Handle only holds the value and Close() just forgets it.

//-----------------------------------------------------------------------------
// Simple handle wrapper to close when it goes out of scope.
class Handle
{
public:
    Handle() noexcept  :
        m_handle(INVALID_HANDLE_VALUE)
    { }

    Handle(const Handle& other) :
        m_handle(other.Duplicate())
    { }

    Handle(LLHandle handle) noexcept :
        m_handle(handle)
    { }

    Handle& operator=(const Handle& other)
    {
        if (m_handle != other.m_handle)
        {
            Close();
            m_handle = other.Duplicate();
        }
        return *this;
    }

    Handle& operator=(LLHandle other)
    {
        if (m_handle != other)
        {
            Close();
            m_handle = other;
        }
        return *this;
    }

    ~Handle()
    { Close(); }

    // Win32 is inconsistent: CreateFile fails with INVALID_HANDLE_VALUE, CreateFileMapping (and
    // most other APIs) with NULL. Treat both as invalid (a failed mapping used to pass as valid).
    bool IsValid() const noexcept
    { return (m_handle != INVALID_HANDLE_VALUE && m_handle != NULL); }
    bool NotValid() const noexcept
    { return !IsValid(); }

    operator LLHandle() const noexcept
    { return m_handle; }

    void Close() noexcept
    {
        if (IsValid())
        {
#ifdef HAVE_WIN
            ::CloseHandle(m_handle);
#endif
            m_handle = INVALID_HANDLE_VALUE;
        }
    }

protected:
    LLHandle Duplicate() const noexcept
    {
#ifdef HAVE_WIN
        if (IsValid())
        {
            LLHandle handle;
            if (::DuplicateHandle(
                    ::GetCurrentProcess(),
                    m_handle,
                    ::GetCurrentProcess(),
                    &handle,
                    0,
                    FALSE,
                    DUPLICATE_SAME_ACCESS))
            {
                return handle;
            }
        }
#endif

        return INVALID_HANDLE_VALUE;
    }

protected:
    LLHandle m_handle;
};
