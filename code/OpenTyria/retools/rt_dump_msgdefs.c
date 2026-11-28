#pragma once

// Reads the message codecs from a running client
// and writes `msgdefs.c` (and `msgdefs.info`, the same file with the handler
// RVAs of the server messages).

enum {
    RT_TYPE_MSG_HEADER    = 1,
    RT_TYPE_AGENT_ID      = 2,
    RT_TYPE_FLOAT         = 3,
    RT_TYPE_VECT2         = 4,
    RT_TYPE_VECT3         = 5,
    RT_TYPE_BYTE          = 6,
    RT_TYPE_WORD          = 7,
    RT_TYPE_DWORD         = 8,
    RT_TYPE_BLOB          = 9,
    RT_TYPE_STRING_16     = 10,
    RT_TYPE_ARRAY_8       = 11,
    RT_TYPE_ARRAY_16      = 12,
    RT_TYPE_ARRAY_32      = 13,
    RT_TYPE_NESTED_STRUCT = 14,
};

#define RT_UINT32_SIZE 4

static const char *Rt_TypeName(int type)
{
    switch (type) {
    case RT_TYPE_MSG_HEADER:    return "TYPE_MSG_HEADER";
    case RT_TYPE_AGENT_ID:      return "TYPE_AGENT_ID";
    case RT_TYPE_FLOAT:         return "TYPE_FLOAT";
    case RT_TYPE_VECT2:         return "TYPE_VECT2";
    case RT_TYPE_VECT3:         return "TYPE_VECT3";
    case RT_TYPE_BYTE:          return "TYPE_BYTE";
    case RT_TYPE_WORD:          return "TYPE_WORD";
    case RT_TYPE_DWORD:         return "TYPE_DWORD";
    case RT_TYPE_BLOB:          return "TYPE_BLOB";
    case RT_TYPE_STRING_16:     return "TYPE_STRING_16";
    case RT_TYPE_ARRAY_8:       return "TYPE_ARRAY_8";
    case RT_TYPE_ARRAY_16:      return "TYPE_ARRAY_16";
    case RT_TYPE_ARRAY_32:      return "TYPE_ARRAY_32";
    case RT_TYPE_NESTED_STRUCT: return "TYPE_NESTED_STRUCT";
    default:                    return "TYPE_UNKNOWN";
    }
}

static uint32_t Rt_TypeSize(int type, uint32_t param)
{
    switch (type) {
    case RT_TYPE_MSG_HEADER:    return 2;
    case RT_TYPE_AGENT_ID:      return 4;
    case RT_TYPE_FLOAT:         return 4;
    case RT_TYPE_VECT2:         return 8;
    case RT_TYPE_VECT3:         return 12;
    case RT_TYPE_BYTE:          return 1;
    case RT_TYPE_WORD:          return 2;
    case RT_TYPE_DWORD:         return 4;
    case RT_TYPE_BLOB:          return param;
    case RT_TYPE_STRING_16:     return param * 2;
    case RT_TYPE_ARRAY_8:       return param * 1;
    case RT_TYPE_ARRAY_16:      return param * 2;
    case RT_TYPE_ARRAY_32:      return param * 4;
    case RT_TYPE_NESTED_STRUCT: return 0;
    default:                    return 0;
    }
}

static bool Rt_TypeHasPrefix(int type)
{
    switch (type) {
    case RT_TYPE_STRING_16:
    case RT_TYPE_ARRAY_8:
    case RT_TYPE_ARRAY_16:
    case RT_TYPE_ARRAY_32:
    case RT_TYPE_NESTED_STRUCT:
        return true;
    default:
        return false;
    }
}

typedef struct RtField {
    int      type;
    uint32_t param;
    uint32_t size;
} RtField;

static RtField Rt_MakeField(int type, uint32_t param)
{
    RtField field;
    field.type = type;
    field.param = param;
    field.size = (Rt_TypeHasPrefix(type) ? RT_UINT32_SIZE : 0) + Rt_TypeSize(type, param);
    return field;
}

