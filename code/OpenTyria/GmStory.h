#pragma once

// The story of a map: its quests, its mission objectives and what its NPCs
// say and do when the player talks to them. It's the `story` of the map's
// manifest (see GmMapManifest.h) and is written by hand from what the mapper
// recorded (`<map id>.npcs.json`, `.quests.json` and `quests/`). Every NPC
// follows the character's quest log so a relog or another visit gets the
// dialogs of where the character is in the story.
//
//   story: {
//     quests: [{quest_id, flags, log_flags, category, name, giver, map_id,
//               description, objectives, stages: [stage]}],
//     objectives: [{id, type, text, infobox}],
//     on_enter: [action],
//     on_talk: [action],
//     on_item: [{on, agent, model_id, do: [action]}],
//     on_death: [{on, agent, npc_id, do: [action]}],
//     flags: [name],
//     scripts: [{name, repeat_from, steps: [{after_ms, when, do, retry_ms, else}]}],
//     npcs: [{npc_id, agent, markers: [{when, marker}], dialogs: [dialog]}]
//   }
//
// A quest is at stage 0 when it's added. A stage has an optional `chat` (a
// server line sent first), `name`
// (QUEST_UPDATE_NAME), `marker` ({pos, plane, map_id}), `description` and
// `objectives` (QUEST_DESCRIPTION) and `complete` (true when the quest only
// waits for its reward: message 77 then QUEST_DESCRIPTION in place of
// QUEST_UPDATE_NAME then QUEST_UPDATE_MARKER). A stage leaves out what doesn't
// change. A position may be ["inf", "inf"]. A marker with `agent` (an index of
// population.agents) is where that agent is when the marker is sent: the
// official servers put the last marker of quest 675 on 490 where Kormir was
// when the last mob died ((7798, -8258) and (7077, -9672) in two traces).
//
// A `quest_stage` of a script or of `on_enter` sends the markers of the NPCs
// it changes after the stage's messages (Kormir's reward marker 4 when quest
// 675 reaches stage 4).
//
// A quest with `restart_on_enter` starts over when the character enters its
// map with the quest active: the tutorial of 490 after a relog. The official
// servers send the quest log as it was then QUEST_REMOVE before
// INSTANCE_LOAD_FINISH and the map's objectives start over (`on_enter` runs
// again) so the giver gives the quest again from stage 0. The skills, items
// and experience it gave are kept.
//
// A stage's `open` lists the map objects (doors) of the map it opens with the
// quest's messages: MANIPULATE_MAP_OBJECT [id, 16, 2] then
// MANIPULATE_MAP_OBJECT2 [id, 0, 1]. They stay open for the instance. A
// player who enters the map with the quest at or past the stage gets them
// open in place of the manifest's state.
//
// `when` is a list of conditions that must all hold: {quest, state, stage}
// with `state` "absent" (never added), "active" or "completed". `stage` (only
// with "active") is the stage the quest must be at and `min_stage` the lowest.
// {flag} holds when the player's flag is set and {flag, set: false} when it
// isn't.
//
// `flags` names the flags of the map. A player's flags start cleared each
// time it enters the map and aren't kept in the database. They follow where
// the player is in a script (Kormir's lines on 490 for example) that the
// quest log doesn't say.
//
// A script is a list of steps. `script` starts it for the player: each step
// runs its actions `after_ms` after the step before it (the first after the
// action). Starting a script that runs already starts it again. A step with
// `when` runs only when it holds. When it doesn't the script stops or, with
// `retry_ms`, the step runs `else` and tries again `retry_ms` later. After
// its last step a script with `repeat_from` goes on with that step.
//
// `on_talk` runs when the player talks to any NPC before its dialog.
//
// `on_item` runs when the player opens a chest (`on` "open", `agent` the
// chest's index in population.agents), picks up an item (`on` "pickup") or
// equips one (`on` "equip") with the item's `model_id`. A hook without
// `agent` or `model_id` is for every chest or item. Every hook that matches
// runs in order.
//
// `on_death` runs when a mob the player (or its party) killed dies (`on`
// "death") or when its body is removed 45 s later (`on` "removed"). `agent`
// is the mob's index in population.agents and `npc_id` its NPC type. A hook
// without either is for every mob. On 490 the official servers opened door 3
// when the body of the first mob (agent 14) was removed.
//
// The hints come at least GM_STORY_HINT_SPACING_MS apart (19 s on 490): a
// hint that comes too soon waits for the ones before it. A hint with `when`
// is left out when it doesn't hold at the time it's sent.
//
// A dialog answers the talk (`dialog_id` 0) or a choice. The first one whose
// `dialog_id` and `when` match is used. It runs its `do` then shows `body`
// with its `buttons` or says `speech` in a bubble. A dialog without either
// closes the window. A choice no dialog answers closes it too. Then the NPC's
// marker is sent, `after` runs, the NPC turns to the player and
// `after_turn` runs.
//
// An NPC entry without `agent` is used by every agent of the NPC. With
// `agent` (the index of an agent of population.agents) it's only used by that
// agent and comes before the entry without it (the two agents of NPC 4860 on
// 490 say different things).
//
// An action is one of:
//   {"mission_stream_start": true}  MISSION_STREAM_START
//   {"objective_add": id}           MISSION_OBJECTIVE_ADD and the infobox
//   {"objective_complete": id}      MISSION_OBJECTIVE_COMPLETE
//   {"quest_add": id}               QUEST_ADD at stage 0
//   {"quest_stage": [id, stage]}    the messages of the stage
//   {"quest_complete": id}          QUEST_REMOVE and the quest is completed
//   {"quest_reward": id, "xp": n}   the reward of the completed quest: the
//                                   experience, the levels it reaches, the
//                                   second QUEST_REMOVE and message 74 (see
//                                   GmLevel.c)
//   {"chat": text}                  a server line in the chat
//   {"show_map": id}                MAP_UPDATE_CURRENT and message 434
//   {"transfer": id}                the transfer to the map once the dialog
//                                   is closed
//   {"script": name}                starts the script
//   {"flag_set": name}              sets the flag then sends the markers of
//   {"flag_clear": name}            the NPCs that changed
//   {"open": id}                    opens the map object (a door) like the
//                                   `open` of a stage
//   {"skill": id, "slot": n, "profession": p}
//                                   the character learns the skill and gets
//                                   it in slot n (0 to 7) of its skill bar:
//                                   SKILL_WINDOW_COUNT, SKILLBAR_UPDATE_SKILL
//                                   and message 28. Only a character of
//                                   profession p does (0 or no `profession`
//                                   for every one). It's saved.
//   {"kill_player": true}           the player dies like in a fight (Kormir's
//                                   demonstration of the shrines on 490 at
//                                   03:20:55) and comes back at a shrine
//
// The actions of an agent act on `agent` (an index of population.agents) or
// on the NPC of the dialog without it:
//   {"prop": [id, value]}           AGENT_PROPERTY_UPDATE_INT
//   {"line": text, "type": n}       AGENT_DISPLAY_DIALOG with the agent's name
//                                   (`type` is 1 when the text names the
//                                   player on 490)
//   {"speech": text}                AGENT_UPDATE_SPEECH_BUBBLE
//   {"npc_chat": text}              CHAT_MESSAGE_CORE then CHAT_MESSAGE_NPC
//   {"npc_name": text}              AGENT_UPDATE_NPC_NAME. The official
//                                   servers send it before the client has
//                                   the agent too.
//   {"move": [x, y, plane]}         the agent walks there on the map's paths
//                                   (AGENT_MOVE_TO_POINT for each waypoint).
//                                   `plane` (the official destination plane)
//                                   puts it on a bridge rather than under it.
//                                   Without it the plane is guessed.
//   {"rotate": radians}             AGENT_UPDATE_ROTATION
//   {"stop": true}                  AGENT_STOP_MOVING: the agent stops where
//                                   it is and an ally comes back there after
//                                   a fight
//
//   {"hint": {id, texts: [3 texts], values: [5 numbers], when}}
//                                   message 122, a tutorial hint
//   {"unk146": [dword, dword, word]}
//                                   message 146. 490 sends it every 10 s
//                                   while 4916 waits for the chest's item
//                                   (a pointer on the screen?)
//
// `on_enter` runs when the character enters the map and has none of its
// objectives yet. Otherwise its objectives are sent again as they were.
//
// A `marker` is the value of agent property 11 (5 has a quest to give, 3 is
// the one to talk to, 4 has a reward). The first match is used and none
// clears it (property 12). It replaces the properties 11 and 12 of the
// manifest's agents of that NPC.

