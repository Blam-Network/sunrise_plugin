// Tests of the updater core (Sunrise2/update/): build tag and release JSON
// parsing offline, then TLS and downloads against the real GitHub. Built and
// run by run.sh, natively and as big-endian PowerPC under qemu.

#include <stdio.h>
#include <string.h>

#include "../../Sunrise2/update/https.h"
#include "../../Sunrise2/update/release.h"
#include "../../Sunrise2/update/update.h"

extern long TestClockOffset;

int HttpsTestDecodeChunked(const unsigned char *Data, size_t Length, size_t MaxBody, unsigned char *Output,
    size_t *OutputLength);
int HttpsTestParseHead(const char *Text, int *Status, bool *Chunked, long *ContentLength, char *Location,
    size_t LocationSize);

static int Failures = 0;

#define CHECK(Condition)                                                     \
    do {                                                                     \
        if (!(Condition)) {                                                  \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #Condition);      \
            Failures++;                                                      \
        }                                                                    \
    } while (0)

static const char UserAgent[] = "Sunrise3-updater-test";

static void TestBuildTags()
{
    unsigned long Seq = 0;
    CHECK(UpdParseBuildTag("00042.26.12.17.0534.release", "release", &Seq) && Seq == 42);
    CHECK(UpdParseBuildTag("12345.26.12.17.0534.release", "release", &Seq) && Seq == 12345);
    CHECK(!UpdParseBuildTag("00042.26.12.17.0534.main", "release", &Seq));
    CHECK(!UpdParseBuildTag("00042.26.12.17.0534.release-x", "release", &Seq));
    CHECK(!UpdParseBuildTag("00042.26.12.17.0534.releas", "release", &Seq));
    CHECK(!UpdParseBuildTag("0042.26.12.17.0534.release", "release", &Seq));
    CHECK(!UpdParseBuildTag("00042.26.12.17.534.release", "release", &Seq));
    CHECK(!UpdParseBuildTag("0004a.26.12.17.0534.release", "release", &Seq));
    CHECK(!UpdParseBuildTag("3.2.2", "release", &Seq));
    CHECK(!UpdParseBuildTag("", "release", &Seq));
    CHECK(!UpdParseBuildTag("untracked version", "release", &Seq));
}

static void TestReleaseJson()
{
    const char Json[] =
        "{\"url\":\"https://api.github.com/x\",\"author\":{\"login\":\"a\",\"site_admin\":false,\"id\":1},"
        "\"tag_name\":\"00042.26.12.17.0534.release\",\"draft\":false,\"body\":\"line\\none \\\"quoted\\\" \\u00e9\","
        "\"assets\":[{\"name\":\"Other.zip\",\"size\":10,\"digest\":null,"
        "\"browser_download_url\":\"https://github.com/o/r/releases/download/t/Other.zip\"},"
        "{\"url\":\"u\",\"name\":\"Sunrise3.xex\",\"label\":null,\"uploader\":{\"id\":2,\"x\":[1,2.5,-3e4,{}]},"
        "\"size\":49152,\"digest\":\"sha256:cc3524a497d9a6fbdc5ebfd6fd5983de8d52e990579d7df657ca1dcb629b8928\","
        "\"browser_download_url\":\"https:\\/\\/github.com\\/o\\/r\\/releases\\/download\\/t\\/Sunrise3.xex\"}],"
        "\"reactions\":{\"+1\":0}}";
    UpdRelease Release;
    CHECK(UpdParseRelease(Json, strlen(Json), "Sunrise3.xex", &Release));
    CHECK(strcmp(Release.Tag, "00042.26.12.17.0534.release") == 0);
    CHECK(Release.HasAsset);
    CHECK(strcmp(Release.AssetUrl, "https://github.com/o/r/releases/download/t/Sunrise3.xex") == 0);
    CHECK(Release.AssetSize == 49152);
    CHECK(Release.HasDigest && Release.Digest[0] == 0xCC && Release.Digest[31] == 0x28);

    // Pretty-printed, no assets field, unknown asset.
    const char Pretty[] = "{\n  \"tag_name\" : \"3.2.2\" ,\n  \"assets\" : [ ]\n}\n";
    CHECK(UpdParseRelease(Pretty, strlen(Pretty), "Sunrise3.xex", &Release));
    CHECK(strcmp(Release.Tag, "3.2.2") == 0 && !Release.HasAsset);

    // A digest that is not SHA-256 is no digest.
    const char Md5[] = "{\"tag_name\":\"t\",\"assets\":[{\"name\":\"Sunrise3.xex\",\"digest\":\"md5:00\","
                       "\"browser_download_url\":\"https://x/y\"}]}";
    CHECK(UpdParseRelease(Md5, strlen(Md5), "Sunrise3.xex", &Release));
    CHECK(Release.HasAsset && !Release.HasDigest);

    // Malformed documents.
    const char *Bad[] = {
        "", "[]", "{\"tag_name\":\"t\"", "{\"tag_name\":\"t\",}", "{\"tag_name\":\"t\"} x", "{\"tag_name\":1}",
        "{\"assets\":[]}", "{\"tag_name\":\"t\",\"a\":tru}", "{\"tag_name\":\"bad\\q\"}",
        "{\"tag_name\":\"t\",\"assets\":[{\"name\":\"Sunrise3.xex\"]}",
    };
    for (size_t Index = 0; Index < sizeof(Bad) / sizeof(Bad[0]); Index++) {
        bool Parsed = UpdParseRelease(Bad[Index], strlen(Bad[Index]), "Sunrise3.xex", &Release);
        if (Parsed)
            printf("FAIL: parsed malformed JSON %s\n", Bad[Index]);
        Failures += Parsed;
    }

    // Deep nesting is refused, not recursed into without limit.
    char Deep[400];
    size_t Length = 0;
    Length += (size_t)sprintf(Deep, "{\"tag_name\":\"t\",\"x\":");
    for (int Index = 0; Index < 100; Index++)
        Deep[Length++] = '[';
    for (int Index = 0; Index < 100; Index++)
        Deep[Length++] = ']';
    Deep[Length++] = '}';
    Deep[Length] = 0;
    CHECK(!UpdParseRelease(Deep, Length, "Sunrise3.xex", &Release));
}

