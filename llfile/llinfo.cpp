//-----------------------------------------------------------------------------
// llInfo - List information about an executable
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


#include <iostream>
#include <assert.h>
#include "llinfo.h"
#include "platform/llsecurity.h"

#include <string>
#include "llplatform.h"
#ifdef _WIN32
#include <winioctl.h>
#endif
#include <format>

#include <vector>
#ifdef _WIN32
#include <SetupAPI.h>
#include <devguid.h>
#endif

#ifdef _WIN32
#include <Wbemidl.h> // For WMI
#include <comdef.h>  // For _bstr_t
#endif

#pragma comment(lib, "wbemuuid.lib")
#pragma comment(lib, "setupapi.lib")

#include "llplatform.h"
#include <iostream>
#include <vector>
#include <ctime>

#pragma comment(lib, "version.lib")

// Authenticode signature verification (WIN32_LEAN_AND_MEAN excludes wincrypt.h)
#ifdef _WIN32
#include <wincrypt.h>
#include <wintrust.h>
#include <softpub.h>
#include <mscat.h>
#include <bcrypt.h>
#endif

#pragma comment(lib, "wintrust.lib")
#pragma comment(lib, "crypt32.lib")


// ---------------------------------------------------------------------------

static const char sHelp[] =
" Size " LLVERSION "\n"
"\n"
"  List information about executables and dlls\n"
"  Includes version strings, PE header info, download zone (Mark-of-the-Web),\n"
"  requested elevation (manifest) and Authenticode signature status.\n"
"  With -S list permissions, ownership and OS protection of any file or\n"
"  directory to explain why it can not be deleted or modified.\n"
"\n"
"  !0eSyntax:!0f\n"
"    [<switches>]... \n"
"\n"
"  !0eWhere switches are:!0f\n"
"   !02-?!0f                ; Show this help\n"
"   !02-G!0f=<regPattern>   ; Grep output \n"
"   !02-S!0f                ; Security: attributes, owner, permissions (ACL), integrity,\n"
"                       ;  effective access, who has file open, pending reboot delete,\n"
"                       ;  Windows Resource Protection, Controlled Folder Access\n"
"                       ;  (Ransomware protection) and Smart App Control\n"
"\n"
"  !0eExamples:!0f\n"
"   ; List executable properties if machine type is 64 bit\n"
"   x -G=\"Machine: 64\" *.exe \n"
"   ; List executables downloaded from the internet\n"
"   x -G=\"Downloaded: Yes\" *.exe \n"
"   ; List unsigned executables\n"
"   x -G=\"Signed: No\" *.exe \n"
"   ; List executables which require admin\n"
"   x -G=\"Elevation: requireAdministrator\" *.exe \n"
"   ; Explain why a file or directory can not be deleted or changed\n"
"   x -S c:\\path\\file.txt \n"
"   x -S c:\\path\\folder \n"
"   ; List files in a tree which can not be deleted\n"
"   x -S -r -G=\"Can delete: No\" c:\\path\\* \n"
"\n"
"\n";