#define GM_STORY_MAX_BUTTONS 8

typedef enum GmQuestState {
    GmQuestState_Absent,
    GmQuestState_Active,
    GmQuestState_Completed,
} GmQuestState;

typedef struct GmStoryText {
    const uint16_t *text;
    uint32_t        len;
} GmStoryText;

typedef struct GmQuestMarker {
    Vec2f    pos;
    uint16_t plane;
    uint16_t map_id;
    // The marker is where the agent `agent` of population.agents is when
    // it's sent. `pos` is used when the agent isn't there.
    bool     has_agent;
    uint32_t agent;
} GmQuestMarker;

typedef struct GmQuestStage {
    // The chat line sent first ("quest updated").
    GmStoryText   chat;
    GmStoryText   name;
    bool          has_marker;
    GmQuestMarker marker;
    GmStoryText   description;
    GmStoryText   objectives;
    bool          complete;
    // The map objects the stage opens.
    const uint16_t *open;
    uint32_t        n_open;
} GmQuestStage;

typedef struct GmQuestDef {
    uint32_t      quest_id;
    // The flags of QUEST_ADD and those of QUEST_GENERAL_INFO (40 and 42 on
    // 490).
    uint32_t      flags;
    uint32_t      log_flags;
    GmStoryText   category;
    GmStoryText   name;
    GmStoryText   giver;
    uint16_t      map_id;
    // QUEST_DESCRIPTION until a stage changes it.
    GmStoryText   description;
    GmStoryText   objectives;
    // The marker until a stage changes it.
    GmQuestMarker marker;
    const GmQuestStage *stages;
    uint32_t      n_stages;
    // The quest starts over when the character enters its map again (see
    // `restart_on_enter`).
    bool          restart_on_enter;
} GmQuestDef;

