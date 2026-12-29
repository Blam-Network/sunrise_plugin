// The automatic updater on the console: the update_platform.h functions over
// the kernel and XAM, the background thread that checks GitHub after boot,
// the replacement of the plugin's own XEX file, and the reboot into it.
//
// Only release-branch builds compile this (SUNRISE_AUTO_UPDATE, set by
// Sunrise2/BUCK from -c sunrise.auto_update=true).
//
// The running plugin cannot unload itself and load the new build: its hooks
// are jumps written into the import thunks of xam.xex and of every module
// that loads, other threads may be inside them, and the new build needs the
// same base address. So the update replaces Sunrise3.xex on disk and the
// console reboots into it, at once unless a game is running, in which case
// when the player leaves the game.

#include "../stdafx.h"
#include "../Sunrise3.h"
#include "../Utilities.h"

#include "update.h"
#include "update_platform.h"

#if !defined(SUNRISE_BUILD_SEQ) || !defined(SUNRISE_BUILD_TIME)
#error "SUNRISE_AUTO_UPDATE needs SUNRISE_BUILD_SEQ and SUNRISE_BUILD_TIME"
#endif

extern const char *SunriseVers;

namespace {

// Network calls on behalf of a system application, not the running title.
const XNCALLER Caller = XNCALLER_SYSAPP;

const INT WsaInProgress = 10036; // WSAEINPROGRESS
const DWORD SocketTimeoutMs = 30000;

// Days from January 1st of year 0 to 1970-01-01, as BearSSL counts them.
const unsigned long UnixEpochDays = 719528;
// Seconds from 1601-01-01 (KeQuerySystemTime's origin) to 1970-01-01.
const LONGLONG FileTimeToUnix = 11644473600LL;

void SleepMs(DWORD Milliseconds)
{
    LARGE_INTEGER Interval;
    Interval.QuadPart = -(LONGLONG)Milliseconds * 10000;
    KeDelayExecutionThread(KernelMode, FALSE, &Interval);
}

} // namespace

// ---------------------------------------------------------------------------
// update_platform.h
// ---------------------------------------------------------------------------

