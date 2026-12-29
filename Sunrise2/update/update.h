// Finds and downloads a newer release of the plugin from GitHub.

#ifndef SUNRISE_UPDATE_UPDATE_H
#define SUNRISE_UPDATE_UPDATE_H

#include <stddef.h>

// The repository whose latest release the updater reads.
#ifndef SUNRISE_UPDATE_REPOSITORY
#define SUNRISE_UPDATE_REPOSITORY "Blam-Network/sunrise_plugin"
#endif
// The branch whose builds the updater installs: release tags end in it.
#ifndef SUNRISE_UPDATE_BRANCH
#define SUNRISE_UPDATE_BRANCH "release"
#endif
// The release asset to install.
#ifndef SUNRISE_UPDATE_ASSET
#define SUNRISE_UPDATE_ASSET "Sunrise3.xex"
#endif

enum UpdResult {
    // A newer build was downloaded and verified.
    UPD_NEWER,
    // The latest release is this build, an older one, or not a release build.
    UPD_CURRENT,
    // The check failed (network, TLS, HTTP or a bad download); try later.
    UPD_ERROR,
};

struct UpdPackage {
    char Tag[128];
    unsigned long Seq;
    // The verified XEX, allocated with UpdAlloc; UpdFreePackage releases it.
    unsigned char *Data;
    size_t Length;
};

struct UpdRelease;

// Downloads Release's asset and checks it against the SHA-256 digest GitHub
// published, the size, and the XEX2 magic. Package->Seq is left 0.
UpdResult UpdDownloadAsset(const UpdRelease *Release, const char *UserAgent, UpdPackage *Package);

// Reads the latest release. If it is a build of SUNRISE_UPDATE_BRANCH with a
// seq above CurrentSeq, downloads its SUNRISE_UPDATE_ASSET and checks the
// SHA-256 digest GitHub published for it, its size and its XEX2 magic.
UpdResult UpdFetchNewer(unsigned long CurrentSeq, const char *UserAgent, UpdPackage *Package);

void UpdFreePackage(UpdPackage *Package);

#endif