#ifdef HAVE_WIN
bool PrintVersionStrings(std::ostream& out, const char* filePath) {
    bool okay = false;
    DWORD dwHandle = 0;
    DWORD dwSize = GetFileVersionInfoSize(filePath, &dwHandle);
    if (dwSize == 0) 
        return false;

    std::vector<BYTE> buffer(dwSize);
    if (!GetFileVersionInfo(filePath, dwHandle, dwSize, &buffer[0]))
        return false;

    // 1. Get the Translation info (Language and CodePage)
    struct LANGANDCODEPAGE {
        WORD wLanguage;
        WORD wCodePage;
    } *lpTranslate;
    UINT cbTranslate = 0;

    if (VerQueryValue(&buffer[0], "\\VarFileInfo\\Translation", (LPVOID*)&lpTranslate, &cbTranslate)) {
        // Typically take the first available language
        char subBlock[256];
        const char* keys[] = {"CompanyName", "LegalTrademarks", "FileDescription", "Comments", "OriginalFileName", "FileVersion", "LegalCopyright", "ProductName", "ProductVersion"};

        for (auto key : keys) {
            snprintf(subBlock, sizeof(subBlock), "\\StringFileInfo\\%04x%04x\\%s",
                       lpTranslate[0].wLanguage, lpTranslate[0].wCodePage, key);

            const char* lpBuffer = NULL;
            UINT dwBytes = 0;
            if (VerQueryValue(&buffer[0], subBlock, (LPVOID*)&lpBuffer, &dwBytes)) {
               out << "\t" << key << ": " << lpBuffer << std::endl;
            }
            okay = true;
        }

        if (okay) {
            int numLangs = cbTranslate / sizeof(LANGANDCODEPAGE);
            out << "\tLanguages: " << numLangs << std::endl;
        }
    }

    if (okay) {
        VS_FIXEDFILEINFO* lpFileInfo;
        UINT cbFileInfo;
        if (VerQueryValue(&buffer[0], "\\", (LPVOID*)&lpFileInfo, &cbFileInfo)) {
            // You now have access to numeric versioning
            DWORD dwMajor = HIWORD(lpFileInfo->dwFileVersionMS);
            DWORD dwMinor = LOWORD(lpFileInfo->dwFileVersionMS);

            // Check flags like:
            // VS_FF_DEBUG        - Is it a debug build?
            // VS_FF_PRERELEASE   - Is it a beta/pre-release?
            if (( lpFileInfo->dwFileFlags & VS_FF_DEBUG ) == VS_FF_DEBUG)
                out << "\tBuildType: Debug\n";
            else if (lpFileInfo->dwFileFlags != 0)
                out << "\tBuildFlags: " << lpFileInfo->dwFileFlags << std::endl;
        }
    }

    return okay;
}

