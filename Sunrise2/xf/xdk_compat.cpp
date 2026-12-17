// Runtime pieces the XDK (xapilib, libcmt) provides and Xenon Forge does not:
// a C runtime subset, xapi wrappers over the kernel/XAM imports, the thread
// entry wrapper, and the module entry that runs C++ static constructors.
// See xdk_compat.h.

#include "../stdafx.h"

#undef DllMain

// ---------------------------------------------------------------------------
// Module entry
// ---------------------------------------------------------------------------

typedef void (*CONSTRUCTOR)(void);
extern "C" const CONSTRUCTOR __init_array_start[] __attribute__((weak));
extern "C" const CONSTRUCTOR __init_array_end[] __attribute__((weak));

// Destructors of static objects, run when the module unloads (as the MSVC CRT
// does), most recently registered first.
struct AtExitEntry {
    void (*Function)(void *);
    void *Argument;
};
static AtExitEntry AtExitEntries[64];
static int AtExitCount;

extern "C" void *__dso_handle = &__dso_handle;

extern "C" int __cxa_atexit(void (*Function)(void *), void *Argument, void *)
{
    if (AtExitCount == (int)(sizeof(AtExitEntries) / sizeof(AtExitEntries[0])))
        return -1;
    AtExitEntries[AtExitCount].Function = Function;
    AtExitEntries[AtExitCount].Argument = Argument;
    AtExitCount++;
    return 0;
}

static void CallAtExit(void *Function)
{
    ((void (*)(void))Function)();
}

extern "C" int atexit(void (*Function)(void))
{
    return __cxa_atexit(CallAtExit, (void *)Function, &__dso_handle);
}

static void RunConstructors(void)
{
    for (const CONSTRUCTOR *Constructor = __init_array_start; Constructor < __init_array_end;
         Constructor++) {
        (*Constructor)();
    }
}

static void RunDestructors(void)
{
    while (AtExitCount > 0) {
        AtExitCount--;
        AtExitEntries[AtExitCount].Function(AtExitEntries[AtExitCount].Argument);
    }
}

BOOL SunriseDllMain(HANDLE Module, DWORD Reason, LPVOID Reserved);

extern "C" BOOL DllMain(HANDLE Module, DWORD Reason, PVOID Reserved)
{
    if (Reason == DLL_PROCESS_ATTACH) {
        RunConstructors();
        BOOL Result = SunriseDllMain(Module, Reason, Reserved);
        if (!Result)
            RunDestructors();
        return Result;
    }

    BOOL Result = SunriseDllMain(Module, Reason, Reserved);
    if (Reason == DLL_PROCESS_DETACH)
        RunDestructors();
    return Result;
}

// ---------------------------------------------------------------------------
// C runtime
// ---------------------------------------------------------------------------