typedef enum RtDecodeResult {
    RtDecode_Field,
    RtDecode_ArrayEnd,
    RtDecode_Error,
} RtDecodeResult;

// `Field.from_int`: decodes one field of the client's codec.
static RtDecodeResult Rt_FieldFromInt(uint32_t value, RtField *result)
{
    uint32_t type  = (value >> 0) & 0xF;
    uint32_t size  = (value >> 4) & 0xF;
    uint32_t count = (value >> 8) & 0xFFFF;

    switch (type) {
    case 0: *result = Rt_MakeField(RT_TYPE_AGENT_ID, 0); return RtDecode_Field;
    case 1: *result = Rt_MakeField(RT_TYPE_FLOAT, 0);    return RtDecode_Field;
    case 2: *result = Rt_MakeField(RT_TYPE_VECT2, 0);    return RtDecode_Field;
    case 3: *result = Rt_MakeField(RT_TYPE_VECT3, 0);    return RtDecode_Field;
    case 4:
    case 8:
        if (count == 1) { *result = Rt_MakeField(RT_TYPE_BYTE, 0);  return RtDecode_Field; }
        if (count == 2) { *result = Rt_MakeField(RT_TYPE_WORD, 0);  return RtDecode_Field; }
        if (count == 4) { *result = Rt_MakeField(RT_TYPE_DWORD, 0); return RtDecode_Field; }
        break;
    case 5:
    case 9:
        *result = Rt_MakeField(RT_TYPE_BLOB, count);
        return RtDecode_Field;
    case 6:
    case 10:
        return RtDecode_ArrayEnd;
    case 7:
        *result = Rt_MakeField(RT_TYPE_STRING_16, count);
        return RtDecode_Field;
    case 11:
        if (size == 0) { *result = Rt_MakeField(RT_TYPE_ARRAY_8, count);  return RtDecode_Field; }
        if (size == 1) { *result = Rt_MakeField(RT_TYPE_ARRAY_16, count); return RtDecode_Field; }
        if (size == 2) { *result = Rt_MakeField(RT_TYPE_ARRAY_32, count); return RtDecode_Field; }
        break;
    case 12:
        *result = Rt_MakeField(RT_TYPE_NESTED_STRUCT, count);
        return RtDecode_Field;
    default:
        break;
    }

    fprintf(stderr, "[ERROR] Unknow type '%" PRIu32 "' {size: %" PRIu32 ", count: %" PRIu32 "}\n", type, size, count);
    return RtDecode_Error;
}

typedef struct RtDesc {
    uint32_t  header;
    bool      has_handler;
    uint32_t  handler;
    RtField  *fields;          // stb_ds array
    bool      has_nested_struct;
    RtField  *nested_fields;   // stb_ds array
    uint32_t  size;
} RtDesc;

static void Rt_DescInit(RtDesc *desc, uint32_t header, bool has_handler, uint32_t handler)
{
    memset(desc, 0, sizeof(*desc));
    desc->header = header;
    desc->has_handler = has_handler;
    desc->handler = handler;
    RtField field = Rt_MakeField(RT_TYPE_MSG_HEADER, header);
    arrput(desc->fields, field);
    desc->size = field.size;
}

static void Rt_DescFree(RtDesc *desc)
{
    arrfree(desc->fields);
    arrfree(desc->nested_fields);
}

static size_t Rt_DescCountFields(const RtDesc *desc)
{
    return (size_t)arrlen(desc->fields) + (desc->has_nested_struct ? (size_t)arrlen(desc->nested_fields) : 0);
}

