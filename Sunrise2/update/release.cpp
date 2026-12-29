// A small JSON reader for GitHub's release object: it walks the whole
// document, keeps the few fields the updater needs and skips the rest.

#include "release.h"

#include <string.h>

namespace {

const int MaxDepth = 32;

struct Cursor {
    const char *Position;
    const char *End;
};

void SkipSpace(Cursor *Json)
{
    while (Json->Position < Json->End) {
        char Character = *Json->Position;
        if (Character != ' ' && Character != '\t' && Character != '\r' && Character != '\n')
            break;
        Json->Position++;
    }
}

bool Consume(Cursor *Json, char Character)
{
    SkipSpace(Json);
    if (Json->Position >= Json->End || *Json->Position != Character)
        return false;
    Json->Position++;
    return true;
}

int HexValue(char Character)
{
    if (Character >= '0' && Character <= '9')
        return Character - '0';
    if (Character >= 'a' && Character <= 'f')
        return Character - 'a' + 10;
    if (Character >= 'A' && Character <= 'F')
        return Character - 'A' + 10;
    return -1;
}

// Reads a string. With Output, stores it NUL-terminated (non-ASCII escapes
// become '?'); *Truncated is set if it did not fit. Output NULL skips it.
bool ReadString(Cursor *Json, char *Output, size_t Size, bool *Truncated)
{
    if (!Consume(Json, '"'))
        return false;
    size_t Length = 0;
    if (Truncated)
        *Truncated = false;
    while (Json->Position < Json->End) {
        char Character = *Json->Position++;
        if (Character == '"') {
            if (Output)
                Output[Length < Size ? Length : Size - 1] = 0;
            return true;
        }
        if ((unsigned char)Character < 0x20)
            return false;
        if (Character == '\\') {
            if (Json->Position >= Json->End)
                return false;
            char Escape = *Json->Position++;
            switch (Escape) {
            case '"': case '\\': case '/': Character = Escape; break;
            case 'b': Character = '\b'; break;
            case 'f': Character = '\f'; break;
            case 'n': Character = '\n'; break;
            case 'r': Character = '\r'; break;
            case 't': Character = '\t'; break;
            case 'u': {
                if (Json->End - Json->Position < 4)
                    return false;
                int Code = 0;
                for (int Index = 0; Index < 4; Index++) {
                    int Digit = HexValue(Json->Position[Index]);
                    if (Digit < 0)
                        return false;
                    Code = Code * 16 + Digit;
                }
                Json->Position += 4;
                Character = Code > 0 && Code < 0x80 ? (char)Code : '?';
                break;
            }
            default:
                return false;
            }
        }
        if (Output) {
            if (Length + 1 < Size)
                Output[Length] = Character;
            else if (Truncated)
                *Truncated = true;
        }
        Length++;
    }
    return false;
}

bool ReadLiteral(Cursor *Json, const char *Literal)
{
    size_t Length = strlen(Literal);
    if ((size_t)(Json->End - Json->Position) < Length || memcmp(Json->Position, Literal, Length) != 0)
        return false;
    Json->Position += Length;
    return true;
}

// Reads a non-negative integer, or skips any number when Value is NULL.
bool ReadNumber(Cursor *Json, unsigned long *Value)
{
    SkipSpace(Json);
    const char *Start = Json->Position;
    unsigned long Result = 0;
    bool Integer = true;
    while (Json->Position < Json->End) {
        char Character = *Json->Position;
        if (Character >= '0' && Character <= '9') {
            if (Result > 400000000UL)
                Integer = false;
            Result = Result * 10 + (unsigned long)(Character - '0');
        } else if (Character == '-' || Character == '+' || Character == '.' || Character == 'e' || Character == 'E') {
            Integer = false;
        } else {
            break;
        }
        Json->Position++;
    }
    if (Json->Position == Start)
        return false;
    if (Value) {
        if (!Integer)
            return false;
        *Value = Result;
    }
    return true;
}

bool SkipValue(Cursor *Json, int Depth);

bool SkipMembers(Cursor *Json, char Close, bool Object, int Depth)
{
    if (Consume(Json, Close))
        return true;
    for (;;) {
        if (Object) {
            if (!ReadString(Json, NULL, 0, NULL) || !Consume(Json, ':'))
                return false;
        }
        if (!SkipValue(Json, Depth))
            return false;
        if (Consume(Json, Close))
            return true;
        if (!Consume(Json, ','))
            return false;
    }
}

bool SkipValue(Cursor *Json, int Depth)
{
    if (Depth > MaxDepth)
        return false;
    SkipSpace(Json);
    if (Json->Position >= Json->End)
        return false;
    switch (*Json->Position) {
    case '{':
        Json->Position++;
        return SkipMembers(Json, '}', true, Depth + 1);
    case '[':
        Json->Position++;
        return SkipMembers(Json, ']', false, Depth + 1);
    case '"':
        return ReadString(Json, NULL, 0, NULL);
    case 't':
        return ReadLiteral(Json, "true");
    case 'f':
        return ReadLiteral(Json, "false");
    case 'n':
        return ReadLiteral(Json, "null");
    default:
        return ReadNumber(Json, NULL);
    }
}

bool PeekString(Cursor *Json)
{
    SkipSpace(Json);
    return Json->Position < Json->End && *Json->Position == '"';
}

bool ParseDigest(const char *Text, unsigned char *Digest)
{
    const char Prefix[] = "sha256:";
    if (memcmp(Text, Prefix, sizeof(Prefix) - 1) != 0)
        return false;
    Text += sizeof(Prefix) - 1;
    for (int Index = 0; Index < 32; Index++) {
        int High = HexValue(Text[Index * 2]);
        int Low = High < 0 ? -1 : HexValue(Text[Index * 2 + 1]);
        if (Low < 0)
            return false;
        Digest[Index] = (unsigned char)(High * 16 + Low);
    }
    return Text[64] == 0;
}

struct Asset {
    char Name[256];
    char Url[1024];
    bool UrlTruncated;
    char Digest[80];
    unsigned long Size;
};

bool ParseAsset(Cursor *Json, int Depth, Asset *Out)
{
    memset(Out, 0, sizeof(*Out));
    if (!Consume(Json, '{'))
        return false;
    if (Consume(Json, '}'))
        return true;
    for (;;) {
        char Key[64];
        bool Truncated;
        if (!ReadString(Json, Key, sizeof(Key), &Truncated) || !Consume(Json, ':'))
            return false;
        bool Read = false;
        if (!Truncated && PeekString(Json)) {
            if (strcmp(Key, "name") == 0) {
                bool NameTruncated;
                if (!ReadString(Json, Out->Name, sizeof(Out->Name), &NameTruncated))
                    return false;
                if (NameTruncated)
                    Out->Name[0] = 0;
                Read = true;
            } else if (strcmp(Key, "browser_download_url") == 0) {
                if (!ReadString(Json, Out->Url, sizeof(Out->Url), &Out->UrlTruncated))
                    return false;
                Read = true;
            } else if (strcmp(Key, "digest") == 0) {
                bool DigestTruncated;
                if (!ReadString(Json, Out->Digest, sizeof(Out->Digest), &DigestTruncated))
                    return false;
                if (DigestTruncated)
                    Out->Digest[0] = 0;
                Read = true;
            }
        } else if (!Truncated && strcmp(Key, "size") == 0) {
            SkipSpace(Json);
            if (Json->Position < Json->End && *Json->Position >= '0' && *Json->Position <= '9') {
                if (!ReadNumber(Json, &Out->Size))
                    return false;
                Read = true;
            }
        }
        if (!Read && !SkipValue(Json, Depth + 1))
            return false;
        if (Consume(Json, '}'))
            return true;
        if (!Consume(Json, ','))
            return false;
    }
}

bool ParseAssets(Cursor *Json, int Depth, const char *AssetName, UpdRelease *Release)
{
    SkipSpace(Json);
    if (Json->Position < Json->End && *Json->Position == 'n')
        return ReadLiteral(Json, "null");
    if (!Consume(Json, '['))
        return false;
    if (Consume(Json, ']'))
        return true;
    for (;;) {
        Asset Item;
        if (!ParseAsset(Json, Depth + 1, &Item))
            return false;
        if (!Release->HasAsset && strcmp(Item.Name, AssetName) == 0 && Item.Url[0] && !Item.UrlTruncated) {
            Release->HasAsset = true;
            memcpy(Release->AssetUrl, Item.Url, sizeof(Release->AssetUrl));
            Release->AssetSize = Item.Size;
            Release->HasDigest = ParseDigest(Item.Digest, Release->Digest);
        }
        if (Consume(Json, ']'))
            return true;
        if (!Consume(Json, ','))
            return false;
    }
}

bool IsDigits(const char *Text, int Count)
{
    for (int Index = 0; Index < Count; Index++) {
        if (Text[Index] < '0' || Text[Index] > '9')
            return false;
    }
    return true;
}

} // namespace

