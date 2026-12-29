// Reads GitHub's "latest release" JSON and Bungie-style build tags.

#ifndef SUNRISE_UPDATE_RELEASE_H
#define SUNRISE_UPDATE_RELEASE_H

#include <stddef.h>

struct UpdRelease {
    char Tag[128];
    // The asset the caller asked for, if the release has it.
    bool HasAsset;
    char AssetUrl[1024];
    unsigned long AssetSize;
    // The asset's "sha256:<hex>" digest, which GitHub computes on upload.
    bool HasDigest;
    unsigned char Digest[32];
};

// Parses the body of GET /repos/{owner}/{repo}/releases/latest and finds the
// asset named AssetName. Returns false if the JSON is malformed or has no
// tag_name.
bool UpdParseRelease(const char *Json, size_t Length, const char *AssetName, UpdRelease *Release);

// Whether Tag is a build string of Branch, {seq}.{yy}.{mm}.{dd}.{hhmm}.{branch}
// with a five-digit seq; if so, stores seq.
bool UpdParseBuildTag(const char *Tag, const char *Branch, unsigned long *Seq);

#endif
