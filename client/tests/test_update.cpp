// SPDX-License-Identifier: GPL-3.0-or-later
// Picking the newest release out of GitHub's list. No network.
#include "Releases.h"

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            ++g_failures;                                                 \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                 \
    } while (0)

int main()
{
    CHECK(releaseVersion("v0.3.0") == QVersionNumber(0, 3, 0));
    CHECK(releaseVersion("v0.10.0") > releaseVersion("v0.9.9"));
    CHECK(releaseVersion("v0.4.0-rc1").isNull() && releaseVersion("nightly").isNull() && releaseVersion("").isNull());

    const QByteArray list = R"([
        {"tag_name":"v0.3.0","draft":false,"prerelease":true,"assets":[{"name":"CouchSync-0.3.0-win64.zip"}]},
        {"tag_name":"v0.10.0","draft":false,"prerelease":true,"assets":[{"name":"SHA256SUMS.txt"},{"name":"CouchSync-0.10.0-win64.zip"}]},
        {"tag_name":"v0.9.0","draft":false,"prerelease":true,"assets":[{"name":"CouchSync-0.9.0-win64.zip"}]},
        {"tag_name":"v0.11.0","draft":false,"prerelease":true,"assets":[]},
        {"tag_name":"v0.12.0","draft":true,"prerelease":true,"assets":[{"name":"CouchSync-0.12.0-win64.zip"}]}
    ])";
    CHECK(newestRelease(list) == QVersionNumber(0, 10, 0));
    CHECK(newestRelease("[]").isNull());
    CHECK(newestRelease(R"({"message":"API rate limit exceeded"})").isNull());
    CHECK(newestRelease("<html>").isNull());

    std::printf(g_failures ? "%d FAILED\n" : "ok\n", g_failures);
    return g_failures ? 1 : 0;
}
