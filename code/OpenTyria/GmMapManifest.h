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
//   spawnpoints, first_entry_spawnpoints, resurrection_points:
//     [{"pos": [x, y, plane], "heading": n}]. A resurrection point may have
//     `map_object`: its shrine's map object that glows once a player came
//     within GM_COMBAT_SHRINE_RANGE (see GmCombat.c).
//   doors: [{"map_object": id, "plane": n}]: the path plane each door closes
//     until its map object opens (see GmDoor in GmMapsConfig.h). `OpenTyria
//     path MAP_ID 0 0 0 0 0 0 --planes` lists the planes. A door is a plane
//     of 6 trapezoids and the next one with 3 that only links to it. The
//     second one goes in `plane`. Written by hand.
//   first_entry_cinematic or entry_cinematic: {script (hex), texts,
//     duration_ms, end_position, end_direction, shown_map_id, start_ms,
//     then_transfer_to, camera_agent_id}
//   population: {npcs, gadgets, items, agents, map_objects, instance_manifest,
//     before_player}
//   story: the quests, mission objectives and dialogs (see GmStory.h). It's
//     written by hand and the mapper keeps it as it is.
//
// An agent of the population may have `ally` (true), `level` and
// `profession` ([primary, secondary]) for the messages an ally of the player
// gets before WORLD_CREATE_AGENT and `rotation` (radians) for the heading the
// official servers turn it to right after they create it. A gadget may have
// `chest` ({"h277": n, "drops": ["i3", {"item": "i4", "profession": 2}]}):
// it opens once per instance with GAME_SMSG 277 [gadget, h277] and drops
// those items of population.items for the player who opened it. A drop with
// `profession` is only for a player of that primary profession. When none
// is for the player's the chest drops those of the first profession it has. An NPC type may have `combat` ({health,
// attack_ms, damage: [min, max], xp, deaths, drops: [{item, count, owner,
// source}]}): how its agents fought and what they dropped in the trace (see
// GmNpcCombat in GmMapPopulation.h and GmCombat.c). A map object may have `agent`: the index of
// the agent it's sent right after. `before_player` is the number of agents
// created before the player (all of them when it's left out).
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
    // The `story` (see GmStory.h) and its JSON for GmMapManifest_Write.
    bool            has_story;
    GmStory         story;
    const char     *story_json;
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
