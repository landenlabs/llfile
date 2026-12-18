//-----------------------------------------------------------------------------
// lldiriter - Enumerate the entries of one directory (Phase 6 helper).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#include "lldiriter.h"

// ---------------------------------------------------------------------------
bool LLDirIter::First(const char* pattern, LLFindData& entry)
{
    Close();
#ifdef HAVE_WIN
    m_search = FindFirstFile(pattern, &entry);
    return m_search != INVALID_HANDLE_VALUE;
#endif
}

// ---------------------------------------------------------------------------
bool LLDirIter::Next(LLFindData& entry)
{
#ifdef HAVE_WIN
    return m_search != INVALID_HANDLE_VALUE && FindNextFile(m_search, &entry) != 0;
#endif
}

// ---------------------------------------------------------------------------
void LLDirIter::Close()
{
#ifdef HAVE_WIN
    if (m_search != INVALID_HANDLE_VALUE)
    {
        FindClose(m_search);
        m_search = INVALID_HANDLE_VALUE;
    }
#endif
}
