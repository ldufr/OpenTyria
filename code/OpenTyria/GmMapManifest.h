#pragma once

// A map manifest: everything the server needs to run a map, in one JSON file
// per map. It holds the map file, the spawn points, the intro played on a
// first entry and the agents the map starts with (see GmMapPopulation.h).
//
// The manifests in `data/maps/` are built into the executable (see
// GmMapManifests.h). A server uses `hosted/<map id>.json` in the app data
// folder in place of the built-in one when it exists. The mapper
// (code/mapper) writes the population from an official trace.
//
// The format (`"format": 1`):
//
//   map_id, name, map_file_id, is_explorable
//   spawnpoints, first_entry_spawnpoints: [{"pos": [x, y, plane], "heading": n}]
//   first_entry_cinematic: {script (hex), texts, duration_ms, end_position, end_direction}
//   population: {npcs, gadgets, items, agents, map_objects, instance_manifest}
//
// Numbers may be written as "0x..." strings. Encoded strings (names, texts)
// are arrays of their UTF-16 code units. A key that's left out has its default:
// 0, empty or "not sent". The fields have the names of the structs in
// GmMapPopulation.h, GmMapsConfig.h and GmCinematics.h.

#define GM_MAP_MANIFEST_FORMAT   1
// The largest manifest file a server reads.
#define GM_MAP_MANIFEST_MAX_SIZE (16 * 1024 * 1024)

typedef struct GmMapManifest {
    GmMapConfig     config;
    GmMapPopulation population;
    GmCinematic     cinematic;
    char            name[64];
    // Every allocation of the manifest (an stb_ds array).
    void          **allocs;
} GmMapManifest;

// Reads a manifest. On failure `error` says what's wrong and nothing has to be
// freed.
int  GmMapManifest_Parse(const char *json, size_t len, GmMapManifest **result, char *error, size_t error_size);
void GmMapManifest_Free(GmMapManifest *manifest);

// Appends the manifest as JSON to the stb_ds array `*out`.
void GmMapManifest_Write(char **out, const GmMapManifest *manifest);

// The manifest of `map_id` built into the executable.
bool GmMapManifest_GetEmbedded(uint32_t map_id, slice_uint8_t *result);
// The map ids of the built-in manifests.
size_t GmMapManifest_ListEmbedded(uint32_t *result, size_t max);

// `hosted/<map_id>.json` in the app data folder.
void GmMapManifest_HostedPath(uint32_t map_id, char *result, size_t size);

// The manifest a server uses for `map_id`: the hosted one when it exists and
// is valid, otherwise the built-in one. ERR_UNSUCCESSFUL when there's neither.
int  GmMapManifest_Load(uint32_t map_id, GmMapManifest **result);
