// XDK compatibility layer for the Xenon Forge (clang) build.
//
// The plugin was written against the Xbox 360 XDK (xtl.h, xboxmath.h, xapilib)
// and xkelib. The Xenon Forge build has neither: it has the open-source SDK
// headers of https://github.com/landaire/xenon-forge (src/sdk), no C library
// and no C++ runtime. This header maps the XDK names the plugin uses onto that
// SDK, declares the kernel and XAM imports the SDK does not declare yet (their
// thunks are in imports.S), and declares the small xapi/C runtime subset that
// xdk_compat.cpp implements.
//
// Only included when XENON_FORGE is defined (see stdafx.h). The MSVC/XDK build
// does not use any of this.

#pragma once

#ifndef XENON_FORGE
#error "xdk_compat.h is only for the Xenon Forge build"
#endif

#include <stdarg.h>
#include <stddef.h>

#include <xbox360/xboxkrnl.h>
#include <xbox360/xam.h>

// stdafx.h has `using namespace std;`, which needs the namespace to exist.
namespace std {}

// ---------------------------------------------------------------------------
// Compiler and calling convention
// ---------------------------------------------------------------------------

#define APIENTRY
#define WINAPI
#define NTAPI
#define CONST const
#define IN
#define OUT
#define OPTIONAL

// SAL annotations used by Detour.h.
#define _In_
#define _Out_
#define _Inout_

static inline void __lwsync(void) { __asm__ volatile("lwsync" ::: "memory"); }

// ---------------------------------------------------------------------------
// Win32 / XDK base types
// ---------------------------------------------------------------------------

typedef int INT32;
typedef unsigned int UINT32;
typedef short INT16;
typedef char *LPSTR;
typedef const char *LPCSTR;
typedef const wchar_t *LPCWSTR;
typedef void *LPVOID;
typedef DWORD *LPDWORD;
typedef PLDR_DATA_TABLE_ENTRY HMODULE;
typedef int (*FARPROC)(void);
typedef DWORD (*LPTHREAD_START_ROUTINE)(LPVOID lpThreadParameter);
typedef RTL_CRITICAL_SECTION CRITICAL_SECTION;
typedef HANDLE WSAEVENT;
typedef DWORD HXAMAPP;
typedef DWORD XCONTENTDEVICEID;
typedef XNCALLER XNCALLER_TYPE;

#define MAX_PATH 260
#define INFINITE 0xFFFFFFFF
#define INVALID_HANDLE_VALUE ((HANDLE)(LONG_PTR)-1)

#define S_OK ((HRESULT)0)
#define S_FALSE ((HRESULT)1)
#define FAILED(hr) (((HRESULT)(hr)) < 0)

#define ERROR_SUCCESS 0
#define ERROR_NO_MORE_FILES 18
#define ERROR_INSUFFICIENT_BUFFER 122
#define ERROR_IO_PENDING 997
#define ERROR_CANCELLED 1223

#define CREATE_SUSPENDED 0x00000004
#define THREAD_PRIORITY_ABOVE_NORMAL 1

#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3

#define DLL_THREAD_ATTACH 2
#define DLL_THREAD_DETACH 3

// ---------------------------------------------------------------------------
// xkelib names
// ---------------------------------------------------------------------------

#define OBJ_SYS_STRING "\\System??\\%s"
#define OBJ_USR_STRING "\\??\\%s"
#define MODULE_KERNEL "xboxkrnl.exe"
#define MODULE_XAM "xam.xex"
#define PROC_SYSTEM PROCESS_TYPE_SYSTEM

// The XDK declares XexExecutableModuleHandle as the import slot itself, so the
// plugin dereferences it once (`*XexExecutableModuleHandle`). The SDK's macro
// already dereferences the slot; point the name back at the slot.
#undef XexExecutableModuleHandle
#define XexExecutableModuleHandle __imp_XexExecutableModuleHandle

