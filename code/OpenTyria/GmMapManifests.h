#pragma once

// Every map manifest in `data/maps/`. They're built into the executable so
// it doesn't need the repository to run. To add one:
//   1. Add `data/maps/<map id>.json` (see GmMapManifest.h).
//   2. Add a line for it below.
//   3. Add a line for it to win32/OpenTyria.rc with the ID 2000 + map id.
// The unit tests fail if a file in `data/maps/` is missing from either list.
//
// X(map id)
#define GM_MAP_MANIFESTS(X) \
    X(55)                   \
    X(90)                   \
    X(148)                  \
    X(194)                  \
    X(449)                  \
    X(474)                  \
    X(490)                  \
    X(514)                  \
    X(544)                  \
    X(556)                  \
    X(558)

// The Windows resource ID of a manifest (see win32/OpenTyria.rc).
#define GM_MAP_MANIFEST_RES_BASE 2000

// The folder `.incbin` reads the manifests from on Linux. The Makefile passes
// its absolute path. This default works when building from the repository root.
#ifndef GM_MAP_MANIFESTS_SRC_DIR
# define GM_MAP_MANIFESTS_SRC_DIR "data/maps"
#endif
