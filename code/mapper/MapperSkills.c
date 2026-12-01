#pragma once

// The skills used on a map. Saved in `<map id>.skills.json` and added up over
// every map in the window's skill list and by `Mapper skills`.
//
// The stats of a skill are in Gw.exe (see GmSkills.c) but not the messages
// its use and its effect send. Those are only known from a recording so the
// list says what was recorded for each skill:
//
//   The player's use   USE_SKILL or USE_ATTACK_SKILL then SKILL_ACTIVATE for
//                      the player (or the swing of its attack skill,
//                      AGENT_PROPERTY_UPDATE_INT_TARGET [50, player, target,
//                      skill]). A use the server refused got
//                      SKILL_INTERUPTED in place of SKILL_ACTIVATE.
//   An NPC's use       Property 60 (a cast) or 48 (an instant skill) [prop,
//                      agent, skill] or the property 50 of an attack skill
//                      for an agent that isn't the player.
//   An effect          EFFECT_APPLIED [player, skill, ..]: someone used the
//                      skill on the player.

// The players' messages and the server's.
#define MAPPER_CMSG_USE_ATTACK_SKILL 39
#define MAPPER_CMSG_USE_SKILL        70
#define MAPPER_SMSG_EFFECT_APPLIED   66
#define MAPPER_SMSG_PROPERTY_INT     159
#define MAPPER_SMSG_PROPERTY_TARGET  160
#define MAPPER_SMSG_SKILL_REFUSED    226
#define MAPPER_SMSG_SKILL_ACTIVATE   228

typedef struct MapperSkillUse {
    uint32_t skill_id;
    // The uses the player asked for, those the server did and those it
    // refused.
    uint32_t player_asked;
    uint32_t player_uses;
    uint32_t refused;
    uint32_t npc_uses;
    uint32_t effects;
    // The maps it was recorded on in a list added up over several maps.
    uint32_t maps;
} MapperSkillUse;

typedef struct MapperSkills {
    // Sorted by skill id. An stb_ds array.
    MapperSkillUse *list;
    uint64_t        changes;
    // The skill of the player's last SKILL_ACTIVATE so the swing of its
    // attack skill that follows isn't counted again.
    uint32_t        last_activate;
} MapperSkills;

static void MapperSkills_Free(MapperSkills *skills)
{
    stbds_arrfree(skills->list);
    memset(skills, 0, sizeof(*skills));
}

static MapperSkillUse* MapperSkills_Get(MapperSkillUse **list, uint32_t skill_id)
{
    size_t idx = 0;
    while (idx < stbds_arrlenu(*list) && (*list)[idx].skill_id < skill_id) {
        ++idx;
    }
    if (idx == stbds_arrlenu(*list) || (*list)[idx].skill_id != skill_id) {
        MapperSkillUse use = {0};
        use.skill_id = skill_id;
        stbds_arrins(*list, idx, use);
    }
    return &(*list)[idx];
}

// Adds the uses of `from` to `*to`.
static void MapperSkills_Merge(MapperSkillUse **to, const MapperSkillUse *from)
{
    for (size_t idx = 0; idx < stbds_arrlenu(from); ++idx) {
        MapperSkillUse *use = MapperSkills_Get(to, from[idx].skill_id);
        use->player_asked += from[idx].player_asked;
        use->player_uses += from[idx].player_uses;
        use->refused += from[idx].refused;
        use->npc_uses += from[idx].npc_uses;
        use->effects += from[idx].effects;
        ++use->maps;
    }
}

static MapperSkillUse* MapperSkills_Copy(const MapperSkillUse *list)
{
    MapperSkillUse *copy = NULL;
    if (stbds_arrlenu(list) != 0) {
        stbds_arrsetlen(copy, stbds_arrlenu(list));
        memcpy(copy, list, stbds_arrlenu(list) * sizeof(*list));
    }
    return copy;
}

static bool MapperSkills_IsSkill(uint32_t skill_id)
{
    return skill_id != 0 && skill_id < 0xFFFF;
}