#define XEX_HEADER_EXECUTION_ID XEX_HEADER_EXECUTION_INFO
#define XEX_HEADER_SECTION_TABLE XEX_HEADER_RESOURCE_INFO

// Layouts from xkelib (kernel/keXexInfo.h).
typedef struct _XEX_EXECUTION_ID {
    DWORD MediaID;
    DWORD Version;
    DWORD BaseVersion;
    DWORD TitleID;
    BYTE Platform;
    BYTE ExecutableType;
    BYTE DiscNum;
    BYTE DiscsInSet;
    DWORD SaveGameID;
} XEX_EXECUTION_ID, *PXEX_EXECUTION_ID;
static_assert(sizeof(XEX_EXECUTION_ID) == 0x18, "XEX_EXECUTION_ID");

typedef struct _XEX_SECTION_HEADER {
    char SectionName[0x8];
    DWORD VirtualAddress;
    DWORD VirtualSize;
} XEX_SECTION_HEADER, *PXEX_SECTION_HEADER;
static_assert(sizeof(XEX_SECTION_HEADER) == 0x10, "XEX_SECTION_HEADER");

typedef struct _XEX_SECTION_INFO {
    DWORD Size;
    XEX_SECTION_HEADER Section[1];
} XEX_SECTION_INFO, *PXEX_SECTION_INFO;

typedef struct _HV_IMAGE_IMPORT_TABLE {
    BYTE NextImportDigest[0x14];
    DWORD ModuleNumber;
    DWORD Version[2];
    BYTE Unused;
    BYTE ModuleIndex;
    WORD ImportCount;
} HV_IMAGE_IMPORT_TABLE, *PHV_IMAGE_IMPORT_TABLE;
static_assert(sizeof(HV_IMAGE_IMPORT_TABLE) == 0x24, "HV_IMAGE_IMPORT_TABLE");

typedef struct _XEX_IMPORT_TABLE_ORG {
    DWORD TableSize;
    HV_IMAGE_IMPORT_TABLE ImportTable;
} XEX_IMPORT_TABLE_ORG, *PXEX_IMPORT_TABLE_ORG;
static_assert(sizeof(XEX_IMPORT_TABLE_ORG) == 0x28, "XEX_IMPORT_TABLE_ORG");

typedef struct _XEX_IMPORT_DESCRIPTOR {
    DWORD Size;
    DWORD NameTableSize;
    DWORD ModuleCount;
} XEX_IMPORT_DESCRIPTOR, *PXEX_IMPORT_DESCRIPTOR;
static_assert(sizeof(XEX_IMPORT_DESCRIPTOR) == 0xC, "XEX_IMPORT_DESCRIPTOR");

// ---------------------------------------------------------------------------
// XDK (xbox.h / xnet.h) structures the plugin passes through
// ---------------------------------------------------------------------------

#define XTITLE_SERVER_MAX_SERVER_INFO_LEN 200

typedef struct _XTITLE_SERVER_INFO {
    IN_ADDR inaServer;
    DWORD dwFlags;
    CHAR szServerInfo[XTITLE_SERVER_MAX_SERVER_INFO_LEN];
} XTITLE_SERVER_INFO, *PXTITLE_SERVER_INFO;
static_assert(sizeof(XTITLE_SERVER_INFO) == 208, "XTITLE_SERVER_INFO");

typedef struct _XNDNS {
    INT iStatus;
    UINT cina;
    IN_ADDR aina[8];
} XNDNS;

typedef struct _XUSER_STATS_READ_RESULTS {
    DWORD dwNumViews;
    PVOID pViews;
} XUSER_STATS_READ_RESULTS, *PXUSER_STATS_READ_RESULTS;

// Only passed through to XAM by the profile hooks.
typedef struct _XUSER_READ_PROFILE_SETTING_RESULT XUSER_READ_PROFILE_SETTING_RESULT,
    *PXUSER_READ_PROFILE_SETTING_RESULT;
typedef struct _XUSER_PROFILE_SETTING XUSER_PROFILE_SETTING, *PXUSER_PROFILE_SETTING;

