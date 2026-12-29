// Sunrise3.ini for the Xenon Forge build. The XDK build uses SimpleIni, which
// needs the C++ standard library; Xenon Forge has none. This reads the same
// keys, case-insensitively, and parses booleans as SimpleIni does. Saving
// rewrites the whole file from the default template with the current values,
// so comments and unknown keys a user added are not kept.

#include "../stdafx.h"
#include "../Sunrise3.h"
#include "../Utilities.h"

BOOL CWriteFile(const CHAR *FilePath, const VOID *Data, DWORD Size);
extern BYTE INIDATA[523];

static char ToLower(char Character)
{
    return Character >= 'A' && Character <= 'Z' ? (char)(Character + 32) : Character;
}

static bool EqualsNoCase(const char *Left, size_t LeftLength, const char *Right)
{
    size_t Index = 0;
    for (; Index < LeftLength; Index++) {
        if (!Right[Index] || ToLower(Left[Index]) != ToLower(Right[Index]))
            return false;
    }
    return Right[Index] == 0;
}

static bool IsSpace(char Character)
{
    return Character == ' ' || Character == '\t' || Character == '\r' || Character == '\n';
}

static void Trim(const char *&Start, const char *&End)
{
    while (Start < End && IsSpace(*Start))
        Start++;
    while (End > Start && IsSpace(End[-1]))
        End--;
}

// SimpleIni's GetBoolValue: t/y/1 or "on" are true, f/n/0 or "off" are false.
static BOOL ParseBool(const char *Value, size_t Length, BOOL Default)
{
    if (!Length)
        return Default;
    switch (ToLower(Value[0])) {
    case 't':
    case 'y':
    case '1':
        return TRUE;
    case 'f':
    case 'n':
    case '0':
        return FALSE;
    case 'o':
        if (Length > 1 && ToLower(Value[1]) == 'n')
            return TRUE;
        if (Length > 1 && ToLower(Value[1]) == 'f')
            return FALSE;
        return Default;
    default:
        return Default;
    }
}

static void ApplyValue(const char *Section, size_t SectionLength, const char *Key, size_t KeyLength,
    const char *Value, size_t ValueLength)
{
    if (EqualsNoCase(Section, SectionLength, "OPTIONS")) {
        if (EqualsNoCase(Key, KeyLength, "DisableXNotify"))
            bDisableXNotify = ParseBool(Value, ValueLength, FALSE);
        else if (EqualsNoCase(Key, KeyLength, "EnableDevkitSockpatch"))
            bEnableDevkitSockpatch = ParseBool(Value, ValueLength, FALSE);
        else if (EqualsNoCase(Key, KeyLength, "AutoUpdate"))
            bAutoUpdate = ParseBool(Value, ValueLength, TRUE);
    } else if (EqualsNoCase(Section, SectionLength, "HALO_OPTIONS")) {
        if (EqualsNoCase(Key, KeyLength, "AllowRetailPlayers")) {
            bAllowRetailPlayers = ParseBool(Value, ValueLength, TRUE);
        } else if (EqualsNoCase(Key, KeyLength, "BlamNetDomain")) {
            size_t Length = ValueLength < sizeof(BlamnetDomain) - 1 ? ValueLength : sizeof(BlamnetDomain) - 1;
            memcpy(BlamnetDomain, Value, Length);
            BlamnetDomain[Length] = 0;
        } else if (EqualsNoCase(Key, KeyLength, "ClearCacheOnLaunch")) {
            bClearCacheOnLaunch = ParseBool(Value, ValueLength, TRUE);
        } else if (EqualsNoCase(Key, KeyLength, "LogEventsToStdout")) {
            bLogEventsToStdout = ParseBool(Value, ValueLength, TRUE);
        }
    }
}

