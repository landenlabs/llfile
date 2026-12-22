//-----------------------------------------------------------------------------
// llsecurity - Explain why a file or directory can not be deleted or altered
//
// Author: Dennis Lang - 2026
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

#include "llsecurity.h"

#include <string>
#include <vector>
#include <sstream>
#include <iomanip>

// ---------------------------------------------------------------------------
std::string LLFileSecurity::ToString(const LLOpenBy& openBy)
{
    std::string text = openBy.app;
    if (!openBy.service.empty())
        text += " [service " + openBy.service + "]";
    return text + " (pid " + std::to_string(openBy.pid) + ")";
}

#ifdef HAVE_WIN
#include <sddl.h>
#include <aclapi.h>
#include <sfc.h>
#include <restartmanager.h>
#include <shlobj.h>
#include <knownfolders.h>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "sfc.lib")
#pragma comment(lib, "rstrtmgr.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace {

// ---------------------------------------------------------------------------
std::wstring Widen(const char* str) {
    int len = MultiByteToWideChar(CP_ACP, 0, str, -1, NULL, 0);
    if (len <= 0)
        return std::wstring();
    std::wstring wide(len, L'\0');
    MultiByteToWideChar(CP_ACP, 0, str, -1, &wide[0], len);
    wide.resize(len - 1);
    return wide;
}

std::string Narrow(const wchar_t* wstr) {
    int len = WideCharToMultiByte(CP_ACP, 0, wstr, -1, NULL, 0, NULL, NULL);
    if (len <= 0)
        return std::string();
    std::string narrow(len, '\0');
    WideCharToMultiByte(CP_ACP, 0, wstr, -1, &narrow[0], len, NULL, NULL);
    narrow.resize(len - 1);
    return narrow;
}

std::string Narrow(const std::wstring& wstr) {
    return Narrow(wstr.c_str());
}

std::string ErrorText(DWORD err) {
    char* msg = NULL;
    FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL, err, 0, (LPSTR)&msg, 0, NULL);
    std::string text = msg ? msg : "Error";
    if (msg)
        LocalFree(msg);
    while (!text.empty() && (text.back() == '\r' || text.back() == '\n' || text.back() == ' ' || text.back() == '.'))
        text.pop_back();
    return text + " (" + std::to_string(err) + ")";
}

const char* YesNo(bool value) {
    return value ? "Yes" : "No";
}

std::string Join(const std::vector<std::string>& parts, const char* sep) {
    std::string result;
    for (const std::string& part : parts) {
        if (!result.empty())
            result += sep;
        result += part;
    }
    return result;
}

// Case-insensitive test if path is folder or is inside folder.
bool IsUnder(const std::wstring& path, const std::wstring& folder) {
    if (folder.empty() || path.size() < folder.size())
        return false;
    if (_wcsnicmp(path.c_str(), folder.c_str(), folder.size()) != 0)
        return false;
    return path.size() == folder.size() || path[folder.size()] == L'\\' || folder.back() == L'\\';
}

// ---------------------------------------------------------------------------
std::string SidString(PSID pSid) {
    LPSTR str = NULL;
    if (pSid == NULL || !ConvertSidToStringSidA(pSid, &str))
        return "?";
    std::string result = str;
    LocalFree(str);
    return result;
}

std::string AccountName(PSID pSid) {
    if (pSid == NULL)
        return "(none)";
    WCHAR name[256], domain[256];
    DWORD nameLen = 256, domainLen = 256;
    SID_NAME_USE use;
    if (!LookupAccountSidW(NULL, pSid, name, &nameLen, domain, &domainLen, &use))
        return SidString(pSid);
    if (domain[0] == L'\0')
        return Narrow(name);
    return Narrow(domain) + "\\" + Narrow(name);
}

const char* sTrustedInstallerSid = "S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464";

std::vector<BYTE> TokenInfo(HANDLE hToken, TOKEN_INFORMATION_CLASS infoClass) {
    DWORD len = 0;
    GetTokenInformation(hToken, infoClass, NULL, 0, &len);
    std::vector<BYTE> buffer(len);
    if (len == 0 || !GetTokenInformation(hToken, infoClass, buffer.data(), len, &len))
        buffer.clear();
    return buffer;
}

DWORD SidRid(PSID pSid) {
    UCHAR count = *GetSidSubAuthorityCount(pSid);
    return (count == 0) ? 0 : *GetSidSubAuthority(pSid, count - 1);
}

std::string IntegrityName(DWORD rid) {
    switch (rid) {
    case SECURITY_MANDATORY_UNTRUSTED_RID:          return "Untrusted";
    case SECURITY_MANDATORY_LOW_RID:                return "Low";
    case SECURITY_MANDATORY_MEDIUM_RID:             return "Medium";
    case SECURITY_MANDATORY_MEDIUM_PLUS_RID:        return "MediumPlus";
    case SECURITY_MANDATORY_HIGH_RID:               return "High";
    case SECURITY_MANDATORY_SYSTEM_RID:             return "System";
    case SECURITY_MANDATORY_PROTECTED_PROCESS_RID:  return "Protected";
    }
    std::ostringstream ostr;
    ostr << "0x" << std::hex << rid;
    return ostr.str();
}