typedef struct GmObjectiveDef {
    uint32_t    id;
    uint32_t    type;
    GmStoryText text;
    // The flags of MISSION_INFOBOX_ADD (1 for the first objective of 490).
    uint32_t    infobox;
} GmObjectiveDef;

typedef struct GmStoryCond {
    // The index of the flag in `GmStory.flags` or -1 for a quest condition.
    int32_t      flag;
    bool         flag_set;
    uint32_t     quest_id;
    GmQuestState state;
    // -1 when any stage will do.
    int32_t      stage;
    int32_t      min_stage;
} GmStoryCond;

typedef enum GmStoryActionType {
    GmStoryAction_MissionStreamStart,
    GmStoryAction_ObjectiveAdd,
    GmStoryAction_ObjectiveComplete,
    GmStoryAction_QuestAdd,
    GmStoryAction_QuestStage,
    GmStoryAction_QuestComplete,
    GmStoryAction_Chat,
    GmStoryAction_ShowMap,
    GmStoryAction_Transfer,
    GmStoryAction_Script,
    GmStoryAction_FlagSet,
    GmStoryAction_FlagClear,
    GmStoryAction_Prop,
    GmStoryAction_Line,
    GmStoryAction_Speech,
    GmStoryAction_NpcChat,
    GmStoryAction_NpcName,
    GmStoryAction_Move,
    GmStoryAction_Rotate,
    GmStoryAction_Hint,
    GmStoryAction_Unk146,
    GmStoryAction_Open,
    GmStoryAction_Skill,
    GmStoryAction_KillPlayer,
    GmStoryAction_QuestReward,
    GmStoryAction_Stop,
} GmStoryActionType;

#define GM_STORY_HINT_SPACING_MS 19000

typedef struct GmStoryHint {
    uint32_t           id;
    GmStoryText        texts[3];
    uint32_t           values[5];
    const GmStoryCond *when;
    uint32_t           n_when;
} GmStoryHint;

typedef struct GmStoryAction {
    GmStoryActionType type;
    // The quest, objective, map, script or flag (an index for the last two),
    // the property of `prop` or the first number of `unk146`.
    uint32_t          id;
    // The stage or the third number of `unk146`.
    uint32_t          stage;
    GmStoryText       text;
    // The index in population.agents of the agent it acts on or -1 for the
    // NPC of the dialog.
    int32_t           agent;
    // The property's value, the `type` of a line, the second number of
    // `unk146` or the `xp` of `quest_reward`.
    uint32_t          value;
    Vec2f             pos;
    // The plane of `move` or -1.
    int32_t           plane;
    // The profession of `skill` (0 for any). Its slot is `stage`.
    uint32_t          profession;
    float             rotation;
    const GmStoryHint *hint;
} GmStoryAction;

typedef struct GmStoryStep {
    uint32_t             after_ms;
    const struct GmStoryCond *when;
    uint32_t             n_when;
    const GmStoryAction *actions;
    uint32_t             n_actions;
    // 0 when the script stops if `when` doesn't hold.
    uint32_t             retry_ms;
    const GmStoryAction *else_actions;
    uint32_t             n_else;
} GmStoryStep;

typedef struct GmStoryScript {
    const char        *name;
    const GmStoryStep *steps;
    uint32_t           n_steps;
    // The step it goes on with after the last one or -1.
    int32_t            repeat_from;
} GmStoryScript;

typedef struct GmDialogButton {
    uint8_t     icon;
    uint32_t    dialog_id;
    uint32_t    skill_id;
    GmStoryText label;
} GmDialogButton;

