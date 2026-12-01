#pragma once

// How a server runs a map. It's read from the map's manifest (see
// GmMapManifest.h).

#define GM_MAP_CONFIG_MAX_SPAWNPOINTS 10
#define GM_MAP_CONFIG_MAX_DOORS       16

typedef struct GmSpawnPoint {
    GmPos     pos;
    // The direction the player faces in 1/256 of a turn counterclockwise
    // from +x. It's sent in INSTANCE_LOAD_SPAWN_POINT.
    uint8_t   heading;
    // A resurrection point only: the map object of its shrine (0 for none).
    // It glows (MANIPULATE_MAP_OBJECT [id, 1, 0]) once a player came near.
    uint16_t  map_object;
} GmSpawnPoint;

// A door of the map: its map object and the path plane it closes. A door of
// a map file is two path planes. The first one is the frame and the second
// one only links to the frame and is the way through. While the map object
// isn't open (see GameSrv_IsMapObjectOpen) the path finding doesn't enter
// that plane so nobody walks through the closed door.
typedef struct GmDoor {
    uint16_t  map_object;
    uint16_t  plane;
} GmDoor;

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
    // Where a dead player is resurrected: the closest one to where it died.
    // Falls back to `spawnpoints` when there's none.
    uint32_t     n_resurrection_points;
    GmSpawnPoint resurrection_points[GM_MAP_CONFIG_MAX_SPAWNPOINTS];
    uint32_t     n_doors;
    GmDoor       doors[GM_MAP_CONFIG_MAX_DOORS];
    // Played when a character enters the game for the first time here.
    const GmCinematic *first_entry_cinematic;
    // Played on every entry: a map that only plays a cinematic like 514 and
    // 556. A manifest has at most one of the two.
    const GmCinematic *entry_cinematic;
    // The NPCs and gadgets the map starts with and its instance manifest.
    const struct GmMapPopulation *population;
} GmMapConfig;