bool PrintBinaryInfo(std::ostream& out, const char* filePath) {
    bool okay = false;
    LLHandle hFile = CreateFile(filePath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (hFile == INVALID_HANDLE_VALUE)
        return false;

    LARGE_INTEGER fileSize;
    if (!GetFileSizeEx(hFile, &fileSize) || fileSize.QuadPart < (LONGLONG)sizeof(IMAGE_DOS_HEADER)) {
        CloseHandle(hFile);
        return false;
    }

    LLHandle hMapping = CreateFileMapping(hFile, NULL, PAGE_READONLY, 0, 0, NULL);
    if (hMapping == NULL) {
        CloseHandle(hFile);
        return false;
    }
    LPVOID lpBase = MapViewOfFile(hMapping, FILE_MAP_READ, 0, 0, 0);
    if (lpBase == NULL) {
        CloseHandle(hMapping);
        CloseHandle(hFile);
        return false;
    }

    PIMAGE_DOS_HEADER dosHeader = (PIMAGE_DOS_HEADER)lpBase;

    if (dosHeader->e_magic == 0x5A4D) {
        // out << "\tDos Header\n";
        out << "\tCode Pages: " << dosHeader->e_cp << std::endl;
        out << "\tRelocations: " << dosHeader->e_crlc << std::endl;
        out << "\tMin extra: " << dosHeader->e_minalloc << std::endl;
        out << "\tMax extra: " << dosHeader->e_maxalloc << std::endl;
        out << "\tStack Size: " << dosHeader->e_ss << std::endl;
                      
        LONGLONG ntOffset = dosHeader->e_lfanew;
        bool ntInFile = ntOffset >= 0 &&
            ntOffset + (LONGLONG)sizeof(IMAGE_NT_HEADERS) <= fileSize.QuadPart;
        PIMAGE_NT_HEADERS ntHeaders = ntInFile ? (PIMAGE_NT_HEADERS)( (BYTE*)lpBase + ntOffset ) : NULL;

        if (ntHeaders != NULL && ntHeaders->Signature == 0x00004550) {
            // out << "\tNT Header\n";
            // Machine Type
            if (ntHeaders->FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64)
                out << "\tMachine: 64-bit" << std::endl;
            else if (ntHeaders->FileHeader.Machine == IMAGE_FILE_MACHINE_I386)
                out << "\tMachine: 32-bit" << std::endl;


            // Link Date (TimeDateStamp is seconds since Jan 1, 1970)
            time_t linkTime = (time_t)ntHeaders->FileHeader.TimeDateStamp;
            char timeBuf[26];
            ctime_s(timeBuf, sizeof(timeBuf), &linkTime);
            out << "\tCompiled: " << timeBuf;
            okay = true;
        }
    }

    UnmapViewOfFile(lpBase);
    CloseHandle(hMapping);
    CloseHandle(hFile);
    return okay;
}

// ---------------------------------------------------------------------------
static std::wstring ToWide(const char* str) {
    int len = MultiByteToWideChar(CP_ACP, 0, str, -1, NULL, 0);
    if (len <= 0)
        return std::wstring();
    std::wstring wide(len, L'\0');
    MultiByteToWideChar(CP_ACP, 0, str, -1, &wide[0], len);
    wide.resize(len - 1);
    return wide;
}

static std::string ToNarrow(const wchar_t* wstr, int wlen = -1) {
    int len = WideCharToMultiByte(CP_ACP, 0, wstr, wlen, NULL, 0, NULL, NULL);
    if (len <= 0)
        return std::string();
    std::string narrow(len, '\0');
    WideCharToMultiByte(CP_ACP, 0, wstr, wlen, &narrow[0], len, NULL, NULL);
    if (wlen == -1)
        narrow.resize(len - 1);
    return narrow;
}

static std::string TrimEol(std::string str) {
    while (!str.empty() && (str.back() == '\r' || str.back() == '\n' || str.back() == ' ' || str.back() == '\0'))
        str.pop_back();
    return str;
}

// ---------------------------------------------------------------------------
// Mark-of-the-Web: browsers/downloaders attach an NTFS alternate data stream
// named "Zone.Identifier" containing [ZoneTransfer] ZoneId=N, HostUrl=...
bool PrintZoneInfo(std::ostream& out, const char* filePath) {
    std::string adsPath = std::string(filePath) + ":Zone.Identifier";
    LLHandle hFile = CreateFile(adsPath.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        out << "\tDownloaded: No\n";
        return false;
    }

    std::vector<char> buffer(16 * 1024);
    DWORD bytesRead = 0;
    ReadFile(hFile, buffer.data(), (DWORD)buffer.size(), &bytesRead, NULL);
    CloseHandle(hFile);

    std::string content;
    if (bytesRead >= 2 && (BYTE)buffer[0] == 0xFF && (BYTE)buffer[1] == 0xFE) {
        // UTF-16LE with BOM
        content = ToNarrow((const wchar_t*)(buffer.data() + 2), (int)((bytesRead - 2) / sizeof(wchar_t)));
    } else {
        content.assign(buffer.data(), bytesRead);
    }

    static const char* sZoneNames[] = { "Local machine", "Local intranet", "Trusted sites", "Internet", "Restricted sites" };
    std::string zoneId, hostUrl, referrerUrl;
    std::istringstream lines(content);
    std::string line;
    while (std::getline(lines, line)) {
        line = TrimEol(line);
        if (LLStrNICmp(line.c_str(), "ZoneId=", 7) == 0)
            zoneId = line.substr(7);
        else if (LLStrNICmp(line.c_str(), "HostUrl=", 8) == 0)
            hostUrl = line.substr(8);
        else if (LLStrNICmp(line.c_str(), "ReferrerUrl=", 12) == 0)
            referrerUrl = line.substr(12);
    }

    out << "\tDownloaded: Yes, Zone.Identifier";
    if (!zoneId.empty()) {
        int zone = atoi(zoneId.c_str());
        out << " ZoneId=" << zoneId;
        if (zone >= 0 && zone < (int)std::size(sZoneNames))
            out << " (" << sZoneNames[zone] << ")";
    }
    out << std::endl;
    if (!hostUrl.empty())
        out << "\tHostUrl: " << hostUrl << std::endl;
    if (!referrerUrl.empty())
        out << "\tReferrerUrl: " << referrerUrl << std::endl;
    return true;
}

// ---------------------------------------------------------------------------
// Find attribute value inside the xml tag which starts at tagPos, ex: level="asInvoker"
static std::string GetXmlAttr(const std::string& xml, size_t tagPos, const char* attr) {
    size_t tagEnd = xml.find('>', tagPos);
    std::string tag = xml.substr(tagPos, (tagEnd == std::string::npos) ? std::string::npos : tagEnd - tagPos);
    size_t pos = tag.find(attr);
    if (pos == std::string::npos)
        return std::string();
    pos = tag.find_first_of("\"'", pos + strlen(attr));
    if (pos == std::string::npos)
        return std::string();
    char quote = tag[pos];
    size_t end = tag.find(quote, pos + 1);
    if (end == std::string::npos)
        return std::string();
    return tag.substr(pos + 1, end - pos - 1);
}

// Requested elevation comes from the embedded application manifest
// <requestedExecutionLevel level="asInvoker|highestAvailable|requireAdministrator" uiAccess="false"/>
bool PrintElevationInfo(std::ostream& out, const char* filePath) {
    HMODULE hMod = LoadLibraryEx(filePath, NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (hMod == NULL)
        return false;

    std::string manifest;
    // Resource id 1 = exe manifest, 2 = dll isolation manifest, 3 = dll (no isolation)
    for (WORD id = 1; id <= 3 && manifest.empty(); id++) {
        HRSRC hRes = FindResource(hMod, MAKEINTRESOURCE(id), MAKEINTRESOURCE(24) /* RT_MANIFEST */);
        if (hRes != NULL) {
            HGLOBAL hData = LoadResource(hMod, hRes);
            const char* pData = (const char*)LockResource(hData);
            DWORD size = SizeofResource(hMod, hRes);
            if (pData != NULL && size != 0)
                manifest.assign(pData, size);
        }
    }
    FreeLibrary(hMod);

    if (manifest.empty()) {
        out << "\tElevation: asInvoker (default, no manifest)\n";
        return true;
    }

    size_t pos = manifest.find("requestedExecutionLevel");
    if (pos == std::string::npos) {
        out << "\tElevation: asInvoker (default, not in manifest)\n";
    } else {
        std::string level = GetXmlAttr(manifest, pos, "level");
        std::string uiAccess = GetXmlAttr(manifest, pos, "uiAccess");
        const char* desc = "";
        if (level == "requireAdministrator")
            desc = " (requires admin, UAC prompt)";
        else if (level == "highestAvailable")
            desc = " (admin if user is an administrator)";
        else if (level == "asInvoker")
            desc = " (no elevation)";
        out << "\tElevation: " << (level.empty() ? "unknown" : level) << desc << std::endl;
        if (LLStrICmp(uiAccess.c_str(), "true") == 0)
            out << "\tUIAccess: true\n";
    }

    // <autoElevate>true</autoElevate> (honored only for Windows-signed binaries)
    size_t autoPos = manifest.find("autoElevate>");
    if (autoPos != std::string::npos) {
        size_t valBeg = autoPos + 12;
        size_t valEnd = manifest.find('<', valBeg);
        std::string value = manifest.substr(valBeg, (valEnd == std::string::npos) ? 0 : valEnd - valBeg);
        if (value.find("true") != std::string::npos)
            out << "\tAutoElevate: true\n";
    }

    return true;
}

// ---------------------------------------------------------------------------
static std::string CertName(PCCERT_CONTEXT pCert, DWORD flags) {
    char name[512] = "";
    CertGetNameString(pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, flags, NULL, name, sizeof(name));
    return name;
}

static std::string FormatFileTime(const LLFileTime& ft) {
    SYSTEMTIME utc, local;
    if (!FileTimeToSystemTime(&ft, &utc) || !SystemTimeToTzSpecificLocalTime(NULL, &utc, &local))
        return std::string();
    return std::format("{:04}-{:02}-{:02} {:02}:{:02}:{:02}",
        local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute, local.wSecond);
}

static const char* TrustStatusMsg(LONG status) {
    switch (status) {
    case ERROR_SUCCESS:                 return "Valid";
    case TRUST_E_NOSIGNATURE:           return "Not signed";
    case TRUST_E_EXPLICIT_DISTRUST:     return "Invalid, explicitly distrusted";
    case TRUST_E_SUBJECT_NOT_TRUSTED:   return "Invalid, not trusted";
    case CRYPT_E_SECURITY_SETTINGS:     return "Invalid, blocked by security policy";
    case CERT_E_UNTRUSTEDROOT:          return "Invalid, untrusted root certificate";
    case CERT_E_CHAINING:               return "Invalid, cannot chain to trusted root";
    case TRUST_E_BAD_DIGEST:            return "Invalid, file modified after signing";
    case CERT_E_EXPIRED:                return "Invalid, certificate expired";
    case CERT_E_REVOKED:                return "Invalid, certificate revoked";
    case TRUST_E_CERT_SIGNATURE:        return "Invalid, bad certificate signature";
    case CERT_E_WRONG_USAGE:            return "Invalid, certificate not valid for code signing";
    default:                            return NULL;
    }
}

// Run WinVerifyTrust and print signer details from the state data.
static LONG VerifyTrust(std::ostream& out, WINTRUST_DATA& trustData, const char* how) {
    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    trustData.cbStruct = sizeof(trustData);
    trustData.dwUIChoice = WTD_UI_NONE;
    trustData.fdwRevocationChecks = WTD_REVOKE_NONE;
    trustData.dwStateAction = WTD_STATEACTION_VERIFY;
    trustData.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;  // No network access

    LONG status = WinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &action, &trustData);

    if (status != TRUST_E_NOSIGNATURE) {
        const char* msg = TrustStatusMsg(status);
        out << "\tSigned: Yes (" << how << "), ";
        if (msg != NULL)
            out << msg;
        else
            out << std::format("Invalid, error 0x{:08X}", (unsigned long)status);
        out << std::endl;

        CRYPT_PROVIDER_DATA* pProvData = (trustData.hWVTStateData != NULL)
            ? WTHelperProvDataFromStateData(trustData.hWVTStateData) : NULL;
        CRYPT_PROVIDER_SGNR* pSigner = (pProvData != NULL)
            ? WTHelperGetProvSignerFromChain(pProvData, 0, FALSE, 0) : NULL;
        if (pSigner != NULL && pSigner->csCertChain > 0 && pSigner->pasCertChain[0].pCert != NULL) {
            PCCERT_CONTEXT pLeaf = pSigner->pasCertChain[0].pCert;
            PCCERT_CONTEXT pRoot = pSigner->pasCertChain[pSigner->csCertChain - 1].pCert;
            bool selfSigned = CertCompareCertificateName(X509_ASN_ENCODING,
                &pLeaf->pCertInfo->Subject, &pLeaf->pCertInfo->Issuer) != FALSE;

            out << "\tSigner: " << CertName(pLeaf, 0) << std::endl;
            out << "\tIssuer: " << CertName(pLeaf, CERT_NAME_ISSUER_FLAG) << std::endl;
            if (pRoot != NULL && pRoot != pLeaf)
                out << "\tRoot CA: " << CertName(pRoot, 0) << std::endl;
            out << "\tSelf-signed: " << (selfSigned ? "Yes" : "No") << std::endl;
            out << "\tCert Expires: " << FormatFileTime(pLeaf->pCertInfo->NotAfter) << std::endl;
            if (pSigner->csCounterSigners > 0 && pSigner->pasCounterSigners != NULL)
                out << "\tTimestamp: " << FormatFileTime(pSigner->pasCounterSigners[0].sftVerifyAsOf) << std::endl;
            else
                out << "\tTimestamp: None\n";
        }
    }

    trustData.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &action, &trustData);
    return status;
}