// A message of the client or the server. `player_agent` is the player's agent
// or -1 when it isn't known yet.
static void MapperSkills_Feed(MapperSkills *skills, bool from_client, int64_t header, const GenPopFields *v, int64_t player_agent)
{
    MapperSkillUse *use = NULL;
    if (from_client) {
        if ((header == MAPPER_CMSG_USE_SKILL || header == MAPPER_CMSG_USE_ATTACK_SKILL) && 1 <= v->n &&
            MapperSkills_IsSkill(GenPop_U32(v, 0)))
        {
            ++MapperSkills_Get(&skills->list, GenPop_U32(v, 0))->player_asked;
            ++skills->changes;
        }
        return;
    }
    switch (header) {
    case MAPPER_SMSG_SKILL_ACTIVATE:
    case MAPPER_SMSG_SKILL_REFUSED:
        if (2 <= v->n && GenPop_Int(v, 0) == player_agent && MapperSkills_IsSkill(GenPop_U32(v, 1))) {
            use = MapperSkills_Get(&skills->list, GenPop_U32(v, 1));
            if (header == MAPPER_SMSG_SKILL_ACTIVATE) {
                ++use->player_uses;
                skills->last_activate = use->skill_id;
            } else {
                ++use->refused;
            }
        }
        break;
    case MAPPER_SMSG_PROPERTY_INT:
        if (3 <= v->n && (GenPop_FieldIs(v, 0, 60) || GenPop_FieldIs(v, 0, 48)) && GenPop_Int(v, 1) != player_agent &&
            MapperSkills_IsSkill(GenPop_U32(v, 2)))
        {
            use = MapperSkills_Get(&skills->list, GenPop_U32(v, 2));
            ++use->npc_uses;
        }
        break;
    case MAPPER_SMSG_PROPERTY_TARGET:
        // The swing of an attack skill. The player's may come after a
        // SKILL_ACTIVATE that already counted it.
        if (4 <= v->n && GenPop_FieldIs(v, 0, 50) && MapperSkills_IsSkill(GenPop_U32(v, 3))) {
            uint32_t skill_id = GenPop_U32(v, 3);
            if (GenPop_Int(v, 1) != player_agent) {
                use = MapperSkills_Get(&skills->list, skill_id);
                ++use->npc_uses;
            } else if (skills->last_activate != skill_id) {
                use = MapperSkills_Get(&skills->list, skill_id);
                ++use->player_uses;
            }
            if (GenPop_Int(v, 1) == player_agent) {
                skills->last_activate = 0;
            }
        }
        break;
    case MAPPER_SMSG_EFFECT_APPLIED:
        if (2 <= v->n && MapperSkills_IsSkill(GenPop_U32(v, 1))) {
            use = MapperSkills_Get(&skills->list, GenPop_U32(v, 1));
            ++use->effects;
        }
        break;
    }
    if (use != NULL) {
        ++skills->changes;
    }
}

static MapperSkillStatus MapperSkills_Status(const MapperSkillUse *use)
{
    if (use == NULL) {
        return MapperSkill_NotRecorded;
    }
    if (use->player_uses != 0) {
        return MapperSkill_PlayerUsed;
    }
    if (use->npc_uses != 0) {
        return MapperSkill_NpcUsed;
    }
    if (use->effects != 0) {
        return MapperSkill_EffectSeen;
    }
    if (use->refused != 0 || use->player_asked != 0) {
        return MapperSkill_Refused;
    }
    return MapperSkill_NotRecorded;
}

const char* Mapper_SkillStatusName(MapperSkillStatus status)
{
    switch (status) {
    case MapperSkill_PlayerUsed:  return "Used by the player";
    case MapperSkill_NpcUsed:     return "Used by an NPC";
    case MapperSkill_EffectSeen:  return "Its effect was seen";
    case MapperSkill_Refused:     return "Refused";
    default:                      return "Not recorded";
    }
}

const char* Mapper_ProfessionName(uint32_t profession)
{
    static const char *const names[] = {
        "None", "Warrior", "Ranger", "Monk", "Necromancer", "Mesmer", "Elementalist", "Assassin", "Ritualist",
        "Paragon", "Dervish",
    };
    return profession < ARRAY_SIZE(names) ? names[profession] : "Unknown";
}

// The skill types of GWCA (SkillType) plus 1 like the table holds them.
const char* Mapper_SkillTypeName(uint32_t type)
{
    static const char *const names[] = {
        "Unknown", "Bounty", "Scroll", "Stance", "Hex", "Spell", "Enchantment", "Signet", "Condition", "Well",
        "Skill", "Ward", "Glyph", "Title", "Attack", "Shout", "Skill", "Passive", "Environmental", "Preparation",
        "Pet attack", "Trap", "Ritual", "Environmental trap", "Item spell", "Weapon spell", "Form", "Chant",
        "Echo", "Disguise",
    };
    return type < ARRAY_SIZE(names) ? names[type] : "Unknown";
}

// The English name of a skill (to free) or NULL. The name is a string id
// that's encoded like the server's texts.
static char* MapperSkills_Name(const GmSkill *skill)
{
    uint32_t value = skill->name_id;
    if (value == 0) {
        return NULL;
    }
    uint16_t words[4];
    size_t n = 0;
    uint16_t rev[4];
    rev[n++] = (uint16_t)(0x100 + value % 0x7F00);
    value /= 0x7F00;
    while (value != 0 && n < ARRAY_SIZE(rev)) {
        rev[n++] = (uint16_t)(0x8100 + value % 0x7F00);
        value /= 0x7F00;
    }
    for (size_t idx = 0; idx < n; ++idx) {
        words[idx] = rev[n - 1 - idx];
    }
    return MapperText_Decode(words, n);
}

