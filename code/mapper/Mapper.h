#pragma once

// The mapper records what the official servers send about each map while the
// user plays with the unmodified client and saves it as map manifests (see
// docs/maps.md). This header is what the GUI front ends see. It only uses
// standard C types so the GTK front end can be built as its own translation
// unit like the launcher's (the unity build uses `-fshort-wchar`).
//
// A background thread does everything: it waits for Gw.exe, starts the tracer
// (`Mapper trace`, run with the game's Proton on Linux), follows the trace it
// writes, sorts the messages by map and saves the files of every map at regular
// intervals. The GUI polls Mapper_GetSnapshot from a timer.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// How often the files of a map with new data are saved.
#define MAPPER_SAVE_INTERVAL_MS 30000

typedef enum MapperTracerState {
    // Attaching is turned off.
    MapperTracer_Off,
    // No Gw.exe is running yet.
    MapperTracer_Waiting,
    MapperTracer_Starting,
    MapperTracer_Attached,
    // The tracer couldn't attach. It's tried again later unless the reason
    // can't go away (a patched client for example).
    MapperTracer_Failed,
} MapperTracerState;

typedef enum MapperNeedKind {
    // The map id isn't in MapIdDefs (GmMaps.h). OpenTyria refuses it until
    // it's added there.
    MapperNeed_AddMapId,
    // The map was entered without the messages sent while it loads.
    MapperNeed_Map,
    // An NPC with a quest marker the player hasn't talked to.
    MapperNeed_QuestGiver,
    // A merchant whose window opened without its stock.
    MapperNeed_Merchant,
    // An NPC that can be talked to (not hostile) that the player hasn't.
    MapperNeed_Npc,
    // A dialog choice the player hasn't picked yet.
    MapperNeed_DialogChoice,
    // A gadget whose model wasn't declared.
    MapperNeed_GadgetModel,
    // A weapon of an NPC whose item wasn't sent.
    MapperNeed_Item,
    // A cinematic that was skipped every time it played.
    MapperNeed_Cinematic,
} MapperNeedKind;

#define MAPPER_NEED_KINDS (MapperNeed_Cinematic + 1)

// Something the manifest of a map still misses.
typedef struct MapperNeed {
    MapperNeedKind kind;
    char           text[256];
    bool           has_pos;
    float          x;
    float          y;
    // From the player's last known position or a negative number when either
    // is unknown.
    float          distance;
    // Which way to walk from the player to get there: "N", "NE", "E" and so on
    // or "Here" when it's close. Empty when the distance is unknown.
    char           direction[8];
} MapperNeed;

#define MAPPER_MAX_NEEDS 200

// Something the player did that the mapper follows, for example talking to an
// NPC or picking a dialog choice.
typedef struct MapperAction {
    char     text[200];
    // It got something the map still needed: a row of the list went away.
    bool     needed;
    uint32_t map_id;
    int64_t  seconds_ago;
} MapperAction;

#define MAPPER_MAX_ACTIONS 5

// The largest map id: MAP_UPDATE_CURRENT holds it in a word.
#define MAPPER_MAX_MAP_ID 0xFFFF

// One of the maps OpenTyria knows (MapIdDefs in GmMaps.h). Every one of them
// is listed, recorded or not.
typedef struct MapperMapInfo {
    uint32_t   map_id;
    // The name of the built-in manifest or the MapId's split in words, for
    // example "Ascalon City Pre Searing". "No name" for an id GmMaps.h has no
    // name for.
    char       name[96];
    bool       current;
    // Its id is in MapIdDefs (GmMaps.h). OpenTyria can't host a map that isn't
    // so the mapper asks for it to be added (MapperNeed_AddMapId).
    bool       known;
    // Something was recorded on it in this or an earlier session. The other
    // fields are 0 when it wasn't.
    bool       recorded;
    // The visits recorded over every session.
    uint32_t   visits;
    uint32_t   npc_types;
    // NPCs and gadgets.
    uint32_t   agents;
    uint32_t   gadget_models;
    uint32_t   items;
    uint32_t   map_objects;
    bool       has_instance_manifest;
    bool       has_spawn_point;
    // The file of Gw.dat with the map (its walkable area for the window's map)
    // or 0 when it isn't known: from the spawn point the server sent or the
    // map's manifest.
    uint32_t   map_file_id;
    // NPCs whose window opened as a merchant or trader and how many of them
    // showed their stock.
    uint32_t   merchants;
    uint32_t   merchants_with_stock;
    // NPCs whose dialog was seen and the different dialogs seen.
    uint32_t   dialog_npcs;
    uint32_t   dialogs;
    uint32_t   quest_givers;
    // The different cinematics seen.
    uint32_t   cinematics;
    // The quests the server told about on the map.
    uint32_t   quests;
    // The NPCs that walked, fought or died, how many of them were engaged in
    // a fight and died, and the items they dropped.
    uint32_t   mobs;
    uint32_t   engaged;
    uint32_t   deaths;
    uint32_t   drops;
    // Agents created during play close to the player (kept out of the
    // population).
    uint32_t   spawned;
    uint32_t   spawn_points;
    // The different skills used on it (see MapperSkills.c).
    uint32_t   skills;
    // The different ways the player left the map.
    uint32_t   exits;
    uint32_t   object_changes;
    uint32_t   gadgets_used;
    // Seconds since the last save and since something new was found or -1.
    int64_t    seconds_since_save;
    int64_t    seconds_since_new;
    // Why the last save failed or empty.
    char       error[256];
    // What it still needs. See MapperSnapshot.needs.
    uint32_t   n_needs;
} MapperMapInfo;