// ---------------------------------------------------------------------------
// Decode an ACE access mask using the same group names as Explorer/icacls.
std::string RightsText(ACCESS_MASK mask, bool isDir) {
    std::vector<std::string> parts;

    if (mask & GENERIC_ALL)     parts.push_back("GenericAll");
    if (mask & GENERIC_READ)    parts.push_back("GenericRead");
    if (mask & GENERIC_WRITE)   parts.push_back("GenericWrite");
    if (mask & GENERIC_EXECUTE) parts.push_back("GenericExecute");

    ACCESS_MASK remain = mask & ~(GENERIC_ALL | GENERIC_READ | GENERIC_WRITE | GENERIC_EXECUTE | SYNCHRONIZE);

    struct Group { ACCESS_MASK mask; const char* name; };
    static const Group sGroups[] = {
        { FILE_ALL_ACCESS & ~SYNCHRONIZE, "FullControl" },
        { 0x000301BF, "Modify" },
        { 0x000200A9, "ReadExecute" },
        { 0x00020089, "Read" },
        { 0x00000116, "Write" },
    };
    for (const Group& group : sGroups) {
        if ((remain & group.mask) == group.mask) {
            parts.push_back(group.name);
            remain &= ~group.mask;
        }
    }

    struct Bit { ACCESS_MASK bit; const char* fileName; const char* dirName; };
    static const Bit sBits[] = {
        { FILE_READ_DATA,        "ReadData",   "ListDir" },
        { FILE_WRITE_DATA,       "WriteData",  "AddFile" },
        { FILE_APPEND_DATA,      "AppendData", "AddSubdir" },
        { FILE_READ_EA,          "ReadEA",     "ReadEA" },
        { FILE_WRITE_EA,         "WriteEA",    "WriteEA" },
        { FILE_EXECUTE,          "Execute",    "Traverse" },
        { FILE_DELETE_CHILD,     "DeleteChild","DeleteChild" },
        { FILE_READ_ATTRIBUTES,  "ReadAttr",   "ReadAttr" },
        { FILE_WRITE_ATTRIBUTES, "WriteAttr",  "WriteAttr" },
        { DELETE,                "Delete",     "Delete" },
        { READ_CONTROL,          "ReadPerms",  "ReadPerms" },
        { WRITE_DAC,             "ChangePerms","ChangePerms" },
        { WRITE_OWNER,           "TakeOwner",  "TakeOwner" },
    };
    for (const Bit& bit : sBits) {
        if (remain & bit.bit) {
            parts.push_back(isDir ? bit.dirName : bit.fileName);
            remain &= ~bit.bit;
        }
    }
    if (remain != 0) {
        std::ostringstream ostr;
        ostr << "0x" << std::hex << remain;
        parts.push_back(ostr.str());
    }
    if (parts.empty())
        parts.push_back((mask & SYNCHRONIZE) ? "Synchronize" : "None");
    return Join(parts, ",");
}

std::string AceFlagsText(BYTE flags) {
    std::string text;
    if (flags & OBJECT_INHERIT_ACE)         text += "(OI)";
    if (flags & CONTAINER_INHERIT_ACE)      text += "(CI)";
    if (flags & INHERIT_ONLY_ACE)           text += "(IO)";
    if (flags & NO_PROPAGATE_INHERIT_ACE)   text += "(NP)";
    if (flags & INHERITED_ACE)              text += "(I)";
    return text;
}

void PrintAcl(std::ostream& out, PACL pDacl, bool isDir) {
    if (pDacl == NULL) {
        out << "\t  (NULL DACL - everyone has full access)\n";
        return;
    }
    ACL_SIZE_INFORMATION aclInfo = {};
    GetAclInformation(pDacl, &aclInfo, sizeof(aclInfo), AclSizeInformation);
    if (aclInfo.AceCount == 0) {
        out << "\t  (empty DACL - nobody has access, owner can still change permissions)\n";
        return;
    }

    for (DWORD idx = 0; idx < aclInfo.AceCount; idx++) {
        LPVOID pAce = NULL;
        if (!GetAce(pDacl, idx, &pAce))
            continue;
        ACE_HEADER* pHeader = (ACE_HEADER*)pAce;
        const char* type = NULL;
        switch (pHeader->AceType) {
        case ACCESS_ALLOWED_ACE_TYPE:           type = "Allow";       break;
        case ACCESS_DENIED_ACE_TYPE:            type = "Deny";        break;
        case ACCESS_ALLOWED_CALLBACK_ACE_TYPE:  type = "Allow(cond)"; break;
        case ACCESS_DENIED_CALLBACK_ACE_TYPE:   type = "Deny(cond)";  break;
        }
        if (type == NULL) {
            out << "\t  AceType " << (int)pHeader->AceType << " " << AceFlagsText(pHeader->AceFlags) << "\n";
            continue;
        }
        // Allowed, denied and their callback variants share the same layout.
        ACCESS_ALLOWED_ACE* pAllow = (ACCESS_ALLOWED_ACE*)pAce;
        PSID pSid = (PSID)&pAllow->SidStart;
        out << "\t  " << std::left << std::setw(6) << type << " "
            << std::setw(36) << AccountName(pSid) << " "
            << RightsText(pAllow->Mask, isDir) << " "
            << AceFlagsText(pHeader->AceFlags) << std::right << "\n";
    }
}

// ---------------------------------------------------------------------------
// Ask Windows what the current process token may do with the object.
bool EffectiveAccess(const std::wstring& path, ACCESS_MASK& granted, DWORD& error) {
    granted = 0;
    error = 0;
    const SECURITY_INFORMATION secInfo = OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION
        | DACL_SECURITY_INFORMATION | LABEL_SECURITY_INFORMATION;
    DWORD needed = 0;
    GetFileSecurityW(path.c_str(), secInfo, NULL, 0, &needed);
    if (needed == 0) {
        error = GetLastError();
        return false;
    }
    std::vector<BYTE> sd(needed);
    if (!GetFileSecurityW(path.c_str(), secInfo, sd.data(), needed, &needed)) {
        error = GetLastError();
        return false;
    }

    HANDLE hToken = NULL, hImpersonate = NULL;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_DUPLICATE | TOKEN_QUERY, &hToken)) {
        error = GetLastError();
        return false;
    }
    bool okay = false;
    if (DuplicateToken(hToken, SecurityImpersonation, &hImpersonate)) {
        GENERIC_MAPPING mapping = { FILE_GENERIC_READ, FILE_GENERIC_WRITE, FILE_GENERIC_EXECUTE, FILE_ALL_ACCESS };
        BYTE privBuf[512];
        DWORD privLen = sizeof(privBuf);
        BOOL status = FALSE;
        if (AccessCheck(sd.data(), hImpersonate, MAXIMUM_ALLOWED, &mapping,
                (PPRIVILEGE_SET)privBuf, &privLen, &granted, &status))
            okay = true;
        else
            error = GetLastError();
        if (!status)
            granted = 0;
        CloseHandle(hImpersonate);
    } else {
        error = GetLastError();
    }
    CloseHandle(hToken);
    return okay;
}