// `decode_msg_description`
static bool Rt_DecodeMsgDescription(RtDesc *desc, uint32_t msg_id, const uint32_t *gw_fields, size_t count, bool has_handler, uint32_t handler)
{
    assert(count > 0);
    Rt_DescInit(desc, msg_id, has_handler, handler);

    for (size_t idx = 1; idx < count; ++idx) {
        uint32_t value = gw_fields[idx];
        uint32_t raw_type = value & 15;
        if (12 < raw_type) {
            fprintf(stderr, "[ERROR] Type '%" PRIu32 "' out of range.\n", raw_type);
            return false;
        }

        RtField field;
        RtDecodeResult res = Rt_FieldFromInt(value, &field);
        if (res == RtDecode_Error)
            return false;
        if (res == RtDecode_ArrayEnd)
            continue;

        if (field.type != RT_TYPE_NESTED_STRUCT) {
            arrput(desc->fields, field);
            desc->size += field.size;
            continue;
        }

        // Every following field is part of the nested struct.
        uint32_t struct_size = 0;
        for (size_t jdx = idx + 1; jdx < count; ++jdx) {
            RtField nested;
            RtDecodeResult nres = Rt_FieldFromInt(gw_fields[jdx], &nested);
            if (nres == RtDecode_Error)
                return false;
            if (nres == RtDecode_ArrayEnd)
                continue;
            struct_size += nested.size;
            arrput(desc->nested_fields, nested);
        }

        desc->has_nested_struct = true;
        desc->size += field.size + struct_size * field.param;
        field.size += struct_size * field.param;
        arrput(desc->fields, field);
        break;
    }

    return true;
}

static void Rt_WriteFields(FILE *out, const RtField *fields, size_t count)
{
    fputs("    ", out);
    for (size_t idx = 0; idx < count; ++idx) {
        if (idx != 0)
            fputs(",\n    ", out);
        fprintf(out, "{%s, %" PRIu32 "}", Rt_TypeName(fields[idx].type), fields[idx].param);
    }
    fputs(",\n", out);
}

static void Rt_WriteDesc(FILE *out, const RtDesc *desc, uint32_t image_base, const char *prefix, bool include_rva)
{
    if (desc->has_handler && include_rva) {
        uint32_t handler = desc->handler ? desc->handler - image_base : 0;
        fprintf(out, "// Handler Rva: %08" PRIX32 "\n", handler);
    }

    fprintf(out, "MsgField %s_%04" PRIu32 "[%zu] = {\n", prefix, desc->header, Rt_DescCountFields(desc));
    Rt_WriteFields(out, desc->fields, (size_t)arrlen(desc->fields));
    if (desc->has_nested_struct)
        Rt_WriteFields(out, desc->nested_fields, (size_t)arrlen(desc->nested_fields));
    fputs("};\n", out);
}

static void Rt_WriteDescArray(FILE *out, const RtDesc *descs, const char *prefix)
{
    fprintf(out, "MsgFormat %s_FORMATS[%zu] = {\n", prefix, (size_t)arrlen(descs));
    fputs("// header | field_count | fields | max_size\n", out);
    for (size_t idx = 0; idx < (size_t)arrlen(descs); ++idx) {
        const RtDesc *desc = &descs[idx];
        char header_str[16], count_str[16];
        snprintf(header_str, sizeof(header_str), "%" PRIu32 ",", desc->header);
        snprintf(count_str, sizeof(count_str), "%zu,", Rt_DescCountFields(desc));
        fprintf(out, "    {%-4s %-3s %s_%04" PRIu32 ", %" PRIu32 "},\n", header_str, count_str, prefix, desc->header, desc->size);
    }
    fputs("};\n", out);
}

typedef struct RtMsgdefs {
    uint32_t  image_base;
    RtDesc   *ls_clt;
    RtDesc   *ls_srv;
    RtDesc   *gs_clt;
    RtDesc   *gs_srv;
} RtMsgdefs;