// Check for a signature in a system security catalog (how most Windows files are signed).
static bool VerifyCatalog(std::ostream& out, const std::wstring& wFilePath) {
    bool found = false;
    LLHandle hFile = CreateFileW(wFilePath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (hFile == INVALID_HANDLE_VALUE)
        return false;

    HCATADMIN hCatAdmin = NULL;
    if (CryptCATAdminAcquireContext2(&hCatAdmin, NULL, BCRYPT_SHA256_ALGORITHM, NULL, 0)) {
        DWORD cbHash = 0;
        CryptCATAdminCalcHashFromFileHandle2(hCatAdmin, hFile, &cbHash, NULL, 0);
        std::vector<BYTE> hash(cbHash);
        if (cbHash != 0 && CryptCATAdminCalcHashFromFileHandle2(hCatAdmin, hFile, &cbHash, hash.data(), 0)) {
            HCATINFO hCatInfo = CryptCATAdminEnumCatalogFromHash(hCatAdmin, hash.data(), cbHash, 0, NULL);
            if (hCatInfo != NULL) {
                CATALOG_INFO catInfo = { sizeof(catInfo) };
                if (CryptCATCatalogInfoFromContext(hCatInfo, &catInfo, 0)) {
                    std::wstring memberTag;
                    for (BYTE b : hash)
                        memberTag += std::format(L"{:02X}", b);

                    WINTRUST_CATALOG_INFO wtCatalog = { sizeof(wtCatalog) };
                    wtCatalog.pcwszCatalogFilePath = catInfo.wszCatalogFile;
                    wtCatalog.pcwszMemberFilePath = wFilePath.c_str();
                    wtCatalog.pcwszMemberTag = memberTag.c_str();
                    wtCatalog.hMemberFile = hFile;
                    wtCatalog.pbCalculatedFileHash = hash.data();
                    wtCatalog.cbCalculatedFileHash = cbHash;
                    wtCatalog.hCatAdmin = hCatAdmin;

                    WINTRUST_DATA trustData = { 0 };
                    trustData.dwUnionChoice = WTD_CHOICE_CATALOG;
                    trustData.pCatalog = &wtCatalog;
                    VerifyTrust(out, trustData, "catalog");
                    out << "\tCatalog: " << ToNarrow(catInfo.wszCatalogFile) << std::endl;
                    found = true;
                }
                CryptCATAdminReleaseCatalogContext(hCatAdmin, hCatInfo, 0);
            }
        }
        CryptCATAdminReleaseContext(hCatAdmin, 0);
    }
    CloseHandle(hFile);
    return found;
}

// Authenticode signature - embedded in the file, or via a system catalog.
bool PrintSignatureInfo(std::ostream& out, const char* filePath) {
    std::wstring wFilePath = ToWide(filePath);

    WINTRUST_FILE_INFO fileInfo = { sizeof(fileInfo) };
    fileInfo.pcwszFilePath = wFilePath.c_str();

    WINTRUST_DATA trustData = { 0 };
    trustData.dwUnionChoice = WTD_CHOICE_FILE;
    trustData.pFile = &fileInfo;

    LONG status = VerifyTrust(out, trustData, "embedded");
    if (status == TRUST_E_NOSIGNATURE && !VerifyCatalog(out, wFilePath)) {
        out << "\tSigned: No\n";
        return false;
    }
    return true;
}
#else
// POSIX: version resources, PE headers, Mark-of-the-Web, manifests and Authenticode
// are Windows executable features. Without version strings a file is not listed
// (see ProcessEntry); -S (security report) works on all platforms.
bool PrintVersionStrings(std::ostream&, const char*) { return false; }
bool PrintBinaryInfo(std::ostream&, const char*) { return false; }
bool PrintZoneInfo(std::ostream&, const char*) { return false; }
bool PrintElevationInfo(std::ostream&, const char*) { return false; }
bool PrintSignatureInfo(std::ostream&, const char*) { return false; }
#endif


LLInfoConfig LLInfo::sConfig;

// ---------------------------------------------------------------------------
LLInfo::LLInfo() :
	m_exitOp(LLSup::eOpNone),
	m_exitValue(0),
	m_countExitOkayCnt(0),
	m_countExitShowCnt(0),
	m_security(false)
{
    sConfigp = &GetConfig();
}
    
// ---------------------------------------------------------------------------
LLConfig& LLInfo::GetConfig() 
{
    return sConfig;
}

// ---------------------------------------------------------------------------
int LLInfo::StaticRun(const char* cmdOpts, int argc, const char* pDirs[])
{
    LLInfo llInfo;
    return llInfo.Run(cmdOpts, argc, pDirs);
}

// ---------------------------------------------------------------------------
int LLInfo::Run(const char* cmdOpts, int argc, const char* pDirs[])
{
    std::string str;

    // Initialize run stats
    size_t nFiles = 0;

    if (argc == 0 && *cmdOpts == '\0')
        cmdOpts = "?";

    // Setup default as needed.
    if (argc == 0 && strstr(cmdOpts, "I=") == 0)
    {
        const char* sDefDir[] = {"*"};
        argc  = sizeof(sDefDir)/sizeof(sDefDir[0]);
        pDirs = sDefDir;
    }

    // Parse options
    while (*cmdOpts)
    {
        switch (*cmdOpts)
        {
        case '?':
            Colorize(std::cout, sHelp);
            return sIgnore;
        case 'S':   // Security report on files and directories
            m_security = true;
            break;
        default:
            if ( !ParseBaseCmds(cmdOpts))
                 return sError;
            break;
        }

        // Advance to next parameter
        LLSup::AdvCmd(cmdOpts);
    }

#ifndef HAVE_WIN
    // Only the -S security report works off Windows (see PrintVersionStrings).
    if (!m_security)
    {
        LLMsg::NotSupported("Executable info (version, PE header, signature; use -S for security)");
        return sError;
    }
#endif

    if (m_inFile.length() != 0)
    {
        LLSup::ReadFileList(m_inFile.c_str(), EntryCb, this);
    }

    // Iterate over dir patterns.
    for (int argn = 0; argn < argc; argn++)
    {
        // -S on a directory (no wildcard) reports the directory itself.
        if (m_security && LLPath::IsDirectory(pDirs[argn]) && strpbrk(pDirs[argn], "*?") == NULL)
        {
            ReportSecurity(pDirs[argn]);
            nFiles++;
            continue;
        }
        bool recurse = m_dirScan.m_recurse;
        m_dirScan.m_recurse &= !LLPath::IsFile(pDirs[argn]);
        m_dirScan.Init(pDirs[argn], NULL, m_dirScan.m_recurse);
        nFiles += m_dirScan.GetFilesInDirectory();
        m_dirScan.m_recurse = recurse;
    }

    if (m_echo)
    {
        if (m_countError != 0)
            LLMsg::Out() << m_countError << " Errors\n";
        if (m_countIgnored != 0)
            LLMsg::Out() <<  m_countIgnored << " Ignored\n";
		if (m_countExitOkayCnt != 0)
			LLMsg::Out() << m_countExitOkayCnt << " ExitOkay\n";
		if (m_countExitShowCnt != 0)
			LLMsg::Out() << m_countExitShowCnt << " ExitShow\n";

        DWORD mseconds = LLTime::TickMsec() - m_startTick;
        LLMsg::PresentMseconds(mseconds);
    }  
	else if (m_exitOp != LLSup::eOpNone)
	{
		const char* sOp[] = { "", "Equal", "Greater", "Less", "NotEqual" };
		LLMsg::Out() << "Exit Test:" << sOp[m_exitOp] << " " << m_exitValue << std::endl;
		LLMsg::Out() << m_countExitOkayCnt << " ExitOkay\n";
		LLMsg::Out() << m_countExitShowCnt << " ExitShow\n";
	}

	return ExitStatus((int)nFiles);
}


// ---------------------------------------------------------------------------
void LLInfo::ReportSecurity(const char* path)
{
    std::ostringstream sout;
    bool isDir = LLPath::IsDirectory(path);
    LLFileSecurity::Report(sout, path);
    if (!isDir)
        PrintZoneInfo(sout, path);     // Mark-of-the-Web feeds Smart App Control

    std::string str = sout.str();
    if (m_grepLinePat.flags() == 0 || std::regex_search(str.begin(), str.end(), m_grepLinePat)) {
        std::cout << (isDir ? "Directory: " : "File: ") << path << "\n";
        std::cout << str;
        std::cout << "\n";
    }
}

// ---------------------------------------------------------------------------
int LLInfo::ProcessEntry(
        const char* pDir,
        const LLFindData* pFileData,
        int depth)      // 0...n is directory depth, -n end-of nth diretory
{
    if (!FilterDir(pDir, pFileData, depth))
        return sIgnore;

    if (m_security) {
        if (depth >= 0)     // skip end-of-directory callback
            ReportSecurity(m_srcPath);
        return sIgnore;
    }

    if (m_isDir)
        return sIgnore;

    std::ostringstream sout;
 
    if (PrintVersionStrings(sout, m_srcPath) ) {
        PrintBinaryInfo(sout, m_srcPath);
        PrintZoneInfo(sout, m_srcPath);
        PrintElevationInfo(sout, m_srcPath);
        PrintSignatureInfo(sout, m_srcPath);

        std::string str = sout.str();
        int flags = m_grepLinePat.flags();
        if (flags == 0 || std::regex_search(str.begin(), str.end(), m_grepLinePat)) {
            std::cout << "File: " << m_srcPath << "\n";
            std::cout << str;
            std::cout << "\n";
        }
    } else {
        VerboseMsg() << "Ignored " << m_srcPath << std::endl;
    }

    return sIgnore;     // ignore end-of-directory
}