// Open (without changing anything) using the requested access, return 0 or error code.
DWORD TryOpen(const std::wstring& path, ACCESS_MASK access) {
    HANDLE hFile = CreateFileW(path.c_str(), access,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (hFile == INVALID_HANDLE_VALUE)
        return GetLastError();
    CloseHandle(hFile);
    return 0;
}

// MoveFileEx(..., MOVEFILE_DELAY_UNTIL_REBOOT) queues work in PendingFileRenameOperations.
std::string PendingRebootOperation(const std::wstring& fullPath) {
    DWORD size = 0;
    LPCWSTR key = L"SYSTEM\\CurrentControlSet\\Control\\Session Manager";
    LPCWSTR value = L"PendingFileRenameOperations";
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, value, RRF_RT_REG_MULTI_SZ, NULL, NULL, &size) != ERROR_SUCCESS || size == 0)
        return "";
    std::vector<wchar_t> buffer(size / sizeof(wchar_t) + 2, L'\0');
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, value, RRF_RT_REG_MULTI_SZ, NULL, buffer.data(), &size) != ERROR_SUCCESS)
        return "";

    // Entries are pairs (source, destination) and destination may be empty,
    // so split using the full data size rather than stopping at a double null.
    std::vector<std::wstring> items;
    size_t count = size / sizeof(wchar_t);
    size_t start = 0;
    for (size_t idx = 0; idx < count; idx++) {
        if (buffer[idx] == L'\0') {
            items.push_back(std::wstring(&buffer[start], idx - start));
            start = idx + 1;
        }
    }

    auto stripPrefix = [](std::wstring str) {
        if (!str.empty() && str[0] == L'!')
            str.erase(0, 1);
        if (str.compare(0, 4, L"\\??\\") == 0)
            str.erase(0, 4);
        return str;
    };

    for (size_t idx = 0; idx + 1 < items.size(); idx += 2) {
        if (items[idx].empty())
            continue;
        if (_wcsicmp(stripPrefix(items[idx]).c_str(), fullPath.c_str()) == 0) {
            if (items[idx + 1].empty())
                return "delete at next reboot";
            return "rename at next reboot to " + Narrow(stripPrefix(items[idx + 1]));
        }
    }
    return "";
}

// ---------------------------------------------------------------------------
LSTATUS ReadDword(LPCWSTR key, LPCWSTR value, DWORD& data) {
    DWORD size = sizeof(data);
    return RegGetValueW(HKEY_LOCAL_MACHINE, key, value, RRF_RT_REG_DWORD, NULL, &data, &size);
}

std::vector<std::wstring> ReadValueNames(LPCWSTR keyPath) {
    std::vector<std::wstring> names;
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, keyPath, 0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return names;
    for (DWORD idx = 0; ; idx++) {
        WCHAR name[1024];
        DWORD nameLen = 1024;
        if (RegEnumValueW(hKey, idx, name, &nameLen, NULL, NULL, NULL, NULL) != ERROR_SUCCESS)
            break;
        names.push_back(name);
    }
    RegCloseKey(hKey);
    return names;
}

std::wstring KnownFolder(REFKNOWNFOLDERID folderId) {
    PWSTR path = NULL;
    std::wstring result;
    if (SUCCEEDED(SHGetKnownFolderPath(folderId, 0, NULL, &path)))
        result = path;
    CoTaskMemFree(path);
    return result;
}

std::wstring ExpandEnv(const std::wstring& str) {
    WCHAR buffer[MAX_PATH * 2];
    DWORD len = ExpandEnvironmentStringsW(str.c_str(), buffer, MAX_PATH * 2);
    if (len == 0 || len > MAX_PATH * 2)
        return str;
    return buffer;
}

struct CfaInfo {
    bool        known = false;      // false if registry is unreadable
    DWORD       mode = 0;           // 0=off 1=block 2=audit 3=block disk 4=audit disk
    bool        policy = false;     // set by group policy
    std::string protectedBy;        // protected folder holding the path, if any
};

CfaInfo ControlledFolderAccess(const std::wstring& fullPath) {
    static const wchar_t* sCfaKey =
        L"SOFTWARE\\Microsoft\\Windows Defender\\Windows Defender Exploit Guard\\Controlled Folder Access";
    static const wchar_t* sCfaPolicyKey =
        L"SOFTWARE\\Policies\\Microsoft\\Windows Defender\\Windows Defender Exploit Guard\\Controlled Folder Access";

    CfaInfo info;
    DWORD mode = 0;
    LSTATUS status = ReadDword(sCfaPolicyKey, L"EnableControlledFolderAccess", mode);
    if (status == ERROR_SUCCESS) {
        info.known = info.policy = true;
        info.mode = mode;
    } else {
        status = ReadDword(sCfaKey, L"EnableControlledFolderAccess", mode);
        if (status == ERROR_SUCCESS) {
            info.known = true;
            info.mode = mode;
        } else if (status == ERROR_FILE_NOT_FOUND) {
            info.known = true;      // never configured, defaults to off
            info.mode = 0;
        }
    }

    // Default protected folders plus user/policy added folders.
    std::vector<std::wstring> folders;
    static const KNOWNFOLDERID* sDefaults[] = {
        &FOLDERID_Documents, &FOLDERID_Pictures, &FOLDERID_Videos, &FOLDERID_Music,
        &FOLDERID_Desktop, &FOLDERID_Favorites,
        &FOLDERID_PublicDocuments, &FOLDERID_PublicPictures, &FOLDERID_PublicVideos,
        &FOLDERID_PublicMusic, &FOLDERID_PublicDesktop,
    };
    for (const KNOWNFOLDERID* pId : sDefaults)
        folders.push_back(KnownFolder(*pId));

    std::wstring subKey = std::wstring(sCfaKey) + L"\\ProtectedFolders";
    for (const std::wstring& name : ReadValueNames(subKey.c_str()))
        folders.push_back(ExpandEnv(name));
    subKey = std::wstring(sCfaPolicyKey) + L"\\ProtectedFolders";
    for (const std::wstring& name : ReadValueNames(subKey.c_str()))
        folders.push_back(ExpandEnv(name));

    for (const std::wstring& folder : folders) {
        if (IsUnder(fullPath, folder)) {
            info.protectedBy = Narrow(folder);
            break;
        }
    }
    return info;
}

