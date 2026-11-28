#pragma once

// How a server runs a map. It's read from the map's manifest (see
// GmMapManifest.h).

#define GM_MAP_CONFIG_MAX_SPAWNPOINTS 10

typedef struct GmSpawnPoint {
    GmPos     pos;
    // The direction the player faces in 1/256 of a turn counterclockwise
    // from +x. It's sent in INSTANCE_LOAD_SPAWN_POINT.
    uint8_t   heading;
} GmSpawnPoint;

typedef struct GmMapConfig {
    MapId        map_id;
    uint32_t     map_file_id;
    // Sent in INSTANCE_LOAD_INFO. The client doesn't let players drop items
    // on the ground when it's 0.
    bool         is_explorable;
    uint32_t     n_spawnpoints;
    GmSpawnPoint spawnpoints[GM_MAP_CONFIG_MAX_SPAWNPOINTS];
    // Where a character enters the game for the first time. Falls back to
    // `spawnpoints` when there's none.
    uint32_t     n_first_entry_spawnpoints;
    GmSpawnPoint first_entry_spawnpoints[GM_MAP_CONFIG_MAX_SPAWNPOINTS];
    // Played when a character enters the game for the first time here.
    const GmCinematic *first_entry_cinematic;
    // The NPCs and gadgets the map starts with and its instance manifest.
    const struct GmMapPopulation *population;
} GmMapConfig;