static int Chunked(const char *Text, size_t MaxBody, char *Output, size_t *Length)
{
    return HttpsTestDecodeChunked((const unsigned char *)Text, strlen(Text), MaxBody, (unsigned char *)Output, Length);
}

static void TestHttp()
{
    int Status = 0;
    bool IsChunked = false;
    long Length = 0;
    char Location[64];
    CHECK(HttpsTestParseHead("HTTP/1.1 200 OK\r\nContent-Length: 12\r\nX: y\r\n\r\nbody", &Status, &IsChunked,
              &Length, Location, sizeof(Location)) == 1);
    CHECK(Status == 200 && !IsChunked && Length == 12 && Location[0] == 0);
    CHECK(HttpsTestParseHead("HTTP/1.1 302 Found\r\nlocation:  https://a/b \r\nTRANSFER-ENCODING: Chunked\r\n\r\n",
              &Status, &IsChunked, &Length, Location, sizeof(Location)) == 1);
    CHECK(Status == 302 && IsChunked && Length == -1 && strcmp(Location, "https://a/b") == 0);
    CHECK(HttpsTestParseHead("HTTP/1.1 200 OK\r\nContent-Len", &Status, &IsChunked, &Length, Location,
              sizeof(Location)) == 0);
    CHECK(HttpsTestParseHead("HTTP/1.1 200 OK\r\nContent-Length: 1x\r\n\r\n", &Status, &IsChunked, &Length,
              Location, sizeof(Location)) == -1);
    CHECK(HttpsTestParseHead("HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip, chunked\r\n\r\n", &Status, &IsChunked,
              &Length, Location, sizeof(Location)) == -1);
    CHECK(HttpsTestParseHead("SMTP 220 hi\r\n\r\n", &Status, &IsChunked, &Length, Location, sizeof(Location)) == -1);

    char Output[64];
    size_t Decoded = 0;
    CHECK(Chunked("4\r\nWiki\r\n6;ext=1\r\npedia \r\nE\r\nin \r\n\r\nchunks.\r\n0\r\n\r\n", 64, Output, &Decoded) == 1);
    CHECK(Decoded == 24 && memcmp(Output, "Wikipedia in \r\n\r\nchunks.", 24) == 0);
    CHECK(Chunked("4\r\nWiki\r\n", 64, NULL, &Decoded) == 0);
    CHECK(Chunked("4\r\nWiki\r\n0\r\n", 64, NULL, &Decoded) == 0);
    CHECK(Chunked("4\r\nWi", 64, NULL, &Decoded) == 0);
    CHECK(Chunked("4\r\nWikiXX0\r\n\r\n", 64, NULL, &Decoded) == -1);
    CHECK(Chunked("zz\r\n", 64, NULL, &Decoded) == -1);
    CHECK(Chunked("100\r\n", 64, NULL, &Decoded) == -1);
    CHECK(Chunked("fffffffff\r\n", 64, NULL, &Decoded) == -1);
    CHECK(Chunked("0\r\n\r\n", 64, Output, &Decoded) == 1 && Decoded == 0);
}