const char* CfaModeName(DWORD mode) {
    switch (mode) {
    case 0: return "Off";
    case 1: return "On (block)";
    case 2: return "Audit only";
    case 3: return "Block disk modification only";
    case 4: return "Audit disk modification only";
    }
    return "Unknown";
}

bool CfaBlocks(const CfaInfo& cfa) {
    return cfa.known && cfa.mode == 1 && !cfa.protectedBy.empty();
}

// Smart App Control (Windows 11) - blocks running untrusted executables.
std::string SmartAppControl() {
    DWORD state = 0;
    LSTATUS status = ReadDword(L"SYSTEM\\CurrentControlSet\\Control\\CI\\Policy",
        L"VerifiedAndReputablePolicyState", state);
    if (status == ERROR_FILE_NOT_FOUND)
        return "Not available";
    if (status != ERROR_SUCCESS)
        return "Unknown, " + ErrorText(status);
    switch (state) {
    case 0: return "Off";
    case 1: return "On";
    case 2: return "Evaluation";
    }
    return "State " + std::to_string(state);
}

// ---------------------------------------------------------------------------
std::string AttributesText(DWORD attr) {
    struct AttrName { DWORD bit; const char* name; };
    static const AttrName sAttrs[] = {
        { FILE_ATTRIBUTE_READONLY,            "ReadOnly" },
        { FILE_ATTRIBUTE_HIDDEN,              "Hidden" },
        { FILE_ATTRIBUTE_SYSTEM,              "System" },
        { FILE_ATTRIBUTE_DIRECTORY,           "Directory" },
        { FILE_ATTRIBUTE_ARCHIVE,             "Archive" },
        { FILE_ATTRIBUTE_NORMAL,              "Normal" },
        { FILE_ATTRIBUTE_TEMPORARY,           "Temporary" },
        { FILE_ATTRIBUTE_SPARSE_FILE,         "Sparse" },
        { FILE_ATTRIBUTE_REPARSE_POINT,       "ReparsePoint" },
        { FILE_ATTRIBUTE_COMPRESSED,          "Compressed" },
        { FILE_ATTRIBUTE_OFFLINE,             "Offline" },
        { FILE_ATTRIBUTE_NOT_CONTENT_INDEXED, "NotIndexed" },
        { FILE_ATTRIBUTE_ENCRYPTED,           "Encrypted(EFS)" },
        { FILE_ATTRIBUTE_INTEGRITY_STREAM,    "IntegrityStream" },
        { FILE_ATTRIBUTE_NO_SCRUB_DATA,       "NoScrub" },
        { 0x00040000,                         "RecallOnOpen" },
        { 0x00080000,                         "Pinned" },
        { 0x00100000,                         "Unpinned" },
        { 0x00400000,                         "RecallOnDataAccess(cloud)" },
    };
    std::vector<std::string> parts;
    for (const AttrName& item : sAttrs) {
        if (attr & item.bit)
            parts.push_back(item.name);
    }
    return parts.empty() ? "None" : Join(parts, " ");
}

std::string ReparseTagText(DWORD tag) {
    switch (tag) {
    case IO_REPARSE_TAG_SYMLINK:     return "Symbolic link";
    case IO_REPARSE_TAG_MOUNT_POINT: return "Junction / mount point";
    case 0x8000001B:                 return "App execution alias";
    case IO_REPARSE_TAG_DEDUP:       return "Deduplicated";
    }
    if ((tag & 0xFFFF0FFF) == 0x9000001A)
        return "Cloud file placeholder (OneDrive/cloud sync)";
    std::ostringstream ostr;
    ostr << "Tag 0x" << std::hex << tag;
    return ostr.str();
}

bool DirectoryHasEntries(const std::wstring& dirPath) {
    std::wstring pattern = dirPath;
    if (!pattern.empty() && pattern.back() != L'\\')
        pattern += L'\\';
    pattern += L'*';
    WIN32_FIND_DATAW findData;
    HANDLE hFind = FindFirstFileW(pattern.c_str(), &findData);
    if (hFind == INVALID_HANDLE_VALUE)
        return false;
    bool hasEntries = false;
    do {
        if (wcscmp(findData.cFileName, L".") != 0 && wcscmp(findData.cFileName, L"..") != 0) {
            hasEntries = true;
            break;
        }
    } while (FindNextFileW(hFind, &findData));
    FindClose(hFind);
    return hasEntries;
}

std::wstring ParentDir(const std::wstring& fullPath) {
    std::wstring path = fullPath;
    while (path.size() > 3 && path.back() == L'\\')
        path.pop_back();
    size_t pos = path.find_last_of(L'\\');
    if (pos == std::wstring::npos || pos + 1 >= path.size())
        return L"";     // root has no parent
    std::wstring parent = path.substr(0, pos);
    if (parent.size() == 2 && parent[1] == L':')
        parent += L'\\';
    return parent;
}

std::string OpenErrorReason(DWORD err) {
    switch (err) {
    case ERROR_SHARING_VIOLATION:   return "in use by another process (sharing violation)";
    case ERROR_LOCK_VIOLATION:      return "locked by another process";
    case ERROR_ACCESS_DENIED:       return "access denied on open";
    case ERROR_WRITE_PROTECT:       return "media is write protected";
    }
    return ErrorText(err);
}

}   // namespace

