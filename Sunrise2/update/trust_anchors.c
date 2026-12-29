/*
 * The updater's trust anchors. trust_anchors.h initializes unions with
 * designators, which C++ does not have, so it is compiled as C here.
 */
#include <bearssl.h>

#include "trust_anchors.h"

const br_x509_trust_anchor *SunriseTrustAnchors(size_t *Count)
{
    *Count = TAs_NUM;
    return TAs;
}