extern "C" {

void *memcpy(void *Destination, const void *Source, size_t Count)
{
    unsigned char *To = (unsigned char *)Destination;
    const unsigned char *From = (const unsigned char *)Source;
    while (Count--)
        *To++ = *From++;
    return Destination;
}

void *memmove(void *Destination, const void *Source, size_t Count)
{
    unsigned char *To = (unsigned char *)Destination;
    const unsigned char *From = (const unsigned char *)Source;
    if (To < From) {
        while (Count--)
            *To++ = *From++;
    } else {
        while (Count--)
            To[Count] = From[Count];
    }
    return Destination;
}

void *memset(void *Destination, int Value, size_t Count)
{
    unsigned char *To = (unsigned char *)Destination;
    while (Count--)
        *To++ = (unsigned char)Value;
    return Destination;
}

int memcmp(const void *Left, const void *Right, size_t Count)
{
    const unsigned char *A = (const unsigned char *)Left;
    const unsigned char *B = (const unsigned char *)Right;
    for (; Count; Count--, A++, B++) {
        if (*A != *B)
            return *A < *B ? -1 : 1;
    }
    return 0;
}

size_t strlen(const char *String)
{
    size_t Length = 0;
    while (String[Length])
        Length++;
    return Length;
}

size_t strnlen(const char *String, size_t MaxCount)
{
    size_t Length = 0;
    while (Length < MaxCount && String[Length])
        Length++;
    return Length;
}

char *strcpy(char *Destination, const char *Source)
{
    char *To = Destination;
    while ((*To++ = *Source++) != 0) {
    }
    return Destination;
}

char *strncpy(char *Destination, const char *Source, size_t Count)
{
    size_t Index = 0;
    for (; Index < Count && Source[Index]; Index++)
        Destination[Index] = Source[Index];
    for (; Index < Count; Index++)
        Destination[Index] = 0;
    return Destination;
}

int strcmp(const char *Left, const char *Right)
{
    while (*Left && *Left == *Right) {
        Left++;
        Right++;
    }
    return (unsigned char)*Left - (unsigned char)*Right;
}

#define SUNRISE_POOL_TAG 0x53523320 /* 'SR3 ' */

void *malloc(size_t Size)
{
    return ExAllocatePoolWithTag(Size ? Size : 1, SUNRISE_POOL_TAG);
}

void free(void *Pointer)
{
    if (Pointer)
        ExFreePool(Pointer);
}

// A small vsnprintf: flags '-' and '0', a width, a precision (also '*'), the
// length modifiers h, l, ll and z, and the conversions d i u x X p s c %.
// Enough for the plugin's log lines; the kernel's _vsnprintf is not used so
// that no va_list crosses into console code.

struct FormatOutput {
    char *Buffer;
    size_t Count;
    size_t Length;
};

static void PutChar(FormatOutput *Out, char Character)
{
    if (Out->Count && Out->Length < Out->Count - 1)
        Out->Buffer[Out->Length] = Character;
    Out->Length++;
}

static void PutPadded(FormatOutput *Out, const char *Text, size_t Length, int Width, bool Left,
    char Pad)
{
    int Padding = Width > (int)Length ? Width - (int)Length : 0;
    if (!Left) {
        // Zero padding goes after a sign.
        if (Pad == '0' && Length && (Text[0] == '-')) {
            PutChar(Out, '-');
            Text++;
            Length--;
        }
        while (Padding-- > 0)
            PutChar(Out, Pad);
    }
    for (size_t Index = 0; Index < Length; Index++)
        PutChar(Out, Text[Index]);
    if (Left) {
        while (Padding-- > 0)
            PutChar(Out, ' ');
    }
}

int vsnprintf(char *Buffer, size_t Count, const char *Format, va_list Arguments)
{
    FormatOutput Out = {Buffer, Count, 0};

    while (*Format) {
        if (*Format != '%') {
            PutChar(&Out, *Format++);
            continue;
        }
        Format++;

        bool Left = false;
        char Pad = ' ';
        for (;; Format++) {
            if (*Format == '-')
                Left = true;
            else if (*Format == '0')
                Pad = '0';
            else
                break;
        }

        int Width = 0;
        if (*Format == '*') {
            Width = va_arg(Arguments, int);
            Format++;
        } else {
            while (*Format >= '0' && *Format <= '9')
                Width = Width * 10 + (*Format++ - '0');
        }

        int Precision = -1;
        if (*Format == '.') {
            Format++;
            Precision = 0;
            if (*Format == '*') {
                Precision = va_arg(Arguments, int);
                Format++;
            } else {
                while (*Format >= '0' && *Format <= '9')
                    Precision = Precision * 10 + (*Format++ - '0');
            }
        }

        int LongCount = 0;
        for (;; Format++) {
            if (*Format == 'l')
                LongCount++;
            else if (*Format == 'h' || *Format == 'z')
                continue;
            else
                break;
        }

        char Digits[24];
        char Conversion = *Format ? *Format++ : 0;
        switch (Conversion) {
        case 'd':
        case 'i': {
            long long Value = LongCount >= 2 ? va_arg(Arguments, long long)
                                             : (long long)va_arg(Arguments, int);
            unsigned long long Magnitude =
                Value < 0 ? 0ULL - (unsigned long long)Value : (unsigned long long)Value;
            int Position = sizeof(Digits);
            do {
                Digits[--Position] = (char)('0' + Magnitude % 10);
                Magnitude /= 10;
            } while (Magnitude);
            if (Value < 0)
                Digits[--Position] = '-';
            PutPadded(&Out, Digits + Position, sizeof(Digits) - Position, Width, Left, Pad);
            break;
        }
        case 'u':
        case 'x':
        case 'X':
        case 'p': {
            unsigned long long Value;
            if (Conversion == 'p') {
                Value = (unsigned long)va_arg(Arguments, void *);
                if (!Width) {
                    Width = 8;
                    Pad = '0';
                }
            } else {
                Value = LongCount >= 2 ? va_arg(Arguments, unsigned long long)
                                       : (unsigned long long)va_arg(Arguments, unsigned int);
            }
            unsigned Base = Conversion == 'u' ? 10 : 16;
            const char *Alphabet = Conversion == 'x' ? "0123456789abcdef" : "0123456789ABCDEF";
            int Position = sizeof(Digits);
            do {
                Digits[--Position] = Alphabet[Value % Base];
                Value /= Base;
            } while (Value);
            PutPadded(&Out, Digits + Position, sizeof(Digits) - Position, Width, Left, Pad);
            break;
        }
        case 's': {
            const char *Text = va_arg(Arguments, const char *);
            if (!Text)
                Text = "(null)";
            size_t Length = Precision >= 0 ? strnlen(Text, (size_t)Precision) : strlen(Text);
            PutPadded(&Out, Text, Length, Width, Left, ' ');
            break;
        }
        case 'c': {
            char Character = (char)va_arg(Arguments, int);
            PutPadded(&Out, &Character, 1, Width, Left, ' ');
            break;
        }
        case '%':
            PutChar(&Out, '%');
            break;
        case 0:
            break;
        default:
            PutChar(&Out, '%');
            PutChar(&Out, Conversion);
            break;
        }
    }

    if (Count)
        Buffer[Out.Length < Count ? Out.Length : Count - 1] = 0;
    return (int)Out.Length;
}

int snprintf(char *Buffer, size_t Count, const char *Format, ...)
{
    va_list Arguments;
    va_start(Arguments, Format);
    int Result = vsnprintf(Buffer, Count, Format, Arguments);
    va_end(Arguments);
    return Result;
}

} // extern "C"