// ---------------------------------------------------------------------------
// Restart Manager reports which processes have the file open.
std::vector<LLOpenBy> LLFileSecurity::OpenBy(const char* path)
{
    std::vector<LLOpenBy> result;
    std::wstring wPath = Widen(path);
    DWORD session = 0;
    WCHAR sessionKey[CCH_RM_SESSION_KEY + 1] = {};
    if (RmStartSession(&session, 0, sessionKey) != ERROR_SUCCESS)
        return result;

    LPCWSTR files[] = { wPath.c_str() };
    if (RmRegisterResources(session, 1, files, 0, NULL, 0, NULL) == ERROR_SUCCESS) {
        UINT needed = 0, count = 0;
        DWORD reasons = 0;
        DWORD err = RmGetList(session, &needed, &count, NULL, &reasons);
        if (err == ERROR_MORE_DATA && needed != 0) {
            std::vector<RM_PROCESS_INFO> info(needed);
            count = needed;
            if (RmGetList(session, &needed, &count, info.data(), &reasons) == ERROR_SUCCESS) {
                for (UINT idx = 0; idx < count; idx++) {
                    LLOpenBy openBy;
                    openBy.pid = info[idx].Process.dwProcessId;
                    openBy.app = Narrow(info[idx].strAppName);
                    openBy.service = Narrow(info[idx].strServiceShortName);
                    result.push_back(openBy);
                }
            }
        }
    }
    RmEndSession(session);
    return result;
}