// More than the maps of GmMaps.h.
#define MAPPER_MAX_MAPS 1024

typedef struct MapperSnapshot {
    // Incremented whenever something in the snapshot changes.
    uint64_t          version;
    MapperTracerState tracer;
    // What the tracer does or why it failed.
    char              tracer_text[512];
    bool              auto_attach;
    // 0 when the client isn't on a map yet.
    uint32_t          current_map;
    // Between INSTANCE_LOAD_HEAD and the map id.
    bool              loading;
    // A line about what's going on, for example "Loading map 148".
    char              activity[256];
    // The trace being read.
    char              trace_path[1024];
    // Where the files of every map are saved: `mapper` in the app data folder.
    char              output_dir[1024];
    uint64_t          messages;
    // Where the player is on the current map. `player_pos_live` when it's read
    // from the client's memory (see `--player-pos` in rt_trace_packets.c).
    // Otherwise it's where the player last clicked to walk to or the NPC it
    // last talked to.
    bool              has_player_pos;
    bool              player_pos_live;
    float             player_x;
    float             player_y;
    // The last things the player did with the most recent first.
    uint32_t          n_actions;
    MapperAction      actions[MAPPER_MAX_ACTIONS];
    // What `needs_map` still needs, sorted by kind then with the nearest
    // first. Only the current map has distances.
    uint32_t          needs_map;
    uint32_t          n_needs;
    MapperNeed        needs[MAPPER_MAX_NEEDS];
    // Every known map by map id.
    uint32_t          n_maps;
    MapperMapInfo     maps[MAPPER_MAX_MAPS];
} MapperSnapshot;

// What was recorded of a skill over every map (see MapperSkills.c), the best
// first. The stats of every skill are in Gw.exe but what its use and its
// effect send is only known from a recording.
typedef enum MapperSkillStatus {
    MapperSkill_NotRecorded,
    // The player asked for it and the server refused it every time.
    MapperSkill_Refused,
    // Only its effect on the player was seen.
    MapperSkill_EffectSeen,
    MapperSkill_NpcUsed,
    MapperSkill_PlayerUsed,
} MapperSkillStatus;

typedef struct MapperSkillInfo {
    uint32_t          skill_id;
    char              name[64];
    // The profession (0 for none, 10 for the Dervish) and the skill type of
    // Gw.exe's table (Mapper_ProfessionName and Mapper_SkillTypeName).
    uint32_t          profession;
    uint32_t          type;
    MapperSkillStatus status;
    uint32_t          player_uses;
    uint32_t          refused;
    uint32_t          npc_uses;
    uint32_t          effects;
    // The maps it was recorded on.
    uint32_t          maps;
} MapperSkillInfo;

// More than the 3499 skills of Gw.exe of 2026.
#define MAPPER_MAX_SKILLS 4096

typedef struct MapperSkillSnapshot {
    // Incremented whenever the list changes.
    uint64_t        version;
    // Why there's no list or empty.
    char            error[256];
    uint32_t        n_skills;
    MapperSkillInfo skills[MAPPER_MAX_SKILLS];
} MapperSkillSnapshot;

// North is +y in the game's coordinates. The direction of the needs and the
// window's map both follow it.
#define MAPPER_NORTH_IS_POSITIVE_Y 1