static void Rt_MsgdefsFree(RtMsgdefs *defs)
{
    RtDesc *lists[] = { defs->ls_clt, defs->ls_srv, defs->gs_clt, defs->gs_srv };
    for (size_t idx = 0; idx < ARRAY_SIZE(lists); ++idx) {
        for (size_t jdx = 0; jdx < (size_t)arrlen(lists[idx]); ++jdx)
            Rt_DescFree(&lists[idx][jdx]);
        arrfree(lists[idx]);
    }
}

// Reads `count` codecs at `codecs`, each `stride` bytes: `fields_addr, count`
// and, for server messages (stride 12), `handler`.
static bool Rt_ReadCodecs(RtProcess *proc, uint32_t codecs, uint32_t count, uint32_t stride, RtDesc **result)
{
    bool is_server = stride == 12;
    for (uint32_t id = 0; id < count; ++id) {
        uint32_t entry[3] = {0};
        if (!Rt_Read(proc, codecs + id * stride, entry, stride))
            return false;

        uint32_t fields_addr = entry[0];
        uint32_t field_count = entry[1];
        uint32_t handler = entry[2];

        RtDesc desc;
        if (field_count > 1) {
            if (field_count > 0x10000) {
                fprintf(stderr, "[ERROR] Message %" PRIu32 " has %" PRIu32 " fields\n", id, field_count);
                return false;
            }
            uint32_t *fields = malloc(field_count * sizeof(uint32_t));
            if (fields == NULL)
                return false;
            bool ok = Rt_Read(proc, fields_addr, fields, field_count * sizeof(uint32_t))
                && Rt_DecodeMsgDescription(&desc, id, fields, field_count, is_server, handler);
            free(fields);
            if (!ok) {
                Rt_DescFree(&desc);
                return false;
            }
        } else {
            Rt_DescInit(&desc, id, is_server, handler);
        }

        arrput(*result, desc);
    }
    return true;
}

static bool Rt_MsgdefsRead(RtMsgdefs *defs, RtProcess *proc)
{
    memset(defs, 0, sizeof(*defs));
    defs->image_base = proc->base;

    RtScanner scanner;
    if (!Rt_ScannerInit(&scanner, proc))
        return false;

    uint32_t addr;
    bool ok = Rt_ScannerFind(&scanner, "\x75\x04\x33\xC0\x5D\xC3\x8B\x41\x08\xA8\x01\x75", -0x6, &addr);
    Rt_ScannerFree(&scanner);
    if (!ok)
        return false;

    uint32_t gs_codecs, ls_codecs;
    if (!RT_READ(proc, addr, &addr)            // Address
        || !RT_READ(proc, addr, &addr)         // gs = *(GameServer **)Address
        || !RT_READ(proc, addr + 8, &gs_codecs) // gs->consts
        || !RT_READ(proc, gs_codecs + 12, &ls_codecs)) { // gs->consts->ls
        return false;
    }

    uint32_t gs_clt[3], gs_srv[3], ls_clt[3], ls_srv[3];
    if (!RT_READ(proc, gs_codecs + 28, &gs_clt) || !RT_READ(proc, gs_codecs + 44, &gs_srv)
        || !RT_READ(proc, ls_codecs + 28, &ls_clt) || !RT_READ(proc, ls_codecs + 44, &ls_srv)) {
        return false;
    }

    return Rt_ReadCodecs(proc, ls_clt[0], ls_clt[2], 8, &defs->ls_clt)   // AUTH_CLIENT
        && Rt_ReadCodecs(proc, ls_srv[0], ls_srv[2], 12, &defs->ls_srv)  // AUTH_SERVER
        && Rt_ReadCodecs(proc, gs_clt[0], gs_clt[2], 8, &defs->gs_clt)   // GAME_CLIENT
        && Rt_ReadCodecs(proc, gs_srv[0], gs_srv[2], 12, &defs->gs_srv); // GAME_SERVER
}