// ---------------------------------------------------------------------------
bool LLFileSecurity::Report(std::ostream& out, const char* filePath) {
    std::wstring wPath = Widen(filePath);
    WCHAR fullBuf[MAX_PATH * 4];
    DWORD fullLen = GetFullPathNameW(wPath.c_str(), MAX_PATH * 4, fullBuf, NULL);
    std::wstring fullPath = (fullLen != 0 && fullLen < MAX_PATH * 4) ? std::wstring(fullBuf) : wPath;

    DWORD attr = GetFileAttributesW(fullPath.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) {
        out << "\tError: " << ErrorText(GetLastError()) << "\n";
        return false;
    }
    bool isDir = (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
    bool readOnly = (attr & FILE_ATTRIBUTE_READONLY) != 0;

    // ---- Attributes
    out << "\tType: " << (isDir ? "Directory" : "File") << "\n";
    out << "\tAttributes: " << AttributesText(attr) << "\n";
    if (attr & FILE_ATTRIBUTE_REPARSE_POINT) {
        WIN32_FIND_DATAW findData;
        HANDLE hFind = FindFirstFileW(fullPath.c_str(), &findData);
        if (hFind != INVALID_HANDLE_VALUE) {
            out << "\tReparse: " << ReparseTagText(findData.dwReserved0) << "\n";
            FindClose(hFind);
        }
    }

    // ---- Owner, group, DACL
    PSID pOwner = NULL, pGroup = NULL;
    PACL pDacl = NULL;
    PSECURITY_DESCRIPTOR pSd = NULL;
    DWORD secErr = GetNamedSecurityInfoW(fullPath.c_str(), SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
        &pOwner, &pGroup, &pDacl, NULL, &pSd);
    std::string ownerSid;
    if (secErr == ERROR_SUCCESS) {
        ownerSid = SidString(pOwner);
        out << "\tOwner: " << AccountName(pOwner) << " (" << ownerSid << ")";
        if (ownerSid == sTrustedInstallerSid)
            out << " - Windows system file, take ownership required to change";
        out << "\n";
        out << "\tGroup: " << AccountName(pGroup) << "\n";

        SECURITY_DESCRIPTOR_CONTROL control = 0;
        DWORD revision = 0;
        GetSecurityDescriptorControl(pSd, &control, &revision);
        out << "\tInheritance: " << ((control & SE_DACL_PROTECTED)
            ? "Disabled (protected, parent permissions not inherited)" : "Enabled") << "\n";
        out << "\tPermissions:\n";
        PrintAcl(out, pDacl, isDir);
    } else {
        out << "\tPermissions: " << ErrorText(secErr) << "\n";
    }

    // ---- Mandatory integrity label
    PACL pSacl = NULL;
    PSECURITY_DESCRIPTOR pLabelSd = NULL;
    DWORD fileIntegrity = SECURITY_MANDATORY_MEDIUM_RID;
    DWORD labelPolicy = 0;
    bool hasLabel = false;
    if (GetNamedSecurityInfoW(fullPath.c_str(), SE_FILE_OBJECT, LABEL_SECURITY_INFORMATION,
            NULL, NULL, NULL, &pSacl, &pLabelSd) == ERROR_SUCCESS && pSacl != NULL) {
        ACL_SIZE_INFORMATION aclInfo = {};
        GetAclInformation(pSacl, &aclInfo, sizeof(aclInfo), AclSizeInformation);
        for (DWORD idx = 0; idx < aclInfo.AceCount; idx++) {
            LPVOID pAce = NULL;
            if (GetAce(pSacl, idx, &pAce) && ((ACE_HEADER*)pAce)->AceType == SYSTEM_MANDATORY_LABEL_ACE_TYPE) {
                SYSTEM_MANDATORY_LABEL_ACE* pLabel = (SYSTEM_MANDATORY_LABEL_ACE*)pAce;
                fileIntegrity = SidRid((PSID)&pLabel->SidStart);
                labelPolicy = pLabel->Mask;
                hasLabel = true;
                break;
            }
        }
    }
    if (pLabelSd)
        LocalFree(pLabelSd);
    out << "\tIntegrity: " << IntegrityName(fileIntegrity);
    if (hasLabel) {
        std::vector<std::string> policy;
        if (labelPolicy & SYSTEM_MANDATORY_LABEL_NO_WRITE_UP)   policy.push_back("NoWriteUp");
        if (labelPolicy & SYSTEM_MANDATORY_LABEL_NO_READ_UP)    policy.push_back("NoReadUp");
        if (labelPolicy & SYSTEM_MANDATORY_LABEL_NO_EXECUTE_UP) policy.push_back("NoExecuteUp");
        out << " label " << Join(policy, ",");
    } else {
        out << " (default, no label)";
    }
    out << "\n";

    // ---- Current user / process token
    std::string userSid;
    DWORD procIntegrity = SECURITY_MANDATORY_MEDIUM_RID;
    bool isElevated = false, isFilteredAdmin = false, isAdmin = false;
    bool isOwner = false;
    std::vector<std::string> privileges;
    HANDLE hToken = NULL;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
        std::vector<BYTE> userBuf = TokenInfo(hToken, TokenUser);
        if (!userBuf.empty()) {
            PSID pUser = ((TOKEN_USER*)userBuf.data())->User.Sid;
            userSid = SidString(pUser);
            out << "\tUser: " << AccountName(pUser);
            isOwner = (pOwner != NULL && EqualSid(pUser, pOwner));
        } else {
            out << "\tUser: ?";
        }

        TOKEN_ELEVATION elevation = {};
        DWORD len = sizeof(elevation);
        if (GetTokenInformation(hToken, TokenElevation, &elevation, len, &len))
            isElevated = elevation.TokenIsElevated != 0;
        TOKEN_ELEVATION_TYPE elevationType = TokenElevationTypeDefault;
        len = sizeof(elevationType);
        if (GetTokenInformation(hToken, TokenElevationType, &elevationType, len, &len))
            isFilteredAdmin = (elevationType == TokenElevationTypeLimited);

        BYTE adminSid[SECURITY_MAX_SID_SIZE];
        DWORD sidLen = sizeof(adminSid);
        BOOL member = FALSE;
        if (CreateWellKnownSid(WinBuiltinAdministratorsSid, NULL, adminSid, &sidLen)
                && CheckTokenMembership(NULL, adminSid, &member))
            isAdmin = member != FALSE;
        if (!isOwner && isAdmin && pOwner != NULL && EqualSid(adminSid, pOwner))
            isOwner = true;

        std::vector<BYTE> levelBuf = TokenInfo(hToken, TokenIntegrityLevel);
        if (!levelBuf.empty())
            procIntegrity = SidRid(((TOKEN_MANDATORY_LABEL*)levelBuf.data())->Label.Sid);

        std::vector<BYTE> privBuf = TokenInfo(hToken, TokenPrivileges);
        if (!privBuf.empty()) {
            TOKEN_PRIVILEGES* pPrivs = (TOKEN_PRIVILEGES*)privBuf.data();
            static const wchar_t* sInteresting[] = {
                L"SeTakeOwnershipPrivilege", L"SeBackupPrivilege", L"SeRestorePrivilege", L"SeSecurityPrivilege" };
            for (DWORD idx = 0; idx < pPrivs->PrivilegeCount; idx++) {
                WCHAR name[128];
                DWORD nameLen = 128;
                if (!LookupPrivilegeNameW(NULL, &pPrivs->Privileges[idx].Luid, name, &nameLen))
                    continue;
                for (const wchar_t* want : sInteresting) {
                    if (wcscmp(name, want) == 0)
                        privileges.push_back(Narrow(name));
                }
            }
        }
        CloseHandle(hToken);
    }
    out << ", Elevated: " << YesNo(isElevated)
        << ", Admin: " << (isAdmin ? "Yes" : (isFilteredAdmin ? "Yes (not elevated, run as administrator)" : "No"))
        << ", Integrity: " << IntegrityName(procIntegrity)
        << ", Owner: " << YesNo(isOwner) << "\n";
    if (!privileges.empty())
        out << "\tPrivileges: " << Join(privileges, " ") << "\n";

    // ---- Effective access by current process
    ACCESS_MASK granted = 0;
    DWORD accessErr = 0;
    bool haveAccess = EffectiveAccess(fullPath, granted, accessErr);
    if (haveAccess) {
        out << "\tEffective access: Read " << YesNo((granted & FILE_READ_DATA) != 0)
            << ", " << (isDir ? "AddFile " : "Write ") << YesNo((granted & FILE_WRITE_DATA) != 0)
            << ", Delete " << YesNo((granted & DELETE) != 0)
            << ", ChangePerms " << YesNo((granted & WRITE_DAC) != 0)
            << ", TakeOwner " << YesNo((granted & WRITE_OWNER) != 0)
            << "  [" << RightsText(granted, isDir) << "]\n";
    } else {
        out << "\tEffective access: " << ErrorText(accessErr) << "\n";
    }

    std::wstring parent = ParentDir(fullPath);
    ACCESS_MASK parentGranted = 0;
    bool haveParent = false;
    if (!parent.empty()) {
        DWORD parentErr = 0;
        haveParent = EffectiveAccess(parent, parentGranted, parentErr);
        if (haveParent)
            out << "\tParent folder: DeleteChild " << YesNo((parentGranted & FILE_DELETE_CHILD) != 0)
                << ", AddFile " << YesNo((parentGranted & FILE_ADD_FILE) != 0)
                << "  (" << Narrow(parent) << ")\n";
        else
            out << "\tParent folder: " << ErrorText(parentErr) << "\n";
    }

    // ---- Real open tests (nothing is modified)
    DWORD openDeleteErr = TryOpen(fullPath, DELETE);
    DWORD openWriteErr = TryOpen(fullPath, isDir ? FILE_ADD_FILE : FILE_WRITE_DATA);
    out << "\tOpen for delete: " << (openDeleteErr == 0 ? "Okay" : ErrorText(openDeleteErr)) << "\n";
    out << "\tOpen for " << (isDir ? "add file" : "write") << ": "
        << (openWriteErr == 0 ? "Okay" : ErrorText(openWriteErr)) << "\n";

    std::vector<std::string> lockers;
    if (!isDir) {
        for (const LLOpenBy& openBy : OpenBy(Narrow(fullPath).c_str()))
            lockers.push_back(ToString(openBy));
        out << "\tIn use by: " << (lockers.empty() ? "None found" : Join(lockers, ", ")) << "\n";
    }

    std::string pending = PendingRebootOperation(fullPath);
    if (!pending.empty())
        out << "\tPending: " << pending << "\n";

    bool dirNotEmpty = isDir && DirectoryHasEntries(fullPath);

    // ---- Volume
    bool volReadOnly = false;
    WCHAR volPath[MAX_PATH];
    if (GetVolumePathNameW(fullPath.c_str(), volPath, MAX_PATH)) {
        WCHAR fsName[64] = {};
        DWORD volFlags = 0;
        if (GetVolumeInformationW(volPath, NULL, 0, NULL, NULL, &volFlags, fsName, 64)) {
            volReadOnly = (volFlags & FILE_READ_ONLY_VOLUME) != 0;
            out << "\tVolume: " << Narrow(volPath) << " " << Narrow(fsName)
                << (volReadOnly ? " ReadOnly" : "")
                << ((volFlags & FILE_PERSISTENT_ACLS) ? "" : " (no ACL support)") << "\n";
        }
    }

    // ---- OS protection features
    bool wrpProtected = !isDir && SfcIsFileProtected(NULL, fullPath.c_str()) != FALSE;
    out << "\tWindows Resource Protection: " << (wrpProtected ? "Yes, protected system file" : "No") << "\n";

    CfaInfo cfa = ControlledFolderAccess(fullPath);
    out << "\tControlled Folder Access (Ransomware protection): ";
    if (cfa.known)
        out << CfaModeName(cfa.mode) << (cfa.policy ? " (group policy)" : "");
    else
        out << "Unknown (registry not readable, try elevated)";
    out << ", Protected folder: " << (cfa.protectedBy.empty() ? "No" : "Yes (" + cfa.protectedBy + ")") << "\n";

    out << "\tSmart App Control: " << SmartAppControl()
        << " (only blocks running untrusted programs, not delete or modify)\n";

    // ---- Summary
    std::vector<std::string> deleteWhy, modifyWhy, hints;
    bool permDelete = !haveAccess || (granted & DELETE) || (haveParent && (parentGranted & FILE_DELETE_CHILD));
    bool permWrite = !haveAccess || (granted & FILE_WRITE_DATA);
    bool inUse = !lockers.empty() || openDeleteErr == ERROR_SHARING_VIOLATION || openWriteErr == ERROR_SHARING_VIOLATION;

    if (readOnly) {
        deleteWhy.push_back(isDir ? "ReadOnly attribute (also used by Explorer to mark customized folders)" : "ReadOnly attribute");
        if (!isDir)
            modifyWhy.push_back("ReadOnly attribute");
        hints.push_back("Clear read-only: attrib -r \"" + Narrow(fullPath) + "\"");
    }
    if (!permDelete)
        deleteWhy.push_back("no Delete permission on item and no DeleteChild permission on parent folder");
    if (!permWrite)
        modifyWhy.push_back(isDir ? "no AddFile permission" : "no Write permission");
    if (hasLabel && (labelPolicy & SYSTEM_MANDATORY_LABEL_NO_WRITE_UP) && fileIntegrity > procIntegrity) {
        std::string why = "integrity label " + IntegrityName(fileIntegrity) + " above process " + IntegrityName(procIntegrity);
        deleteWhy.push_back(why);
        modifyWhy.push_back(why);
    }
    if (openDeleteErr != 0 && (openDeleteErr != ERROR_ACCESS_DENIED || permDelete))
        deleteWhy.push_back(OpenErrorReason(openDeleteErr));
    if (openWriteErr != 0 && (openWriteErr != ERROR_ACCESS_DENIED || permWrite) && !(readOnly && !isDir && openWriteErr == ERROR_ACCESS_DENIED))
        modifyWhy.push_back(OpenErrorReason(openWriteErr));
    if (dirNotEmpty)
        deleteWhy.push_back("directory not empty");
    if (volReadOnly) {
        deleteWhy.push_back("read-only volume");
        modifyWhy.push_back("read-only volume");
    }
    if (wrpProtected) {
        deleteWhy.push_back("Windows Resource Protection");
        modifyWhy.push_back("Windows Resource Protection");
    }
    if (CfaBlocks(cfa)) {
        const char* why = "Controlled Folder Access blocks apps which are not allowed";
        deleteWhy.push_back(why);
        modifyWhy.push_back(why);
        hints.push_back("Windows Security > Virus & threat protection > Ransomware protection > Allow an app through Controlled folder access");
    }

    if (inUse && !lockers.empty())
        hints.push_back("Close: " + Join(lockers, ", "));
    if (wrpProtected || ownerSid == sTrustedInstallerSid) {
        hints.push_back("Windows system file owned by TrustedInstaller, changing it can break Windows (use sfc /scannow to repair)");
    } else if ((!permDelete || !permWrite) && !isOwner) {
        if (isFilteredAdmin && !isElevated)
            hints.push_back("Run elevated (as administrator) to use admin rights");
        hints.push_back("Take ownership: takeown /f \"" + Narrow(fullPath) + "\"" + (isDir ? " /r /d y" : "")
            + " then grant: icacls \"" + Narrow(fullPath) + "\" /grant %USERNAME%:F" + (isDir ? " /t" : ""));
    } else if (!permDelete || !permWrite) {
        hints.push_back("Grant access: icacls \"" + Narrow(fullPath) + "\" /grant %USERNAME%:F" + (isDir ? " /t" : ""));
    }

    out << "\tCan delete: " << (deleteWhy.empty() ? "Yes" : "No - " + Join(deleteWhy, "; ")) << "\n";
    out << "\tCan modify: " << (modifyWhy.empty() ? "Yes" : "No - " + Join(modifyWhy, "; ")) << "\n";
    if (!deleteWhy.empty() || !modifyWhy.empty()) {
        for (const std::string& hint : hints)
            out << "\tHint: " << hint << "\n";
    }

    if (pSd)
        LocalFree(pSd);
    return true;
}