bool Mapper_IsPlayerSkill(const MapperSkillInfo *info)
{
    size_t len = strlen(info->name);
    bool pvp = 5 <= len && strcmp(info->name + len - 5, "(PvP)") == 0;
    return 1 <= info->profession && info->profession <= 10 && !pvp;
}

static void MapperSkills_WriteUse(char **out, const MapperSkillUse *use)
{
    Json_Appendf(out, "\"player_asked\": %u, \"player_uses\": %u, \"refused\": %u, \"npc_uses\": %u, \"effects\": %u",
        use->player_asked, use->player_uses, use->refused, use->npc_uses, use->effects);
}

static bool MapperSkills_LoadTable(char *error, size_t size);

// `<map id>.skills.json`. The names come from Gw.exe and Gw.dat.
static void MapperSkills_Write(char **out, const MapperSkills *skills, uint32_t map_id)
{
    MapperSkills_LoadTable(NULL, 0);
    Json_Appendf(out, "{\n  \"format\": 1,\n  \"map_id\": %u,\n  \"skills\": [", (unsigned)map_id);
    for (size_t idx = 0; idx < stbds_arrlenu(skills->list); ++idx) {
        const MapperSkillUse *use = &skills->list[idx];
        Json_Appendf(out, "%s\n    {\"skill_id\": %u", idx ? "," : "", use->skill_id);
        const GmSkill *skill = GmSkills_Get(use->skill_id);
        MapperText_AppendOwned(out, " ", "name_text", skill != NULL ? MapperSkills_Name(skill) : NULL);
        Json_Appendf(out, ", \"status\": \"%s\", ", Mapper_SkillStatusName(MapperSkills_Status(use)));
        MapperSkills_WriteUse(out, use);
        stbds_arrput(*out, '}');
    }
    Json_Appendf(out, "%s]\n}\n", stbds_arrlenu(skills->list) ? "\n  " : "");
}

// The skill table of Gw.exe for the names and the stats. Read once.
static bool MapperSkills_LoadTable(char *error, size_t size)
{
    static bool tried, loaded;
    if (!tried) {
        tried = true;
        char dir[LAUNCHER_PATH_MAX];
        if (g_MapperText.game_dir[0] != 0) {
            stbsp_snprintf(dir, sizeof(dir), "%s", g_MapperText.game_dir);
        } else {
            Mapper_FindGameDir(dir, sizeof(dir));
        }
        loaded = dir[0] != 0 && GmSkills_LoadFromExe(dir);
    }
    if (!loaded && error != NULL) {
        stbsp_snprintf(error, (int)size, "The skills of Gw.exe couldn't be read. Pick the Guild Wars folder in the OpenTyria launcher.");
    }
    return loaded;
}

// Every skill of the table with what was recorded of it in `uses` (sorted by
// skill id and added up with MapperSkills_Merge). `snap->version` is kept.
static void MapperSkills_BuildSnapshot(MapperSkillSnapshot *snap, const MapperSkillUse *uses)
{
    static MapperSkillInfo *names;
    static size_t n_names;
    snap->error[0] = 0;
    snap->n_skills = 0;
    if (!MapperSkills_LoadTable(snap->error, sizeof(snap->error))) {
        return;
    }
    // The names only once: they come from Gw.dat.
    if (names == NULL) {
        for (uint32_t skill_id = 1; skill_id < MAPPER_MAX_SKILLS; ++skill_id) {
            const GmSkill *skill = GmSkills_Get(skill_id);
            if (skill == NULL) {
                continue;
            }
            MapperSkillInfo info = {0};
            info.skill_id = skill_id;
            info.profession = skill->profession;
            info.type = skill->type;
            char *name = MapperSkills_Name(skill);
            stbsp_snprintf(info.name, sizeof(info.name), "%s", name != NULL ? name : "No name");
            free(name);
            stbds_arrput(names, info);
        }
        n_names = stbds_arrlenu(names);
    }
    size_t next = 0;
    for (size_t idx = 0; idx < n_names && snap->n_skills < MAPPER_MAX_SKILLS; ++idx) {
        MapperSkillInfo info = names[idx];
        while (next < stbds_arrlenu(uses) && uses[next].skill_id < info.skill_id) {
            ++next;
        }
        const MapperSkillUse *use = next < stbds_arrlenu(uses) && uses[next].skill_id == info.skill_id ? &uses[next] : NULL;
        info.status = MapperSkills_Status(use);
        if (use != NULL) {
            info.player_uses = use->player_uses;
            info.refused = use->refused;
            info.npc_uses = use->npc_uses;
            info.effects = use->effects;
            info.maps = use->maps;
        }
        snap->skills[snap->n_skills++] = info;
    }
}
