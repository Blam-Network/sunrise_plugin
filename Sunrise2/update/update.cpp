// The update check. See update.h.

#include "update.h"

#include <bearssl.h>
#include <string.h>

#include "https.h"
#include "release.h"
#include "update_platform.h"

namespace {

const size_t MaxReleaseJson = 256 * 1024;
const size_t MaxPackage = 4 * 1024 * 1024;
const int MaxRedirects = 3;

bool IsRedirect(int Status)
{
    return Status == 301 || Status == 302 || Status == 303 || Status == 307 || Status == 308;
}

// GETs Url, following up to MaxRedirects redirects to other https:// URLs.
bool Download(const char *Url, const char *UserAgent, const char *Accept, size_t MaxBody, HttpsResponse *Response)
{
    char Current[1024];
    size_t Length = strlen(Url);
    if (Length >= sizeof(Current))
        return false;
    memcpy(Current, Url, Length + 1);

    for (int Redirects = 0;; Redirects++) {
        if (!HttpsGet(Current, UserAgent, Accept, MaxBody, Response))
            return false;
        if (!IsRedirect(Response->Status))
            return true;
        HttpsFree(Response);
        if (Redirects == MaxRedirects || !Response->Location[0]) {
            UpdLog("Too many redirects, or one without a Location, from %s", Current);
            return false;
        }
        // HttpsGet rejects anything but an absolute https:// URL.
        memcpy(Current, Response->Location, sizeof(Current));
        Current[sizeof(Current) - 1] = 0;
    }
}

} // namespace

UpdResult UpdFetchNewer(unsigned long CurrentSeq, const char *UserAgent, UpdPackage *Package)
{
    memset(Package, 0, sizeof(*Package));

    HttpsResponse Response;
    if (!HttpsGet("https://api.github.com/repos/" SUNRISE_UPDATE_REPOSITORY "/releases/latest", UserAgent,
            "application/vnd.github+json", MaxReleaseJson, &Response))
        return UPD_ERROR;
    if (Response.Status == 404) {
        UpdLog("The repository has no releases");
        HttpsFree(&Response);
        return UPD_CURRENT;
    }
    if (Response.Status != 200) {
        UpdLog("GitHub answered %d for the latest release", Response.Status);
        HttpsFree(&Response);
        return UPD_ERROR;
    }

    UpdRelease Release;
    bool Parsed = UpdParseRelease((const char *)Response.Body, Response.Length, SUNRISE_UPDATE_ASSET, &Release);
    HttpsFree(&Response);
    if (!Parsed) {
        UpdLog("Could not read the latest release");
        return UPD_ERROR;
    }

    unsigned long Seq;
    if (!UpdParseBuildTag(Release.Tag, SUNRISE_UPDATE_BRANCH, &Seq)) {
        UpdLog("Latest release %s is not a " SUNRISE_UPDATE_BRANCH " build", Release.Tag);
        return UPD_CURRENT;
    }
    if (Seq <= CurrentSeq) {
        UpdLog("Up to date: latest release is %s", Release.Tag);
        return UPD_CURRENT;
    }
    UpdResult Result = UpdDownloadAsset(&Release, UserAgent, Package);
    if (Result == UPD_NEWER)
        Package->Seq = Seq;
    return Result;
}

UpdResult UpdDownloadAsset(const UpdRelease *Release, const char *UserAgent, UpdPackage *Package)
{
    memset(Package, 0, sizeof(*Package));
    if (!Release->HasAsset || !Release->HasDigest) {
        UpdLog("Release %s has no " SUNRISE_UPDATE_ASSET " with a SHA-256 digest", Release->Tag);
        return UPD_ERROR;
    }
    if (Release->AssetSize > MaxPackage) {
        UpdLog("Release %s: " SUNRISE_UPDATE_ASSET " is too large", Release->Tag);
        return UPD_ERROR;
    }

    UpdLog("Downloading %s", Release->Tag);
    HttpsResponse Response;
    if (!Download(Release->AssetUrl, UserAgent, "application/octet-stream", MaxPackage, &Response))
        return UPD_ERROR;
    if (Response.Status != 200) {
        UpdLog("Download of %s answered %d", Release->Tag, Response.Status);
        HttpsFree(&Response);
        return UPD_ERROR;
    }

    unsigned char Digest[32];
    br_sha256_context Sha;
    br_sha256_init(&Sha);
    br_sha256_update(&Sha, Response.Body, Response.Length);
    br_sha256_out(&Sha, Digest);
    bool Valid = memcmp(Digest, Release->Digest, sizeof(Digest)) == 0;
    if (!Valid)
        UpdLog("Download of %s does not match its SHA-256 digest", Release->Tag);
    if (Valid && Release->AssetSize && Response.Length != Release->AssetSize) {
        UpdLog("Download of %s has the wrong size", Release->Tag);
        Valid = false;
    }
    if (Valid && (Response.Length < 4 || memcmp(Response.Body, "XEX2", 4) != 0)) {
        UpdLog("Download of %s is not a XEX", Release->Tag);
        Valid = false;
    }
    if (!Valid) {
        HttpsFree(&Response);
        return UPD_ERROR;
    }

    memcpy(Package->Tag, Release->Tag, sizeof(Package->Tag));
    Package->Data = Response.Body;
    Package->Length = Response.Length;
    return UPD_NEWER;
}

void UpdFreePackage(UpdPackage *Package)
{
    UpdFree(Package->Data);
    memset(Package, 0, sizeof(*Package));
}