#else   // POSIX - Phase 7, not yet built or tested

#include <sys/stat.h>
#include <unistd.h>
#include <pwd.h>
#include <grp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

namespace {

std::string ModeText(mode_t mode) {
    char text[11] = "----------";
    if (S_ISDIR(mode))  text[0] = 'd';
    if (S_ISLNK(mode))  text[0] = 'l';
    const char* rwx = "rwxrwxrwx";
    for (int idx = 0; idx < 9; idx++)
        if (mode & (1 << (8 - idx)))
            text[idx + 1] = rwx[idx];
    if (mode & S_ISUID) text[3] = (mode & S_IXUSR) ? 's' : 'S';
    if (mode & S_ISGID) text[6] = (mode & S_IXGRP) ? 's' : 'S';
    if (mode & S_ISVTX) text[9] = (mode & S_IXOTH) ? 't' : 'T';
    return text;
}

std::string UserName(uid_t uid) {
    struct passwd* pw = getpwuid(uid);
    return (pw ? std::string(pw->pw_name) : std::string("?")) + " (" + std::to_string(uid) + ")";
}

std::string GroupName(gid_t gid) {
    struct group* gr = getgrgid(gid);
    return (gr ? std::string(gr->gr_name) : std::string("?")) + " (" + std::to_string(gid) + ")";
}

std::string ParentDir(const std::string& path) {
    std::string dir = path;
    while (dir.size() > 1 && dir.back() == '/')
        dir.pop_back();
    size_t pos = dir.find_last_of('/');
    if (pos == std::string::npos)
        return ".";
    return pos == 0 ? "/" : dir.substr(0, pos);
}

const char* YesNo(bool value) { return value ? "Yes" : "No"; }

std::string Join(const std::vector<std::string>& parts, const char* sep) {
    std::string result;
    for (const std::string& part : parts)
        result += (result.empty() ? "" : sep) + part;
    return result;
}

}   // namespace