int vfprintf(FILE *, const char *Format, va_list Arguments)
{
    char Line[1024];
    int Result = vsnprintf(Line, sizeof(Line), Format, Arguments);
    DbgPrint("%s", Line);
    return Result;
}

int fprintf(FILE *Stream, const char *Format, ...)
{
    va_list Arguments;
    va_start(Arguments, Format);
    int Result = vfprintf(Stream, Format, Arguments);
    va_end(Arguments);
    return Result;
}

size_t fwrite(const void *Buffer, size_t Size, size_t Count, FILE *)
{
    const char *Text = (const char *)Buffer;
    size_t Total = Size * Count;
    char Chunk[257];
    for (size_t Offset = 0; Offset < Total;) {
        size_t Length = Total - Offset < sizeof(Chunk) - 1 ? Total - Offset : sizeof(Chunk) - 1;
        memcpy(Chunk, Text + Offset, Length);
        Chunk[Length] = 0;
        DbgPrint("%s", Chunk);
        Offset += Length;
    }
    return Count;
}

int fputc(int Character, FILE *)
{
    char Text[2] = {(char)Character, 0};
    DbgPrint("%s", Text);
    return Character;
}

// ---------------------------------------------------------------------------
// Modules
// ---------------------------------------------------------------------------

HMODULE GetModuleHandle(LPCSTR ModuleName)
{
    PLDR_DATA_TABLE_ENTRY Module = NULL;
    if (!NT_SUCCESS(XexGetModuleHandle(ModuleName, &Module)))
        return NULL;
    return Module;
}

