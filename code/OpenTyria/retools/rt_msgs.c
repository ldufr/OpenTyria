#pragma once

// Message names by id parsed from `opcodes.h` at runtime so the names stay in
// sync with the file without recompiling. Without the file the names built
// into the executable (msgnames.h) are used.

#define RT_MSG_MAX_ID 0x1000

typedef struct RtMsgNames {
    char *auth_cmsg[RT_MSG_MAX_ID];
    char *auth_smsg[RT_MSG_MAX_ID];
    char *game_cmsg[RT_MSG_MAX_ID];
    char *game_smsg[RT_MSG_MAX_ID];
} RtMsgNames;

static RtMsgNames rt_msg_names;

#define RT_DEFAULT_OPCODES_PATH "code/OpenTyria/opcodes.h"

static void Rt_CopyMsgNames(char **table, const char *const *names, size_t count)
{
    for (size_t idx = 0; idx < count && idx < RT_MSG_MAX_ID; ++idx) {
        if (names[idx] != NULL) {
            free(table[idx]);
            table[idx] = _strdup(names[idx]);
        }
    }
}

// The names of msgnames.h. They're as recent as the build.
static void Rt_LoadBuiltinMsgNames(void)
{
    Rt_CopyMsgNames(rt_msg_names.auth_cmsg, MsgNames_AuthCmsg, ARRAY_SIZE(MsgNames_AuthCmsg));
    Rt_CopyMsgNames(rt_msg_names.auth_smsg, MsgNames_AuthSmsg, ARRAY_SIZE(MsgNames_AuthSmsg));
    Rt_CopyMsgNames(rt_msg_names.game_cmsg, MsgNames_GameCmsg, ARRAY_SIZE(MsgNames_GameCmsg));
    Rt_CopyMsgNames(rt_msg_names.game_smsg, MsgNames_GameSmsg, ARRAY_SIZE(MsgNames_GameSmsg));
}

// Reads the names from `path`. When `path` is the default and the file isn't
// there (the tool doesn't run from the repository) the built-in names are
// used. NULL always uses them.
static bool Rt_LoadMsgNames(const char *path)
{
    if (path == NULL) {
        Rt_LoadBuiltinMsgNames();
        return true;
    }
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        if (strcmp(path, RT_DEFAULT_OPCODES_PATH) == 0) {
            printf("'%s' isn't in the current folder so the message names built into OpenTyria are used\n", path);
            Rt_LoadBuiltinMsgNames();
            return true;
        }
        fprintf(stderr, "[ERROR] Couldn't open '%s'\n", path);
        return false;
    }

    char line[1024];
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strncmp(line, "#define", 7) != 0)
            continue;

        // Lines look like:
        // #define AUTH_CMSG_HEARTBEAT   (AUTH_CMSG_MASK | 0x0000) // 0
        char *words[8];
        size_t count = 0;
        for (char *tok = strtok(line, " \t\r\n"); tok != NULL; tok = strtok(NULL, " \t\r\n")) {
            if (count == ARRAY_SIZE(words)) {
                ++count;
                break;
            }
            words[count++] = tok;
        }
        if (count != 7)
            continue;

        unsigned long msg_id = strtoul(words[4], NULL, 16);
        if (msg_id >= RT_MSG_MAX_ID)
            continue;

        const char *name = words[1];
        char **table;
        if (strncmp(name, "AUTH_CMSG_", 10) == 0)
            table = rt_msg_names.auth_cmsg;
        else if (strncmp(name, "AUTH_SMSG_", 10) == 0)
            table = rt_msg_names.auth_smsg;
        else if (strncmp(name, "GAME_CMSG_", 10) == 0)
            table = rt_msg_names.game_cmsg;
        else if (strncmp(name, "GAME_SMSG_", 10) == 0)
            table = rt_msg_names.game_smsg;
        else
            continue;

        free(table[msg_id]);
        table[msg_id] = _strdup(name);
    }

    fclose(file);
    return true;
}

static const char *Rt_MsgName(char **table, uint32_t msg_id)
{
    if (msg_id < RT_MSG_MAX_ID && table[msg_id] != NULL)
        return table[msg_id];
    return NULL;
}