#define XNOTIFYUI_TYPE_PREFERRED_REVIEW 14
#define XNOTIFYUI_PRIORITY_HIGH 2

// ---------------------------------------------------------------------------
// Imports the SDK does not declare (thunks in imports.S)
// ---------------------------------------------------------------------------

extern "C" {
VOID RtlInitAnsiString(PANSI_STRING DestinationString, PCSZ SourceString);
NTSTATUS NtResumeThread(HANDLE ThreadHandle, PULONG SuspendCount);
BOOL XexCheckExecutablePrivilege(DWORD Privilege);
NTSTATUS XexLoadExecutable(PCHAR Name, PHANDLE Handle, DWORD TypeFlags, DWORD Version);

VOID XNotifyQueueUI(DWORD Type, DWORD UserIndex, DWORD Priority, PWCHAR String, PVOID Param);
DWORD XGetOverlappedResult(PXOVERLAPPED Overlapped, LPDWORD Result, BOOL Wait);
DWORD XamContentCreateEnumerator(DWORD UserIndex, DWORD DeviceId, DWORD ContentType,
    DWORD ContentFlags, DWORD ItemCount, PDWORD BufferSize, PHANDLE EnumHandle);
DWORD XamUserWriteProfileSettings(DWORD TitleId, DWORD UserIndex, DWORD SettingCount,
    const PXUSER_PROFILE_SETTING Settings, PXOVERLAPPED Overlapped);
INT NetDll_XNetDnsLookup(XNCALLER Caller, const char *Name, WSAEVENT Event, XNDNS **Dns);
INT NetDll_XNetDnsRelease(XNCALLER Caller, XNDNS *Dns);
INT NetDll_XNetServerToInAddr(XNCALLER Caller, IN_ADDR Server, DWORD ServiceId, IN_ADDR *Address);
INT NetDll_XNetUnregisterInAddr(XNCALLER Caller, IN_ADDR Address);
}

// The SDK declares the result buffer as PBYTE; the plugin's hook forwards the
// XDK-typed pointer it receives.
static inline DWORD XamUserReadProfileSettings(DWORD TitleId, DWORD UserIndex, DWORD XuidCount,
    const PXUID Xuids, DWORD SettingIdCount, const PDWORD SettingIds, PDWORD BufferSize,
    PXUSER_READ_PROFILE_SETTING_RESULT Results, PXOVERLAPPED Overlapped)
{
    return ::XamUserReadProfileSettings(TitleId, UserIndex, XuidCount, Xuids, SettingIdCount,
        SettingIds, BufferSize, (PBYTE)Results, Overlapped);
}

// xkelib returns the module as a HANDLE.
static inline NTSTATUS XexLoadImage(PCSZ ImageName, DWORD LoadFlags, DWORD MinimumVersion, PHANDLE ModuleHandle)
{
    return ::XexLoadImage(ImageName, LoadFlags, MinimumVersion, (PLDR_DATA_TABLE_ENTRY *)ModuleHandle);
}

// xkelib declares the SMC message buffers as raw bytes.
static inline VOID HalSendSMCMessage(unsigned char *Request, unsigned char *Reply)
{
    ::HalSendSMCMessage((PSMC_MESSAGE)Request, (PSMC_MESSAGE)Reply);
}

// ---------------------------------------------------------------------------
// xapi / xnet subset (xdk_compat.cpp)
// ---------------------------------------------------------------------------

HMODULE GetModuleHandle(LPCSTR ModuleName);
FARPROC GetProcAddress(HMODULE Module, LPCSTR Ordinal);

HANDLE CreateFile(LPCSTR FileName, DWORD DesiredAccess, DWORD ShareMode, PVOID SecurityAttributes,
    DWORD CreationDisposition, DWORD FlagsAndAttributes, HANDLE TemplateFile);
BOOL WriteFile(HANDLE File, const VOID *Buffer, DWORD Length, LPDWORD Written, PVOID Overlapped);
BOOL ReadFile(HANDLE File, VOID *Buffer, DWORD Length, LPDWORD Read, PVOID Overlapped);
BOOL CloseHandle(HANDLE Handle);