extern "C" long UpdConnect(const char *Host, unsigned short Port)
{
    WSAEVENT Event = CreateEvent(NULL, FALSE, FALSE, NULL);
    XNDNS *Dns = NULL;
    if (NetDll_XNetDnsLookup(Caller, Host, Event, &Dns) != 0 || !Dns) {
        UpdLog("DNS lookup of %s could not start", Host);
        if (Event)
            CloseHandle(Event);
        return -1;
    }
    for (int Waited = 0; Dns->iStatus == WsaInProgress && Waited < 150; Waited++)
        WaitForSingleObject(Event, 100);
    IN_ADDR Address = Dns->aina[0];
    bool Resolved = Dns->iStatus == 0 && Dns->cina > 0;
    INT Status = Dns->iStatus;
    NetDll_XNetDnsRelease(Caller, Dns);
    if (Event)
        CloseHandle(Event);
    if (!Resolved) {
        UpdLog("DNS lookup of %s failed (%d)", Host, Status);
        return -1;
    }

    SOCKET Socket = NetDll_socket(Caller, AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (Socket == INVALID_SOCKET) {
        UpdLog("socket failed (%d)", NetDll_WSAGetLastError(Caller));
        return -1;
    }
    // A plain TCP socket to the internet, not an XNet secure one.
    BOOL Insecure = TRUE;
    NetDll_setsockopt(Caller, Socket, SOL_SOCKET, SO_INSECURE, (PCSTR)&Insecure, sizeof(Insecure));
    DWORD Timeout = SocketTimeoutMs;
    NetDll_setsockopt(Caller, Socket, SOL_SOCKET, SO_RCVTIMEO, (PCSTR)&Timeout, sizeof(Timeout));
    NetDll_setsockopt(Caller, Socket, SOL_SOCKET, SO_SNDTIMEO, (PCSTR)&Timeout, sizeof(Timeout));

    SOCKADDR_IN Remote;
    memset(&Remote, 0, sizeof(Remote));
    Remote.sin_family = AF_INET;
    Remote.sin_port = Port; // The console is big-endian: network order already.
    Remote.sin_addr = Address;
    if (NetDll_connect(Caller, Socket, (const struct sockaddr *)&Remote, sizeof(Remote)) != 0) {
        UpdLog("connect to %s failed (%d)", Host, NetDll_WSAGetLastError(Caller));
        NetDll_closesocket(Caller, Socket);
        return -1;
    }
    return (long)Socket;
}

extern "C" int UpdSend(long Socket, const unsigned char *Data, size_t Length)
{
    INT Count = NetDll_send(Caller, (SOCKET)Socket, (PCSTR)Data, (INT)Length, 0);
    return Count == SOCKET_ERROR ? -1 : Count;
}

extern "C" int UpdRecv(long Socket, unsigned char *Data, size_t Length)
{
    INT Count = NetDll_recv(Caller, (SOCKET)Socket, (PCHAR)Data, (INT)Length, 0);
    return Count == SOCKET_ERROR ? -1 : Count;
}

extern "C" void UpdClose(long Socket)
{
    if (Socket >= 0)
        NetDll_closesocket(Caller, (SOCKET)Socket);
}

extern "C" void UpdRandom(unsigned char *Data, size_t Length)
{
    XeCryptRandom(Data, (ULONG)Length);
}

extern "C" void UpdNow(unsigned long *Days, unsigned long *Seconds)
{
    LARGE_INTEGER Now;
    KeQuerySystemTime(&Now);
    LONGLONG Unix = Now.QuadPart / 10000000 - FileTimeToUnix;
    // A console whose clock was never set reads 2005 or so. Never check
    // certificates against a time before this build was made.
    if (Unix < (LONGLONG)SUNRISE_BUILD_TIME)
        Unix = (LONGLONG)SUNRISE_BUILD_TIME;
    *Days = (unsigned long)(UnixEpochDays + Unix / 86400);
    *Seconds = (unsigned long)(Unix % 86400);
}

extern "C" void *UpdAlloc(size_t Size)
{
    return malloc(Size);
}

extern "C" void UpdFree(void *Pointer)
{
    free(Pointer);
}

extern "C" void UpdLog(const char *Format, ...)
{
    char Line[512];
    va_list Arguments;
    va_start(Arguments, Format);
    vsnprintf(Line, sizeof(Line), Format, Arguments);
    va_end(Arguments);
    Sunrise_Print("[Sunrise3] Update: %s\n", Line);
}

// ---------------------------------------------------------------------------
// Installing
// ---------------------------------------------------------------------------

namespace {

// The object path of the running XEX, such as
// \Device\Harddisk0\Partition1\Plugins\Sunrise3.xex.
bool GetModulePath(char *Path, size_t Size)
{
    PLDR_DATA_TABLE_ENTRY Module = NULL;
    XexPcToFileHeader((PVOID)BASE_ADDR, &Module);
    if (!Module || !Module->FullDllName.Buffer)
        return false;
    size_t Length = Module->FullDllName.Length / sizeof(WCHAR);
    if (!Length || Length >= Size)
        return false;
    for (size_t Index = 0; Index < Length; Index++) {
        WCHAR Character = Module->FullDllName.Buffer[Index];
        if (Character == 0 || Character >= 0x80)
            return false;
        Path[Index] = (char)Character;
    }
    Path[Length] = 0;
    return true;
}

NTSTATUS Open(const char *Path, ACCESS_MASK Access, ULONG Share, CREATE_DISPOSITION Disposition, HANDLE *Handle)
{
    ANSI_STRING Name;
    RtlInitAnsiString(&Name, Path);
    OBJECT_ATTRIBUTES Attributes = {NULL, &Name, OBJ_CASE_INSENSITIVE};
    IO_STATUS_BLOCK Status;
    return NtCreateFile(Handle, Access | SYNCHRONIZE, &Attributes, &Status, NULL, FILE_ATTRIBUTE_NORMAL, Share,
        Disposition, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE);
}

const ULONG ShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

// Writes Data as the whole file, and flushes it to the drive.
bool WriteWholeFile(const char *Path, const unsigned char *Data, size_t Length)
{
    HANDLE File;
    NTSTATUS Status = Open(Path, GENERIC_WRITE, ShareAll, FILE_OVERWRITE_IF, &File);
    if (!NT_SUCCESS(Status)) {
        UpdLog("Could not create %s (%08X)", Path, (unsigned)Status);
        return false;
    }
    size_t Written = 0;
    while (Written < Length) {
        DWORD Chunk = Length - Written > 0x10000 ? 0x10000 : (DWORD)(Length - Written);
        DWORD Count = 0;
        if (!WriteFile(File, Data + Written, Chunk, &Count, NULL) || Count == 0)
            break;
        Written += Count;
    }
    IO_STATUS_BLOCK Io;
    bool Flushed = NT_SUCCESS(NtFlushBuffersFile(File, &Io));
    NtClose(File);
    if (Written != Length || !Flushed) {
        UpdLog("Could not write %s", Path);
        return false;
    }
    return true;
}

// Reads a whole file of at most MaxLength bytes into memory from UpdAlloc.
bool ReadWholeFile(const char *Path, size_t MaxLength, unsigned char **Data, size_t *Length)
{
    HANDLE File;
    NTSTATUS Status = Open(Path, GENERIC_READ, ShareAll, FILE_OPEN, &File);
    if (!NT_SUCCESS(Status)) {
        UpdLog("Could not open %s (%08X)", Path, (unsigned)Status);
        return false;
    }
    unsigned char *Buffer = (unsigned char *)UpdAlloc(MaxLength);
    size_t Read = 0;
    bool Ok = Buffer != NULL;
    while (Ok && Read < MaxLength) {
        DWORD Chunk = MaxLength - Read > 0x10000 ? 0x10000 : (DWORD)(MaxLength - Read);
        DWORD Count = 0;
        if (!ReadFile(File, Buffer + Read, Chunk, &Count, NULL))
            Ok = false;
        else if (Count == 0)
            break;
        Read += Count;
    }
    NtClose(File);
    if (!Ok || Read == MaxLength) {
        UpdLog("Could not read %s", Path);
        UpdFree(Buffer);
        return false;
    }
    *Data = Buffer;
    *Length = Read;
    return true;
}

NTSTATUS Rename(const char *From, const char *To)
{
    HANDLE File;
    NTSTATUS Status = Open(From, DELETE, ShareAll, FILE_OPEN, &File);
    if (!NT_SUCCESS(Status))
        return Status;
    FILE_RENAME_INFORMATION Information;
    memset(&Information, 0, sizeof(Information));
    Information.ReplaceIfExists = TRUE;
    Information.RootDirectory = NULL;
    RtlInitAnsiString(&Information.FileName, To);
    IO_STATUS_BLOCK Io;
    Status = NtSetInformationFile(File, &Io, &Information, sizeof(Information), FileRenameInformation);
    NtClose(File);
    return Status;
}

void Delete(const char *Path)
{
    ANSI_STRING Name;
    RtlInitAnsiString(&Name, Path);
    OBJECT_ATTRIBUTES Attributes = {NULL, &Name, OBJ_CASE_INSENSITIVE};
    NtDeleteFile(&Attributes);
}

// Replaces the running plugin's file with the update, keeping the running
// build as <path>.old, a way back if the update is bad.
bool Install(const UpdPackage *Package)
{
    char Path[MAX_PATH], New[MAX_PATH + 8], Old[MAX_PATH + 8];
    if (!GetModulePath(Path, sizeof(Path))) {
        UpdLog("Could not find the plugin's own path");
        return false;
    }
    snprintf(New, sizeof(New), "%s.new", Path);
    snprintf(Old, sizeof(Old), "%s.old", Path);

    // First choice: write the update beside the running file and swap the
    // two by renames, so the plugin's file is never half-written.
    if (!WriteWholeFile(New, Package->Data, Package->Length)) {
        Delete(New);
        return false;
    }
    Delete(Old);
    NTSTATUS Status = Rename(Path, Old);
    if (NT_SUCCESS(Status)) {
        Status = Rename(New, Path);
        if (NT_SUCCESS(Status)) {
            UpdLog("Installed %s at %s", Package->Tag, Path);
            return true;
        }
        UpdLog("Could not move %s into place (%08X)", New, (unsigned)Status);
        if (!NT_SUCCESS(Rename(Old, Path)))
            UpdLog("Could not restore %s from %s", Path, Old);
        Delete(New);
        return false;
    }
    Delete(New);

    // The running file could not be renamed: copy it to <path>.old and
    // overwrite it in place.
    UpdLog("Could not move %s aside (%08X); overwriting it in place", Path, (unsigned)Status);
    unsigned char *Running;
    size_t RunningLength;
    if (!ReadWholeFile(Path, 8 * 1024 * 1024, &Running, &RunningLength))
        return false;
    bool Installed = false;
    if (WriteWholeFile(Old, Running, RunningLength)) {
        Installed = WriteWholeFile(Path, Package->Data, Package->Length);
        if (Installed)
            UpdLog("Installed %s at %s", Package->Tag, Path);
        else if (!WriteWholeFile(Path, Running, RunningLength))
            UpdLog("Could not restore %s; the previous build is in %s", Path, Old);
    }
    UpdFree(Running);
    return Installed;
}

// Whether a game is running. The system's own applications, the dashboard
// (FFFE07D1) among them, have title IDs FFFExxxx; anything else counts as a
// game, homebrew dashboards included.
bool IsGameRunning()
{
    DWORD TitleId = XamGetCurrentTitleId();
    return TitleId != 0 && (TitleId >> 16) != 0xFFFE;
}

// Reboots into the installed update: at once if no game is running,
// otherwise as soon as the player leaves the game. Does not return.
void RebootIntoUpdate(const char *Tag)
{
    bool Waiting = false;
    for (;;) {
        if (!IsGameRunning()) {
            XNotify(L"Sunrise has been updated. Restarting your console...");
            SleepMs(5000);
            // The player may have started a game during the notice.
            if (!IsGameRunning()) {
                UpdLog("Rebooting into %s", Tag);
                HalReturnToFirmware(HalRebootQuiesceRoutine);
            }
        } else if (!Waiting) {
            UpdLog("Installed %s; rebooting when the game exits", Tag);
            XNotify(L"Sunrise has been updated. Your console will restart when you leave this game.");
            Waiting = true;
        }
        SleepMs(2000);
    }
}

bool WaitForNetwork()
{
    // Up to 5 minutes after boot for an address and DNS servers.
    for (int Attempt = 0; Attempt < 60; Attempt++) {
        XNADDR Address;
        DWORD Flags = NetDll_XNetGetTitleXnAddr(Caller, &Address);
        if (Flags != XNET_GET_XNADDR_PENDING && !(Flags & XNET_GET_XNADDR_NONE) && (Flags & XNET_GET_XNADDR_DNS))
            return true;
        SleepMs(5000);
    }
    return false;
}

DWORD WINAPI UpdateThread(LPVOID)
{
    UpdLog("Build %s; waiting for the network", SunriseVers);
    // Dashlaunch loads the plugin early in boot; let XAM bring up its own
    // network stack before starting the system application's.
    SleepMs(10000);
    INT XNetStatus = NetDll_XNetStartup(Caller, NULL);
    WSADATA WsaData;
    INT WsaStatus = NetDll_WSAStartup(Caller, 0x0202, &WsaData);
    if (XNetStatus != 0 || WsaStatus != 0)
        UpdLog("XNetStartup returned %d, WSAStartup %d", XNetStatus, WsaStatus);

    bool Online = WaitForNetwork();

    // Sunrise3.ini is read when the first title (the dashboard) loads. If
    // that has not happened yet, read it here.
    for (int Waited = 0; !bIniLoaded && Waited < 30; Waited++)
        SleepMs(1000);
    if (!bIniLoaded && MountPath(MOUNT_POINT, GetMountPath()) == 0)
        Readini();
    if (!bAutoUpdate) {
        UpdLog("Disabled by AutoUpdate in Sunrise3.ini");
        return 0;
    }
    if (!Online) {
        UpdLog("No network; not checking for updates");
        return 0;
    }

    char UserAgent[160];
    snprintf(UserAgent, sizeof(UserAgent), "Sunrise3/%s", SunriseVers);

    UpdPackage Package;
    UpdResult Result = UPD_ERROR;
    for (int Attempt = 0; Attempt < 2; Attempt++) {
        if (Attempt)
            SleepMs(60000);
        Result = UpdFetchNewer(SUNRISE_BUILD_SEQ, UserAgent, &Package);
        if (Result != UPD_ERROR)
            break;
    }
    if (Result != UPD_NEWER)
        return 0;

    char Tag[sizeof(Package.Tag)];
    memcpy(Tag, Package.Tag, sizeof(Tag));
    bool Installed = Install(&Package);
    UpdFreePackage(&Package);
    if (!Installed) {
        // The next boot downloads it again and retries.
        UpdLog("Could not install %s", Tag);
        return 0;
    }
    RebootIntoUpdate(Tag);
    return 0;
}

} // namespace

VOID StartAutoUpdate()
{
    HANDLE Thread;
    DWORD ThreadId;
    // BearSSL's RSA and elliptic-curve code wants more than a default stack.
    if (!NT_SUCCESS(ExCreateThread(&Thread, 64 * 1024, &ThreadId, (PVOID)XapiThreadStartup, UpdateThread, NULL,
            0x2 | CREATE_SUSPENDED))) {
        Sunrise_Dbg("Could not start the update thread");
        return;
    }
    XSetThreadProcessor(Thread, 4);
    ResumeThread(Thread);
    CloseHandle(Thread);
}
