// HTTPS GET over BearSSL. See https.h.

#include "https.h"

#include <bearssl.h>
#include <string.h>

#include "update_platform.h"

extern "C" const br_x509_trust_anchor *SunriseTrustAnchors(size_t *Count);

namespace {

// Room for the status line and headers on top of the body.
const size_t MaxHeaderBytes = 16 * 1024;

// The TLS state of one connection. Large (the I/O buffer alone is ~33 KB),
// so it lives in pool memory, not on a thread's stack.
struct Connection {
    br_ssl_client_context Client;
    br_x509_minimal_context X509;
    br_sslio_context Io;
    long Socket;
    unsigned char Buffer[BR_SSL_BUFSIZE_BIDI];
};

struct Bytes {
    unsigned char *Data;
    size_t Length;
    size_t Capacity;
};

bool Reserve(Bytes *Buffer, size_t Capacity)
{
    if (Capacity <= Buffer->Capacity)
        return true;
    size_t NewCapacity = Buffer->Capacity ? Buffer->Capacity : 8192;
    while (NewCapacity < Capacity)
        NewCapacity *= 2;
    unsigned char *Data = (unsigned char *)UpdAlloc(NewCapacity);
    if (!Data)
        return false;
    if (Buffer->Length)
        memcpy(Data, Buffer->Data, Buffer->Length);
    UpdFree(Buffer->Data);
    Buffer->Data = Data;
    Buffer->Capacity = NewCapacity;
    return true;
}

int SocketRead(void *Context, unsigned char *Data, size_t Length)
{
    int Count = UpdRecv(*(long *)Context, Data, Length);
    return Count > 0 ? Count : -1;
}

int SocketWrite(void *Context, const unsigned char *Data, size_t Length)
{
    int Count = UpdSend(*(long *)Context, Data, Length);
    return Count > 0 ? Count : -1;
}

// The console's C library subset has no strncmp.
bool StartsWith(const char *Text, const char *Prefix)
{
    for (; *Prefix; Text++, Prefix++) {
        if (*Text != *Prefix)
            return false;
    }
    return true;
}

// URL characters allowed in a request line: printable ASCII except space.
bool IsUrlCharacter(char Character)
{
    return Character > ' ' && Character < 0x7F;
}

// Splits "https://host/path". Host has no port and no user information.
bool SplitUrl(const char *Url, char *Host, size_t HostSize, const char **Path)
{
    if (!StartsWith(Url, "https://"))
        return false;
    const char *Start = Url + 8;
    const char *End = Start;
    while (*End && *End != '/') {
        char Character = *End;
        bool Allowed = (Character >= 'a' && Character <= 'z') || (Character >= 'A' && Character <= 'Z') ||
            (Character >= '0' && Character <= '9') || Character == '-' || Character == '.';
        if (!Allowed)
            return false;
        End++;
    }
    size_t Length = (size_t)(End - Start);
    if (!Length || Length >= HostSize)
        return false;
    memcpy(Host, Start, Length);
    Host[Length] = 0;
    *Path = *End ? End : "/";
    for (const char *Character = *Path; *Character; Character++) {
        if (!IsUrlCharacter(*Character))
            return false;
    }
    return true;
}

void Append(char *Buffer, size_t Size, size_t *Length, const char *Text)
{
    size_t TextLength = strlen(Text);
    if (*Length + TextLength >= Size) {
        *Length = Size; // Marks the request as too long.
        return;
    }
    memcpy(Buffer + *Length, Text, TextLength);
    *Length += TextLength;
    Buffer[*Length] = 0;
}

char ToLower(char Character)
{
    return Character >= 'A' && Character <= 'Z' ? (char)(Character + 32) : Character;
}

// Whether the header line [Line, End) is "Name: ..." (case-insensitive); if
// so, Value is the trimmed value.
bool MatchHeader(const char *Line, const char *End, const char *Name, const char **Value, size_t *ValueLength)
{
    size_t NameLength = strlen(Name);
    if ((size_t)(End - Line) <= NameLength || Line[NameLength] != ':')
        return false;
    for (size_t Index = 0; Index < NameLength; Index++) {
        if (ToLower(Line[Index]) != Name[Index])
            return false;
    }
    const char *Start = Line + NameLength + 1;
    while (Start < End && (*Start == ' ' || *Start == '\t'))
        Start++;
    const char *Stop = End;
    while (Stop > Start && (Stop[-1] == ' ' || Stop[-1] == '\t'))
        Stop--;
    *Value = Start;
    *ValueLength = (size_t)(Stop - Start);
    return true;
}

bool ParseDecimal(const char *Text, size_t Length, size_t *Value)
{
    if (!Length || Length > 12)
        return false;
    size_t Result = 0;
    for (size_t Index = 0; Index < Length; Index++) {
        if (Text[Index] < '0' || Text[Index] > '9')
            return false;
        Result = Result * 10 + (size_t)(Text[Index] - '0');
    }
    *Value = Result;
    return true;
}

struct Head {
    size_t Length;        // Bytes of the status line and headers, with the blank line.
    int Status;
    bool Chunked;
    bool HasLength;
    size_t ContentLength;
};

// Parses the status line and headers. Returns 1 when they are complete, 0
// when more data is needed, -1 if they are malformed.
int ParseHead(const unsigned char *Data, size_t Length, Head *Out, char *Location, size_t LocationSize)
{
    const char *Text = (const char *)Data;
    size_t End = 0;
    for (; End + 3 < Length; End++) {
        if (Text[End] == '\r' && Text[End + 1] == '\n' && Text[End + 2] == '\r' && Text[End + 3] == '\n')
            break;
    }
    if (End + 3 >= Length)
        return Length > MaxHeaderBytes ? -1 : 0;

    memset(Out, 0, sizeof(*Out));
    Out->Length = End + 4;
    Location[0] = 0;

    // "HTTP/1.x NNN reason"
    if (End < 12 || memcmp(Text, "HTTP/1.", 7) != 0 || Text[8] != ' ')
        return -1;
    for (int Index = 9; Index < 12; Index++) {
        if (Text[Index] < '0' || Text[Index] > '9')
            return -1;
        Out->Status = Out->Status * 10 + (Text[Index] - '0');
    }

    const char *Line = Text;
    const char *HeadEnd = Text + End + 2;
    while (Line < HeadEnd) {
        const char *LineEnd = Line;
        while (LineEnd + 1 < HeadEnd && !(LineEnd[0] == '\r' && LineEnd[1] == '\n'))
            LineEnd++;
        const char *Value;
        size_t ValueLength;
        if (MatchHeader(Line, LineEnd, "content-length", &Value, &ValueLength)) {
            if (!ParseDecimal(Value, ValueLength, &Out->ContentLength))
                return -1;
            Out->HasLength = true;
        } else if (MatchHeader(Line, LineEnd, "transfer-encoding", &Value, &ValueLength)) {
            const char Chunked[] = "chunked";
            if (ValueLength != sizeof(Chunked) - 1)
                return -1; // Only plain chunked is supported.
            for (size_t Index = 0; Index < ValueLength; Index++) {
                if (ToLower(Value[Index]) != Chunked[Index])
                    return -1;
            }
            Out->Chunked = true;
        } else if (MatchHeader(Line, LineEnd, "location", &Value, &ValueLength)) {
            if (ValueLength >= LocationSize)
                return -1;
            memcpy(Location, Value, ValueLength);
            Location[ValueLength] = 0;
        }
        Line = LineEnd + 2;
    }
    return 1;
}

int HexDigit(unsigned char Character)
{
    if (Character >= '0' && Character <= '9')
        return Character - '0';
    if (Character >= 'a' && Character <= 'f')
        return Character - 'a' + 10;
    if (Character >= 'A' && Character <= 'F')
        return Character - 'A' + 10;
    return -1;
}

// Decodes a chunked body. With Output NULL it only checks whether the body is
// complete. Returns 1 when complete (OutputLength is the decoded length), 0
// when more data is needed, -1 if malformed or longer than MaxBody.
int DecodeChunked(const unsigned char *Data, size_t Length, size_t MaxBody, unsigned char *Output,
    size_t *OutputLength)
{
    size_t Position = 0, Decoded = 0;
    for (;;) {
        size_t Size = 0;
        int Digits = 0;
        while (Position < Length && HexDigit(Data[Position]) >= 0) {
            if (++Digits > 8)
                return -1;
            Size = Size * 16 + (size_t)HexDigit(Data[Position]);
            Position++;
        }
        if (Position >= Length)
            return 0;
        if (!Digits)
            return -1;
        // Chunk extensions run to the end of the line.
        while (Position + 1 < Length && !(Data[Position] == '\r' && Data[Position + 1] == '\n'))
            Position++;
        if (Position + 1 >= Length)
            return 0;
        Position += 2;
        if (Size == 0) {
            // Trailers end with a blank line; this client sends no TE, so
            // expect none and just the final CRLF.
            if (Position + 2 > Length)
                return 0;
            if (Data[Position] != '\r' || Data[Position + 1] != '\n')
                return -1;
            *OutputLength = Decoded;
            return 1;
        }
        if (Size > MaxBody - Decoded)
            return -1;
        if (Length - Position < Size + 2)
            return 0;
        if (Output)
            memcpy(Output + Decoded, Data + Position, Size);
        Decoded += Size;
        Position += Size;
        if (Data[Position] != '\r' || Data[Position + 1] != '\n')
            return -1;
        Position += 2;
    }
}

bool Exchange(Connection *Tls, const char *Host, const char *Request, size_t MaxBody, HttpsResponse *Response)
{
    size_t Count = 0;
    const br_x509_trust_anchor *Anchors = SunriseTrustAnchors(&Count);
    br_ssl_client_init_full(&Tls->Client, &Tls->X509, Anchors, Count);
    br_ssl_engine_set_versions(&Tls->Client.eng, BR_TLS12, BR_TLS12);

    unsigned long Days, Seconds;
    UpdNow(&Days, &Seconds);
    br_x509_minimal_set_time(&Tls->X509, (uint32_t)Days, (uint32_t)Seconds);

    br_ssl_engine_set_buffer(&Tls->Client.eng, Tls->Buffer, sizeof(Tls->Buffer), 1);
    unsigned char Seed[32];
    UpdRandom(Seed, sizeof(Seed));
    br_ssl_engine_inject_entropy(&Tls->Client.eng, Seed, sizeof(Seed));
    memset(Seed, 0, sizeof(Seed));
    if (!br_ssl_client_reset(&Tls->Client, Host, 0)) {
        UpdLog("TLS reset failed (%d)", br_ssl_engine_last_error(&Tls->Client.eng));
        return false;
    }

    Tls->Socket = UpdConnect(Host, 443);
    if (Tls->Socket < 0) {
        UpdLog("Could not connect to %s", Host);
        return false;
    }
    br_sslio_init(&Tls->Io, &Tls->Client.eng, SocketRead, &Tls->Socket, SocketWrite, &Tls->Socket);

    bool Result = false;
    Bytes Received = {NULL, 0, 0};
    Head Header;
    bool HaveHead = false;
    bool Complete = false;

    if (br_sslio_write_all(&Tls->Io, Request, strlen(Request)) < 0 || br_sslio_flush(&Tls->Io) < 0) {
        UpdLog("TLS error %d sending to %s", br_ssl_engine_last_error(&Tls->Client.eng), Host);
        goto Done;
    }

    for (;;) {
        if (!Reserve(&Received, Received.Length + 4096 + 1))
            goto Done;
        int Count = br_sslio_read(&Tls->Io, Received.Data + Received.Length, Received.Capacity - Received.Length - 1);
        if (Count < 0)
            break;
        Received.Length += (size_t)Count;
        if (Received.Length > MaxBody + MaxHeaderBytes) {
            UpdLog("Response from %s is too long", Host);
            goto Done;
        }
        if (!HaveHead) {
            int Parsed = ParseHead(Received.Data, Received.Length, &Header, Response->Location, sizeof(Response->Location));
            if (Parsed < 0) {
                UpdLog("Malformed response headers from %s", Host);
                goto Done;
            }
            if (Parsed == 0)
                continue;
            HaveHead = true;
            if (Header.HasLength && Header.ContentLength > MaxBody) {
                UpdLog("Response from %s is too long (%u bytes)", Host, (unsigned)Header.ContentLength);
                goto Done;
            }
        }
        const unsigned char *Body = Received.Data + Header.Length;
        size_t BodyLength = Received.Length - Header.Length;
        if (Header.Status == 204 || Header.Status == 304) {
            Complete = true;
        } else if (Header.Chunked) {
            size_t Ignored;
            int Decoded = DecodeChunked(Body, BodyLength, MaxBody, NULL, &Ignored);
            if (Decoded < 0) {
                UpdLog("Malformed chunked body from %s", Host);
                goto Done;
            }
            Complete = Decoded > 0;
        } else if (Header.HasLength) {
            Complete = BodyLength >= Header.ContentLength;
        }
        if (Complete)
            break;
    }

    if (!Complete) {
        // A body framed only by the end of the connection must end with the
        // TLS close_notify, or it may have been cut short.
        int Error = br_ssl_engine_last_error(&Tls->Client.eng);
        if (!HaveHead || Header.Chunked || Header.HasLength || Error != BR_ERR_OK) {
            UpdLog("Connection to %s failed (TLS error %d)", Host, Error);
            goto Done;
        }
    }

    {
        const unsigned char *Body = Received.Data + Header.Length;
        size_t BodyLength = Received.Length - Header.Length;
        size_t OutputLength = BodyLength;
        if (Header.Status == 204 || Header.Status == 304)
            OutputLength = 0;
        else if (Header.HasLength && !Header.Chunked)
            OutputLength = Header.ContentLength;
        unsigned char *Output = (unsigned char *)UpdAlloc(OutputLength + 1);
        if (!Output)
            goto Done;
        if (Header.Chunked && OutputLength) {
            if (DecodeChunked(Body, BodyLength, MaxBody, Output, &OutputLength) != 1) {
                UpdFree(Output);
                goto Done;
            }
        } else if (OutputLength) {
            memcpy(Output, Body, OutputLength);
        }
        Output[OutputLength] = 0;
        Response->Status = Header.Status;
        Response->Body = Output;
        Response->Length = OutputLength;
        Result = true;
    }

Done:
    UpdFree(Received.Data);
    UpdClose(Tls->Socket);
    return Result;
}

} // namespace

