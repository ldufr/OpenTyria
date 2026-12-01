#pragma once

// `gen-msgnames`: writes msgnames.h from opcodes.h. The output is committed so
// the build doesn't depend on running it. Run it when opcodes.h changes
// (test_msgnames fails when msgnames.h is out of date):
//
//   OpenTyria gen-msgnames -o code/OpenTyria/msgnames.h
//
// Lines look like:
//   #define AUTH_CMSG_HEARTBEAT   (AUTH_CMSG_MASK | 0x0000) // 0
// When two names share an id the last one wins like Rt_LoadMsgNames does.

#define GEN_MSGNAMES_DEFAULT_OPCODES "code/OpenTyria/opcodes.h"
#define GEN_MSGNAMES_MAX_ID          0x1000

typedef struct GenMsgNamesTable {
    const char *prefix;
    const char *var;
    char        names[GEN_MSGNAMES_MAX_ID][64];
} GenMsgNamesTable;

// The id after the `|` as in `0x0000)` or `0x0000)//`. Returns -1 when it
// isn't hexadecimal.
static long GenMsgNames_ParseId(const char *word)
{
    if (word[0] == '0' && (word[1] == 'x' || word[1] == 'X')) {
        word += 2;
    }
    long value = 0;
    for (; *word != '\0' && *word != ')'; ++word) {
        int digit;
        if ('0' <= *word && *word <= '9') {
            digit = *word - '0';
        } else if ('a' <= (*word | 0x20) && (*word | 0x20) <= 'f') {
            digit = (*word | 0x20) - 'a' + 10;
        } else {
            return -1;
        }
        value = value * 16 + digit;
        if (value >= GEN_MSGNAMES_MAX_ID) {
            return -1;
        }
    }
    return value;
}

static bool GenMsgNames_IsMask(const char *word)
{
    static const char *const masks[] = {
        "(AUTH_CMSG_MASK", "(AUTH_SMSG_MASK", "(GAME_CMSG_MASK", "(GAME_SMSG_MASK",
    };
    for (size_t idx = 0; idx < ARRAY_SIZE(masks); ++idx) {
        if (strcmp(word, masks[idx]) == 0) {
            return true;
        }
    }
    return false;
}

static int GenMsgNames_Load(const char *path, GenMsgNamesTable *tables, size_t n_tables)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "Couldn't open '%s'. Run from the repository root or pass the path to opcodes.h.\n", path);
        return 1;
    }

    char line[1024];
    while (fgets(line, sizeof(line), file) != NULL) {
        char *words[5];
        size_t count = 0;
        for (char *tok = strtok(line, " \t\r\n"); tok != NULL && count < ARRAY_SIZE(words); tok = strtok(NULL, " \t\r\n")) {
            words[count++] = tok;
        }
        if (count < 5 || strcmp(words[0], "#define") != 0 || !GenMsgNames_IsMask(words[2]) || strcmp(words[3], "|") != 0) {
            continue;
        }

        GenMsgNamesTable *table = NULL;
        for (size_t idx = 0; idx < n_tables; ++idx) {
            size_t len = strlen(tables[idx].prefix);
            if (strncmp(words[1], tables[idx].prefix, len) == 0 && words[1][len] == '_') {
                table = &tables[idx];
                break;
            }
        }
        long id = GenMsgNames_ParseId(words[4]);
        if (table == NULL || id < 0 || strlen(words[1]) >= sizeof(table->names[id])) {
            continue;
        }
        strcpy(table->names[id], words[1]);
    }

    fclose(file);
    return 0;
}

int GenMsgNames_Main(int argc, char **argv)
{
    const char *opcodes = GEN_MSGNAMES_DEFAULT_OPCODES;
    const char *output = NULL;
    bool has_opcodes = false;
    for (int idx = 1; idx < argc; ++idx) {
        if ((strcmp(argv[idx], "-o") == 0 || strcmp(argv[idx], "--output") == 0) && idx + 1 < argc) {
            output = argv[++idx];
        } else if (argv[idx][0] != '-' && !has_opcodes) {
            opcodes = argv[idx];
            has_opcodes = true;
        } else {
            fprintf(stderr, "Usage: OpenTyria gen-msgnames [OPCODES] [-o FILE]\n");
            return 2;
        }
    }

    static GenMsgNamesTable tables[] = {
        { "AUTH_CMSG", "MsgNames_AuthCmsg" },
        { "AUTH_SMSG", "MsgNames_AuthSmsg" },
        { "GAME_CMSG", "MsgNames_GameCmsg" },
        { "GAME_SMSG", "MsgNames_GameSmsg" },
    };
    if (GenMsgNames_Load(opcodes, tables, ARRAY_SIZE(tables)) != 0) {
        return 1;
    }

    FILE *out = output ? fopen(output, "wb") : stdout;
    if (out == NULL) {
        fprintf(stderr, "Couldn't write '%s'\n", output);
        return 1;
    }

    fprintf(out, "#pragma once\n\n");
    fprintf(out, "// Generated from opcodes.h by `OpenTyria gen-msgnames`. Don't edit.\n");
    for (size_t idx = 0; idx < ARRAY_SIZE(tables); ++idx) {
        GenMsgNamesTable *table = &tables[idx];
        fprintf(out, "\nstatic const char *const %s[%s_COUNT] = {\n", table->var, table->prefix);
        for (size_t id = 0; id < GEN_MSGNAMES_MAX_ID; ++id) {
            if (table->names[id][0] != '\0') {
                fprintf(out, "    [%zu] = \"%s\",\n", id, table->names[id]);
            }
        }
        fprintf(out, "};\n");
    }

    int ret = ferror(out) ? 1 : 0;
    if (output != NULL && fclose(out) != 0) {
        ret = 1;
    }
    if (ret != 0) {
        fprintf(stderr, "Couldn't write '%s'\n", output ? output : "stdout");
    }
    return ret;
}