static bool LoadIni(const char *Path)
{
    HANDLE File = CreateFile(Path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (File == INVALID_HANDLE_VALUE)
        return false;

    static char Text[8192];
    DWORD Length = 0;
    BOOL Read = ReadFile(File, Text, sizeof(Text) - 1, &Length, NULL);
    CloseHandle(File);
    if (!Read)
        return false;
    Text[Length] = 0;

    // Defaults for keys the file leaves out, as SimpleIni's Get*Value defaults.
    bDisableXNotify = FALSE;
    bEnableDevkitSockpatch = FALSE;
    bAutoUpdate = TRUE;
    bAllowRetailPlayers = TRUE;
    strncpy(BlamnetDomain, DefaultBlamnetDomain, sizeof(BlamnetDomain));
    bClearCacheOnLaunch = TRUE;
    bLogEventsToStdout = TRUE;

    const char *Section = "";
    size_t SectionLength = 0;
    const char *Line = Text;
    while (*Line) {
        const char *LineEnd = Line;
        while (*LineEnd && *LineEnd != '\n')
            LineEnd++;
        const char *Next = *LineEnd ? LineEnd + 1 : LineEnd;

        const char *Start = Line;
        const char *End = LineEnd;
        Trim(Start, End);
        if (Start < End && *Start != ';' && *Start != '#') {
            if (*Start == '[') {
                const char *Close = Start + 1;
                while (Close < End && *Close != ']')
                    Close++;
                Section = Start + 1;
                SectionLength = (size_t)(Close - Section);
            } else {
                const char *Equals = Start;
                while (Equals < End && *Equals != '=')
                    Equals++;
                if (Equals < End) {
                    const char *KeyStart = Start, *KeyEnd = Equals;
                    const char *ValueStart = Equals + 1, *ValueEnd = End;
                    Trim(KeyStart, KeyEnd);
                    Trim(ValueStart, ValueEnd);
                    ApplyValue(Section, SectionLength, KeyStart, (size_t)(KeyEnd - KeyStart), ValueStart,
                        (size_t)(ValueEnd - ValueStart));
                }
            }
        }
        Line = Next;
    }
    return true;
}

static const char *BoolText(BOOL Value)
{
    return Value ? "true" : "false";
}

static bool SaveIni(const char *Path)
{
    static char Text[2048];
    int Length = snprintf(Text, sizeof(Text),
        "[OPTIONS]\n"
        "; Disable \"Sunrise Initialized\" notifications.\n"
        "DisableXNotify = %s\n"
        "; Experimental. Enable this if you're using an XDK.\n"
        "EnableDevkitSockpatch = %s\n"
        "; Release builds only: install new Sunrise releases from GitHub at boot.\n"
        "AutoUpdate = %s\n"
        "\n"
        "[HALO_OPTIONS]\n"
        "; Enables matchmaking with Retail players\n"
        "AllowRetailPlayers = %s\n"
        "; Halo Server Domain Name\n"
        "BlamNetDomain = %s\n"
        "; Clears the cache partitions when launching halo. Helps avoid crashes when switching builds.\n"
        "ClearCacheOnLaunch = %s\n"
        "; Allows some halo builds to log to stdout, slight performance cost.\n"
        "LogEventsToStdout = %s\n",
        BoolText(bDisableXNotify), BoolText(bEnableDevkitSockpatch), BoolText(bAutoUpdate),
        BoolText(bAllowRetailPlayers),
        BlamnetDomain, BoolText(bClearCacheOnLaunch), BoolText(bLogEventsToStdout));
    if (Length < 0 || Length >= (int)sizeof(Text))
        return false;
    return CWriteFile(Path, Text, (DWORD)Length) == TRUE;
}

// Save changes to (use false) or generate new (use true) Sunrise3.ini
VOID Writeini(BOOL GenerateNew)
{
    if (GenerateNew) {
        if (CWriteFile(PATH_INI, INIDATA, sizeof(INIDATA)) == TRUE) {
            Sunrise_Dbg("Sunrise3.ini created successfully!");
            Readini();
        } else {
            Sunrise_Dbg("Failed to create Sunrise3.ini");
        }
        return;
    }

    if (!SaveIni(PATH_INI))
        Sunrise_Dbg("Failed to save changes to Sunrise3.ini!");
}

// Read ini values
VOID Readini()
{
    Sunrise_Dbg("Reading values from Sunrise3.ini");
    if (LoadIni(PATH_INI)) {
        Writeini(FALSE); // Adds any entries missing from the user's ini with their default value
    } else {
        Sunrise_Dbg("Error reading Sunrise3.ini. Generating new ini...");
        Writeini(TRUE);
    }
    bIniLoaded = TRUE;
}