typedef struct GmStoryDialog {
    uint32_t             dialog_id;
    const GmStoryCond   *when;
    uint32_t             n_when;
    const GmStoryAction *actions;
    uint32_t             n_actions;
    const GmStoryAction *after;
    uint32_t             n_after;
    const GmStoryAction *after_turn;
    uint32_t             n_after_turn;
    GmStoryText          body;
    GmDialogButton       buttons[GM_STORY_MAX_BUTTONS];
    uint32_t             n_buttons;
    GmStoryText          speech;
} GmStoryDialog;

typedef enum GmStoryItemEvent {
    GmStoryItem_Open,
    GmStoryItem_Pickup,
    GmStoryItem_Equip,
} GmStoryItemEvent;

typedef struct GmStoryItemHook {
    GmStoryItemEvent     event;
    // -1 for any chest.
    int32_t              agent;
    bool                 has_model_id;
    uint32_t             model_id;
    const GmStoryAction *actions;
    uint32_t             n_actions;
} GmStoryItemHook;

typedef enum GmStoryDeathEvent {
    GmStoryDeath_Death,
    GmStoryDeath_Removed,
} GmStoryDeathEvent;

typedef struct GmStoryDeathHook {
    GmStoryDeathEvent    event;
    // The index in population.agents of the mob or -1 for any agent of
    // `npc_id` (0 for any NPC).
    int32_t              agent;
    uint32_t             npc_id;
    const GmStoryAction *actions;
    uint32_t             n_actions;
} GmStoryDeathHook;

typedef struct GmStoryMarker {
    const GmStoryCond *when;
    uint32_t           n_when;
    uint32_t           marker;
} GmStoryMarker;

typedef struct GmStoryNpc {
    uint32_t             npc_id;
    // The index in population.agents of the only agent it's for or -1.
    int32_t              agent;
    const GmStoryMarker *markers;
    uint32_t             n_markers;
    const GmStoryDialog *dialogs;
    uint32_t             n_dialogs;
} GmStoryNpc;

typedef struct GmStory {
    const GmQuestDef     *quests;
    uint32_t              n_quests;
    const GmObjectiveDef *objectives;
    uint32_t              n_objectives;
    const GmStoryAction  *on_enter;
    uint32_t              n_on_enter;
    const GmStoryAction  *on_talk;
    uint32_t              n_on_talk;
    const GmStoryItemHook *on_item;
    uint32_t              n_on_item;
    const GmStoryDeathHook *on_death;
    uint32_t              n_on_death;
    // At most GM_STORY_MAX_FLAGS.
    const char          **flags;
    uint32_t              n_flags;
    const GmStoryScript  *scripts;
    uint32_t              n_scripts;
    const GmStoryNpc     *npcs;
    uint32_t              n_npcs;
} GmStory;

#define GM_STORY_MAX_FLAGS 64

// A script that runs for a player: the step it's at and the frame time in ms
// the step runs at.
typedef struct GmStoryRun {
    uint32_t script;
    uint32_t step;
    int64_t  due_ms;
} GmStoryRun;

// A quest of a character's log. `map_id` is the map whose manifest has the
// quest.
typedef struct GmQuestEntry {
    uint32_t quest_id;
    uint16_t map_id;
    uint32_t stage;
    bool     completed;
} GmQuestEntry;

typedef struct GmObjectiveEntry {
    uint32_t objective_id;
    bool     completed;
} GmObjectiveEntry;

const GmQuestDef*     GmStory_FindQuest(const GmStory *story, uint32_t quest_id);
const GmObjectiveDef* GmStory_FindObjective(const GmStory *story, uint32_t objective_id);
const GmStoryNpc*     GmStory_FindNpc(const GmStory *story, uint32_t npc_id);
// The entry of an agent: the one for the agent (`agent_idx` in
// population.agents) or the one of its NPC.
const GmStoryNpc*     GmStory_FindAgentNpc(const GmStory *story, uint32_t npc_id, int32_t agent_idx);

// The state of `quest_id` in the log (an stb_ds array) and its entry or NULL.
GmQuestState GmStory_QuestState(const GmQuestEntry *log, uint32_t quest_id, const GmQuestEntry **entry);
bool         GmStory_CondsHold(const GmStoryCond *when, uint32_t n_when, const GmQuestEntry *log, uint64_t flags);
// The marker of the NPC for the log (0 for none).
uint32_t     GmStory_NpcMarker(const GmStoryNpc *npc, const GmQuestEntry *log, uint64_t flags);
// The dialog that answers `dialog_id` or NULL.
const GmStoryDialog* GmStory_FindDialog(const GmStoryNpc *npc, uint32_t dialog_id, const GmQuestEntry *log, uint64_t flags);
// What a quest shows at `stage`: every stage up to it overrides the quest.
void GmStory_QuestAtStage(const GmQuestDef *quest, uint32_t stage, GmQuestMarker *marker, GmStoryText *description, GmStoryText *objectives);