// A walkable trapezoid of a map: its top and bottom edges are horizontal.
typedef struct MapperTrap {
    float    yt;
    float    yb;
    float    xtl;
    float    xtr;
    float    xbl;
    float    xbr;
    uint32_t plane;
} MapperTrap;

// The walkable area of a map file read from Gw.dat.
typedef struct MapperShape {
    uint32_t          map_file_id;
    // Why it couldn't be read or empty.
    char              error[256];
    uint32_t          n_traps;
    const MapperTrap *traps;
    uint32_t          n_planes;
    float             min_x;
    float             min_y;
    float             max_x;
    float             max_y;
} MapperShape;

// The walkable area of `map_file_id` or NULL while the background thread reads
// it (call again later). A shape that couldn't be read has an `error`. The
// shapes stay valid until the program ends.
const MapperShape* Mapper_GetShape(uint32_t map_file_id);

// How the window's map is shown: the point of the game at the middle of the
// view and the pixels per game unit.
typedef struct MapperView {
    float center_x;
    float center_y;
    float scale;
} MapperView;

static inline void MapperView_ToScreen(const MapperView *view, float width, float height, float x, float y, float *sx, float *sy)
{
    float north = MAPPER_NORTH_IS_POSITIVE_Y ? 1.0f : -1.0f;
    *sx = width / 2 + (x - view->center_x) * view->scale;
    *sy = height / 2 - north * (y - view->center_y) * view->scale;
}

static inline void MapperView_ToGame(const MapperView *view, float width, float height, float sx, float sy, float *x, float *y)
{
    float north = MAPPER_NORTH_IS_POSITIVE_Y ? 1.0f : -1.0f;
    *x = view->center_x + (sx - width / 2) / view->scale;
    *y = view->center_y - north * (sy - height / 2) / view->scale;
}

// Zooms by `factor` keeping the point under (sx, sy) where it is.
static inline void MapperView_Zoom(MapperView *view, float width, float height, float sx, float sy, float factor)
{
    float x, y;
    MapperView_ToGame(view, width, height, sx, sy, &x, &y);
    view->scale *= factor;
    view->center_x = x - (x - view->center_x) / factor;
    view->center_y = y - (y - view->center_y) / factor;
}

// Fits the view on what `snap` still needs on `info` and the player when it's
// there. A map file often holds a whole region so the walkable area of
// `shape` is only used when there's nothing else.
void Mapper_FitView(const MapperSnapshot *snap, const MapperMapInfo *info, const MapperShape *shape,
    float width, float height, MapperView *view);
// The color of the dots of `kind` on the window's map as 0xRRGGBB.
uint32_t Mapper_NeedKindColor(MapperNeedKind kind);
// The index of the need of `snap` drawn nearest to (sx, sy) within `radius`
// pixels or -1.
int Mapper_NeedAt(const MapperSnapshot *snap, const MapperView *view, float width, float height,
    float sx, float sy, float radius);

// Starts the background thread. Attaches as soon as Gw.exe runs when
// `auto_attach` is true.
int  Mapper_Start(bool auto_attach);
// Saves every map with new data and stops the tracer then the thread.
void Mapper_Stop(void);

void Mapper_SetAutoAttach(bool enabled);
// Stops the tracer. It's started again when auto attach is on and Gw.exe runs.
void Mapper_Detach(void);
// Saves every map with new data right away.
void Mapper_SaveNow(void);

// Copies the latest state with what `needs_map` still needs (0 for the
// current map). `snapshot` is large so keep it on the heap.
void Mapper_GetSnapshot(MapperSnapshot *snapshot, uint32_t needs_map);

const char* Mapper_NeedKindName(MapperNeedKind kind);
// Copies the skill list when its version isn't `snapshot->version`. Returns
// whether it did.
bool Mapper_GetSkills(MapperSkillSnapshot *snapshot);
const char* Mapper_SkillStatusName(MapperSkillStatus status);
// A skill of a profession and not its PvP copy (the name ends with "(PvP)").
bool Mapper_IsPlayerSkill(const MapperSkillInfo *info);
const char* Mapper_ProfessionName(uint32_t profession);
const char* Mapper_SkillTypeName(uint32_t type);
const char* Mapper_TracerStateName(MapperTracerState state);
// Opens the output folder in the file manager.
void Mapper_OpenOutputDir(void);