FARPROC GetProcAddress(HMODULE Module, LPCSTR Ordinal)
{
    PVOID Address = NULL;
    if (!NT_SUCCESS(XexGetProcedureAddress(Module, (ULONG)Ordinal, &Address)))
        return NULL;
    return (FARPROC)Address;
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------

static HANDLE OpenFile(LPCSTR FileName, ACCESS_MASK Access, ULONG Share, CREATE_DISPOSITION Disposition)
{
    // xapi resolves "SR3:\x" through the DOS devices directory, "\??\SR3:\x".
    char Path[MAX_PATH + 8];
    snprintf(Path, sizeof(Path), "\\??\\%s", FileName);

    ANSI_STRING Name;
    RtlInitAnsiString(&Name, Path);
    OBJECT_ATTRIBUTES Attributes = {NULL, &Name, OBJ_CASE_INSENSITIVE};
    IO_STATUS_BLOCK Status;
    HANDLE Handle;
    NTSTATUS Result = NtCreateFile(&Handle, Access | SYNCHRONIZE | 0x80 /* FILE_READ_ATTRIBUTES */,
        &Attributes, &Status, NULL, FILE_ATTRIBUTE_NORMAL, Share, Disposition,
        FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE);
    return NT_SUCCESS(Result) ? Handle : INVALID_HANDLE_VALUE;
}

HANDLE CreateFile(LPCSTR FileName, DWORD DesiredAccess, DWORD ShareMode, PVOID, DWORD CreationDisposition,
    DWORD, HANDLE)
{
    CREATE_DISPOSITION Disposition = CreationDisposition == CREATE_ALWAYS ? FILE_OVERWRITE_IF : FILE_OPEN;
    return OpenFile(FileName, DesiredAccess, ShareMode, Disposition);
}

BOOL WriteFile(HANDLE File, const VOID *Buffer, DWORD Length, LPDWORD Written, PVOID)
{
    IO_STATUS_BLOCK Status;
    NTSTATUS Result = NtWriteFile(File, NULL, NULL, NULL, &Status, (PVOID)Buffer, Length, NULL);
    if (Written)
        *Written = NT_SUCCESS(Result) ? (DWORD)Status.Information : 0;
    return NT_SUCCESS(Result);
}

BOOL ReadFile(HANDLE File, VOID *Buffer, DWORD Length, LPDWORD Read, PVOID)
{
    IO_STATUS_BLOCK Status;
    NTSTATUS Result = NtReadFile(File, NULL, NULL, NULL, &Status, Buffer, Length, NULL);
    if (Read)
        *Read = NT_SUCCESS(Result) ? (DWORD)Status.Information : 0;
    return NT_SUCCESS(Result);
}

BOOL CloseHandle(HANDLE Handle)
{
    return NT_SUCCESS(NtClose(Handle));
}

// ---------------------------------------------------------------------------
// Synchronization
// ---------------------------------------------------------------------------

HANDLE CreateEvent(PVOID, BOOL ManualReset, BOOL InitialState, LPCSTR)
{
    HANDLE Event;
    NTSTATUS Result = NtCreateEvent(&Event, NULL, ManualReset ? NotificationEvent : SynchronizationEvent,
        (BOOLEAN)(InitialState ? TRUE : FALSE));
    return NT_SUCCESS(Result) ? Event : NULL;
}

BOOL SetEvent(HANDLE Event)
{
    return NT_SUCCESS(NtSetEvent(Event, NULL));
}

BOOL ResetEvent(HANDLE Event)
{
    return NT_SUCCESS(NtClearEvent(Event));
}

DWORD WaitForSingleObject(HANDLE Handle, DWORD Milliseconds)
{
    LARGE_INTEGER Timeout;
    PLARGE_INTEGER TimeoutPointer = NULL;
    if (Milliseconds != INFINITE) {
        // Relative, in 100 ns units.
        Timeout.QuadPart = -(LONGLONG)Milliseconds * 10000;
        TimeoutPointer = &Timeout;
    }
    return (DWORD)NtWaitForSingleObjectEx(Handle, UserMode, FALSE, TimeoutPointer);
}

WSAEVENT WSACreateEvent(void)
{
    return CreateEvent(NULL, TRUE, FALSE, NULL);
}

BOOL WSACloseEvent(WSAEVENT Event)
{
    return CloseHandle(Event);
}

VOID InitializeCriticalSection(CRITICAL_SECTION *CriticalSection)
{
    RtlInitializeCriticalSection(CriticalSection);
}

VOID EnterCriticalSection(CRITICAL_SECTION *CriticalSection)
{
    RtlEnterCriticalSection(CriticalSection);
}

VOID LeaveCriticalSection(CRITICAL_SECTION *CriticalSection)
{
    RtlLeaveCriticalSection(CriticalSection);
}

// ---------------------------------------------------------------------------
// Threads
// ---------------------------------------------------------------------------

HANDLE GetCurrentThread(void)
{
    return (HANDLE)(LONG_PTR)-2;
}

DWORD ResumeThread(HANDLE Thread)
{
    ULONG SuspendCount = 0;
    if (!NT_SUCCESS(NtResumeThread(Thread, &SuspendCount)))
        return (DWORD)-1;
    return SuspendCount;
}

static PKTHREAD ReferenceThread(HANDLE Thread)
{
    PVOID Object = NULL;
    if (!NT_SUCCESS(ObReferenceObjectByHandle(Thread, &ExThreadObjectType, &Object)))
        return NULL;
    return (PKTHREAD)Object;
}

BOOL SetThreadPriority(HANDLE Thread, int Priority)
{
    PKTHREAD Object = ReferenceThread(Thread);
    if (!Object)
        return FALSE;
    KeSetBasePriorityThread(Object, Priority);
    ObDereferenceObject(Object);
    return TRUE;
}

DWORD XSetThreadProcessor(HANDLE Thread, DWORD HardwareThread)
{
    PKTHREAD Object = ReferenceThread(Thread);
    if (!Object)
        return (DWORD)-1;
    KAFFINITY Previous = 0;
    KeSetAffinityThread(Object, (KAFFINITY)1 << HardwareThread, &Previous);
    ObDereferenceObject(Object);
    return Previous;
}

VOID XapiThreadStartup(PKSTART_ROUTINE StartRoutine, PVOID StartContext)
{
    DWORD ExitCode = ((LPTHREAD_START_ROUTINE)StartRoutine)(StartContext);
    ExTerminateThread((NTSTATUS)ExitCode);
}

// ---------------------------------------------------------------------------
// XNet / XContent
// ---------------------------------------------------------------------------

INT XNetDnsLookup(const char *Name, WSAEVENT Event, XNDNS **Dns)
{
    return NetDll_XNetDnsLookup(XNCALLER_TITLE, Name, Event, Dns);
}

INT XNetDnsRelease(XNDNS *Dns)
{
    return NetDll_XNetDnsRelease(XNCALLER_TITLE, Dns);
}

DWORD XContentCreateEnumerator(DWORD UserIndex, XCONTENTDEVICEID DeviceId, DWORD ContentType,
    DWORD ContentFlags, DWORD ItemCount, PDWORD BufferSize, PHANDLE EnumHandle)
{
    return XamContentCreateEnumerator(UserIndex, DeviceId, ContentType, ContentFlags, ItemCount,
        BufferSize, EnumHandle);
}