bool UpdParseRelease(const char *Json, size_t Length, const char *AssetName, UpdRelease *Release)
{
    memset(Release, 0, sizeof(*Release));
    Cursor Document = {Json, Json + Length};
    if (!Consume(&Document, '{'))
        return false;
    bool HaveTag = false;
    if (!Consume(&Document, '}')) {
        for (;;) {
            char Key[64];
            bool Truncated;
            if (!ReadString(&Document, Key, sizeof(Key), &Truncated) || !Consume(&Document, ':'))
                return false;
            if (!Truncated && strcmp(Key, "tag_name") == 0 && PeekString(&Document)) {
                bool TagTruncated;
                if (!ReadString(&Document, Release->Tag, sizeof(Release->Tag), &TagTruncated))
                    return false;
                HaveTag = !TagTruncated && Release->Tag[0];
            } else if (!Truncated && strcmp(Key, "assets") == 0) {
                if (!ParseAssets(&Document, 1, AssetName, Release))
                    return false;
            } else if (!SkipValue(&Document, 1)) {
                return false;
            }
            if (Consume(&Document, '}'))
                break;
            if (!Consume(&Document, ','))
                return false;
        }
    }
    SkipSpace(&Document);
    return HaveTag && Document.Position == Document.End;
}

bool UpdParseBuildTag(const char *Tag, const char *Branch, unsigned long *Seq)
{
    // 00042.26.12.17.0534.release
    size_t Length = strlen(Tag);
    size_t BranchLength = strlen(Branch);
    const size_t PrefixLength = 5 + 1 + 2 + 1 + 2 + 1 + 2 + 1 + 4 + 1;
    if (Length != PrefixLength + BranchLength || !BranchLength)
        return false;
    if (!IsDigits(Tag, 5) || Tag[5] != '.' || !IsDigits(Tag + 6, 2) || Tag[8] != '.' || !IsDigits(Tag + 9, 2) ||
        Tag[11] != '.' || !IsDigits(Tag + 12, 2) || Tag[14] != '.' || !IsDigits(Tag + 15, 4) || Tag[19] != '.')
        return false;
    if (memcmp(Tag + PrefixLength, Branch, BranchLength) != 0)
        return false;
    unsigned long Value = 0;
    for (int Index = 0; Index < 5; Index++)
        Value = Value * 10 + (unsigned long)(Tag[Index] - '0');
    *Seq = Value;
    return true;
}
