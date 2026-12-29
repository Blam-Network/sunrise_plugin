// A small HTTPS client: one GET per connection over BearSSL (TLS 1.2), with
// the certificate chain checked against trust_anchors.h.

#ifndef SUNRISE_UPDATE_HTTPS_H
#define SUNRISE_UPDATE_HTTPS_H

#include <stddef.h>

struct HttpsResponse {
    // The HTTP status code.
    int Status;
    // The Location header, empty if there was none.
    char Location[1024];
    // The body, decoded from chunks if it was chunked, followed by a NUL.
    // Allocated with UpdAlloc; HttpsFree releases it.
    unsigned char *Body;
    size_t Length;
};

// GETs an https:// URL (no port, no user information). Returns false on a
// network, TLS or HTTP error, or if the body would be longer than MaxBody;
// Response is then empty. Any complete response returns true, whatever its
// status: check Status. Redirects are not followed.
bool HttpsGet(const char *Url, const char *UserAgent, const char *Accept, size_t MaxBody,
    HttpsResponse *Response);

void HttpsFree(HttpsResponse *Response);

#endif