HANDLE CreateEvent(PVOID SecurityAttributes, BOOL ManualReset, BOOL InitialState, LPCSTR Name);
BOOL SetEvent(HANDLE Event);
BOOL ResetEvent(HANDLE Event);
DWORD WaitForSingleObject(HANDLE Handle, DWORD Milliseconds);
WSAEVENT WSACreateEvent(void);
BOOL WSACloseEvent(WSAEVENT Event);

VOID InitializeCriticalSection(CRITICAL_SECTION *CriticalSection);
VOID EnterCriticalSection(CRITICAL_SECTION *CriticalSection);
VOID LeaveCriticalSection(CRITICAL_SECTION *CriticalSection);

HANDLE GetCurrentThread(void);
DWORD ResumeThread(HANDLE Thread);
BOOL SetThreadPriority(HANDLE Thread, int Priority);
DWORD XSetThreadProcessor(HANDLE Thread, DWORD HardwareThread);

// The XDK's thread entry wrapper; Xenon Forge has none, xdk_compat.cpp has one.
VOID XapiThreadStartup(PKSTART_ROUTINE StartRoutine, PVOID StartContext);

// The plugin passes the system routine as PVOID and the start routine as an
// LPTHREAD_START_ROUTINE, as the XDK's declaration takes them.
static inline NTSTATUS ExCreateThread(PHANDLE ThreadHandle, SIZE_T StackSize, PDWORD ThreadId,
    PVOID SystemRoutine, LPTHREAD_START_ROUTINE StartRoutine, PVOID StartContext, DWORD CreationFlags)
{
    return ::ExCreateThread(ThreadHandle, StackSize, ThreadId, (PKSYSTEM_ROUTINE)SystemRoutine,
        (PKSTART_ROUTINE)StartRoutine, StartContext, CreationFlags);
}

INT XNetDnsLookup(const char *Name, WSAEVENT Event, XNDNS **Dns);
INT XNetDnsRelease(XNDNS *Dns);

DWORD XContentCreateEnumerator(DWORD UserIndex, XCONTENTDEVICEID DeviceId, DWORD ContentType,
    DWORD ContentFlags, DWORD ItemCount, PDWORD BufferSize, PHANDLE EnumHandle);

// ---------------------------------------------------------------------------
// C runtime subset (xdk_compat.cpp)
// ---------------------------------------------------------------------------

extern "C" {
void *memcpy(void *Destination, const void *Source, size_t Count);
void *memmove(void *Destination, const void *Source, size_t Count);
void *memset(void *Destination, int Value, size_t Count);
int memcmp(const void *Left, const void *Right, size_t Count);
size_t strlen(const char *String);
size_t strnlen(const char *String, size_t MaxCount);
char *strcpy(char *Destination, const char *Source);
char *strncpy(char *Destination, const char *Source, size_t Count);
int strcmp(const char *Left, const char *Right);

void *malloc(size_t Size);
void free(void *Pointer);

int vsnprintf(char *Buffer, size_t Count, const char *Format, va_list Arguments);
int snprintf(char *Buffer, size_t Count, const char *Format, ...);
}

// MSVC's sprintf_s(buffer, size, format, ...).
#define sprintf_s snprintf

// stdio to the debug output (DbgPrint), as stdout goes on the console.
typedef struct _SUNRISE_FILE FILE;
#define stdout ((FILE *)1)
int vfprintf(FILE *Stream, const char *Format, va_list Arguments);
int fprintf(FILE *Stream, const char *Format, ...);
size_t fwrite(const void *Buffer, size_t Size, size_t Count, FILE *Stream);
int fputc(int Character, FILE *Stream);

// The loader calls the C runtime's DllMain (xdk_compat.cpp), which runs the C++
// static constructors and destructors around the plugin's own entry point.
#define DllMain SunriseDllMain