// lsof -F pc prints records "p<pid>" followed by "c<command>".
std::vector<LLOpenBy> LLFileSecurity::OpenBy(const char* path)
{
    std::vector<LLOpenBy> result;
    std::string cmd = "lsof -F pc -- '" + std::string(path) + "' 2>/dev/null";
    FILE* pipe = popen(cmd.c_str(), "r");
    if (pipe == NULL)
        return result;
    char line[1024];
    while (fgets(line, sizeof(line), pipe)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == 'p') {
            LLOpenBy openBy;
            openBy.pid = strtoul(line + 1, NULL, 10);
            result.push_back(openBy);
        } else if (line[0] == 'c' && !result.empty()) {
            result.back().app = line + 1;
        }
    }
    pclose(pipe);
    return result;
}

bool LLFileSecurity::Report(std::ostream& out, const char* path)
{
    struct stat info;
    if (lstat(path, &info) != 0) {
        out << "\tError: " << strerror(errno) << "\n";
        return false;
    }
    bool isDir = S_ISDIR(info.st_mode);
    std::string parent = ParentDir(path);
    struct stat parentInfo;
    bool haveParent = stat(parent.c_str(), &parentInfo) == 0;

    out << "\tType: " << (isDir ? "Directory" : (S_ISLNK(info.st_mode) ? "Symbolic link" : "File")) << "\n";
    out << "\tMode: " << ModeText(info.st_mode) << "\n";
    out << "\tOwner: " << UserName(info.st_uid) << "\n";
    out << "\tGroup: " << GroupName(info.st_gid) << "\n";

    std::vector<std::string> flags;
#if defined(UF_IMMUTABLE)
    if (info.st_flags & UF_IMMUTABLE)   flags.push_back("uchg(user immutable)");
    if (info.st_flags & SF_IMMUTABLE)   flags.push_back("schg(system immutable)");
    if (info.st_flags & UF_APPEND)      flags.push_back("uappnd");
    if (info.st_flags & SF_APPEND)      flags.push_back("sappnd");
#endif
    if (!flags.empty())
        out << "\tFlags: " << Join(flags, " ") << "\n";

    uid_t uid = geteuid();
    out << "\tUser: " << UserName(uid) << ", Root: " << YesNo(uid == 0) << "\n";

    bool canWrite = access(path, W_OK) == 0;
    bool parentWrite = haveParent && access(parent.c_str(), W_OK | X_OK) == 0;
    bool sticky = haveParent && (parentInfo.st_mode & S_ISVTX) != 0;
    bool stickyBlocks = sticky && uid != 0 && uid != info.st_uid && uid != parentInfo.st_uid;
    out << "\tEffective access: Read " << YesNo(access(path, R_OK) == 0)
        << ", Write " << YesNo(canWrite) << "\n";
    out << "\tParent folder: Write " << YesNo(parentWrite) << ", Sticky " << YesNo(sticky)
        << "  (" << parent << ")\n";

    std::vector<std::string> openBy;
    if (!isDir) {
        for (const LLOpenBy& item : OpenBy(path))
            openBy.push_back(ToString(item));
        out << "\tIn use by: " << (openBy.empty() ? "None found" : Join(openBy, ", ")) << "\n";
    }

    std::vector<std::string> deleteWhy, modifyWhy;
    if (!parentWrite)
        deleteWhy.push_back("no write permission on parent folder");
    if (stickyBlocks)
        deleteWhy.push_back("parent folder sticky bit and not owner");
    if (!canWrite)
        modifyWhy.push_back("no write permission");
    if (!flags.empty()) {
        deleteWhy.push_back("immutable/append-only flag");
        modifyWhy.push_back("immutable/append-only flag");
    }
    out << "\tCan delete: " << (deleteWhy.empty() ? "Yes" : "No - " + Join(deleteWhy, "; ")) << "\n";
    out << "\tCan modify: " << (modifyWhy.empty() ? "Yes" : "No - " + Join(modifyWhy, "; ")) << "\n";
    return true;
}

#endif  // HAVE_WIN