bool HttpsGet(const char *Url, const char *UserAgent, const char *Accept, size_t MaxBody, HttpsResponse *Response)
{
    memset(Response, 0, sizeof(*Response));

    char Host[256];
    const char *Path;
    if (!SplitUrl(Url, Host, sizeof(Host), &Path)) {
        UpdLog("Unsupported URL: %s", Url);
        return false;
    }

    char Request[2048];
    size_t Length = 0;
    Request[0] = 0;
    Append(Request, sizeof(Request), &Length, "GET ");
    Append(Request, sizeof(Request), &Length, Path);
    Append(Request, sizeof(Request), &Length, " HTTP/1.1\r\nHost: ");
    Append(Request, sizeof(Request), &Length, Host);
    Append(Request, sizeof(Request), &Length, "\r\nUser-Agent: ");
    Append(Request, sizeof(Request), &Length, UserAgent);
    Append(Request, sizeof(Request), &Length, "\r\nAccept: ");
    Append(Request, sizeof(Request), &Length, Accept);
    Append(Request, sizeof(Request), &Length,
        "\r\nX-GitHub-Api-Version: 2022-11-28\r\nConnection: close\r\n\r\n");
    if (Length >= sizeof(Request)) {
        UpdLog("URL too long: %s", Url);
        return false;
    }

    Connection *Tls = (Connection *)UpdAlloc(sizeof(Connection));
    if (!Tls)
        return false;
    memset(Tls, 0, sizeof(*Tls));
    bool Result = Exchange(Tls, Host, Request, MaxBody, Response);
    memset(Tls, 0, sizeof(*Tls));
    UpdFree(Tls);
    if (!Result)
        memset(Response, 0, sizeof(*Response));
    return Result;
}

void HttpsFree(HttpsResponse *Response)
{
    UpdFree(Response->Body);
    Response->Body = NULL;
    Response->Length = 0;
}

#ifdef SUNRISE_UPDATE_TESTS
// Entry points for tests/update/test_update.cpp, which cannot reach the
// anonymous namespace.
int HttpsTestDecodeChunked(const unsigned char *Data, size_t Length, size_t MaxBody, unsigned char *Output,
    size_t *OutputLength)
{
    return DecodeChunked(Data, Length, MaxBody, Output, OutputLength);
}

int HttpsTestParseHead(const char *Text, int *Status, bool *Chunked, long *ContentLength, char *Location,
    size_t LocationSize)
{
    Head Parsed;
    int Result = ParseHead((const unsigned char *)Text, strlen(Text), &Parsed, Location, LocationSize);
    if (Result == 1) {
        *Status = Parsed.Status;
        *Chunked = Parsed.Chunked;
        *ContentLength = Parsed.HasLength ? (long)Parsed.ContentLength : -1;
    }
    return Result;
}
#endif