static void TestLive()
{
    // The real latest release: 3.2.2 today, which is not a release-branch
    // build, so there is nothing to install.
    UpdPackage Package;
    UpdResult Result = UpdFetchNewer(0, UserAgent, &Package);
    printf("  latest release check: %d\n", (int)Result);
    CHECK(Result == UPD_CURRENT || Result == UPD_NEWER);
    if (Result == UPD_NEWER)
        UpdFreePackage(&Package);

    // Read the same release and download its asset: a redirect to
    // release-assets.githubusercontent.com, then the digest check.
    HttpsResponse Response;
    CHECK(HttpsGet("https://api.github.com/repos/Blam-Network/sunrise_plugin/releases/tags/3.2.2", UserAgent,
        "application/vnd.github+json", 256 * 1024, &Response));
    CHECK(Response.Status == 200);
    UpdRelease Release;
    bool Parsed = UpdParseRelease((const char *)Response.Body, Response.Length, "Sunrise3.xex", &Release);
    HttpsFree(&Response);
    CHECK(Parsed && Release.HasAsset && Release.HasDigest);
    if (Parsed) {
        CHECK(UpdDownloadAsset(&Release, UserAgent, &Package) == UPD_NEWER);
        printf("  downloaded %s: %u bytes\n", Package.Tag, (unsigned)Package.Length);
        CHECK(Package.Length == Release.AssetSize);
        UpdFreePackage(&Package);

        // A wrong digest is refused.
        Release.Digest[0] ^= 1;
        CHECK(UpdDownloadAsset(&Release, UserAgent, &Package) == UPD_ERROR);
        Release.Digest[0] ^= 1;
    }

    // Certificates are checked against the clock: one 40 years ahead, past
    // every certificate's expiry, fails validation. (On the console the
    // clock is never earlier than the build time; see console.cpp.)
    TestClockOffset = 40L * 365 * 86400;
    CHECK(!HttpsGet("https://api.github.com/", UserAgent, "*/*", 64 * 1024, &Response));
    TestClockOffset = 0;

    // A server whose chain ends at a root we do not carry is refused.
    CHECK(!HttpsGet("https://www.google.com/", UserAgent, "*/*", 512 * 1024, &Response));

    // Plain HTTP and odd URLs are refused before connecting.
    CHECK(!HttpsGet("http://github.com/", UserAgent, "*/*", 1024, &Response));
    CHECK(!HttpsGet("https://github.com:443/", UserAgent, "*/*", 1024, &Response));
    CHECK(!HttpsGet("https://user@github.com/", UserAgent, "*/*", 1024, &Response));
    CHECK(!HttpsGet("https://github.com/a b", UserAgent, "*/*", 1024, &Response));

    // A body over the limit is refused.
    CHECK(!HttpsGet("https://api.github.com/repos/Blam-Network/sunrise_plugin/releases/tags/3.2.2", UserAgent,
        "application/vnd.github+json", 100, &Response));
}

int main(int Count, char **Arguments)
{
    bool Offline = Count > 1 && strcmp(Arguments[1], "--offline") == 0;
    printf("build tags\n");
    TestBuildTags();
    printf("release JSON\n");
    TestReleaseJson();
    printf("HTTP framing\n");
    TestHttp();
    if (!Offline) {
        printf("live GitHub\n");
        TestLive();
    }
    printf(Failures ? "%d FAILED\n" : "all passed\n", Failures);
    return Failures ? 1 : 0;
}