static bool Rt_MsgdefsWrite(const RtMsgdefs *defs, const char *path, bool include_rva)
{
    FILE *out = fopen(path, "wb");
    if (out == NULL) {
        fprintf(stderr, "[ERROR] Couldn't open '%s' for writing\n", path);
        return false;
    }

    // Blocks are separated by an empty line, like the Python '\n'.join().
    fputs("#pragma once\n", out);

    struct { const RtDesc *descs; const char *prefix; } lists[] = {
        { defs->ls_clt, "AUTH_CMSG" },
        { defs->ls_srv, "AUTH_SMSG" },
        { defs->gs_clt, "GAME_CMSG" },
        { defs->gs_srv, "GAME_SMSG" },
    };

    for (size_t idx = 0; idx < ARRAY_SIZE(lists); ++idx) {
        for (size_t jdx = 0; jdx < (size_t)arrlen(lists[idx].descs); ++jdx) {
            fputs("\n", out);
            Rt_WriteDesc(out, &lists[idx].descs[jdx], defs->image_base, lists[idx].prefix, include_rva);
        }
    }

    for (size_t idx = 0; idx < ARRAY_SIZE(lists); ++idx) {
        fputs("\n", out);
        Rt_WriteDescArray(out, lists[idx].descs, lists[idx].prefix);
    }

    bool ok = ferror(out) == 0;
    ok = (fclose(out) == 0) && ok;
    if (!ok)
        fprintf(stderr, "[ERROR] Failed to write '%s'\n", path);
    return ok;
}

static int RtDumpMsgdefs_Main(int argc, char **argv)
{
    RtProcArgs proc_args = { "Gw.exe", 0 };
    const char *out_dir = "code/OpenTyria";

    for (int idx = 1; idx < argc; ++idx) {
        int ret = Rt_ParseProcArg(&proc_args, argc, argv, &idx);
        if (ret < 0)
            return 1;
        if (ret > 0)
            continue;
        if (strcmp(argv[idx], "--out-dir") == 0 && idx + 1 < argc) {
            out_dir = argv[++idx];
        } else {
            fprintf(stderr, "usage: OpenTyria dump-msgdefs [--proc Gw.exe] [--pid PID] [--out-dir code/OpenTyria]\n");
            return 1;
        }
    }

    char file_packets[MAX_PATH], file_packets_bak[MAX_PATH], file_packets_info[MAX_PATH];
    snprintf(file_packets, sizeof(file_packets), "%s/msgdefs.c", out_dir);
    snprintf(file_packets_bak, sizeof(file_packets_bak), "%s/msgdefs.c.bak", out_dir);
    snprintf(file_packets_info, sizeof(file_packets_info), "%s/msgdefs.info", out_dir);

    RtProcess proc;
    if (!Rt_OpenProcess(&proc, proc_args.proc_name, proc_args.pid))
        return 1;

    // Read everything before touching the files, so a failure leaves them.
    RtMsgdefs defs;
    bool ok = Rt_MsgdefsRead(&defs, &proc);
    Rt_CloseProcess(&proc);
    if (!ok) {
        Rt_MsgdefsFree(&defs);
        return 1;
    }

    if (GetFileAttributesA(file_packets) != INVALID_FILE_ATTRIBUTES) {
        DeleteFileA(file_packets_bak);
        if (!MoveFileA(file_packets, file_packets_bak)) {
            Rt_PrintWin32Error("MoveFile(msgdefs.c -> msgdefs.c.bak)");
            Rt_MsgdefsFree(&defs);
            return 1;
        }
    }
    DeleteFileA(file_packets_info);

    printf("Writing '%s'\n", file_packets);
    ok = Rt_MsgdefsWrite(&defs, file_packets, false);
    printf("Writing '%s'\n", file_packets_info);
    ok = Rt_MsgdefsWrite(&defs, file_packets_info, true) && ok;

    Rt_MsgdefsFree(&defs);
    return ok ? 0 : 1;
}
