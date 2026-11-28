#pragma once

// Patches a Guild Wars executable so it talks to OpenTyria:
// - Replaces the Diffie-Hellman parameters (generator, prime, server public
//   key) with the server's (see DhmKeys.c).
// - Skips the "already running" check done with `CreateMutexA` and renames the
//   mutex, so the patched client can run next to an official one.
// - Shows the login message of the server it connects to on the EULA screen
//   instead of the user agreement (see LoginMessageHook.S).

typedef struct PeSection {
    char     name[9];
    uint32_t virtual_address;
    uint32_t virtual_size;
    uint32_t raw_size;
    uint32_t raw_offset;
} PeSection;

typedef struct PeImage {
    const uint8_t *data;
    size_t         size;
    uint64_t       image_base;
    size_t         file_header;
    size_t         optional_header;
    size_t         section_table;
    size_t         data_directories;
    uint32_t       data_directory_count;
    uint32_t       section_alignment;
    uint32_t       file_alignment;
    uint32_t       size_of_headers;
    uint32_t       size_of_image;
    PeSection      sections[96];
    size_t         section_count;
} PeImage;

static bool Pe_Read16(const PeImage *pe, size_t offset, uint16_t *result)
{
    if (pe->size < 2 || pe->size - 2 < offset)
        return false;
    *result = (uint16_t)(pe->data[offset] | (pe->data[offset + 1] << 8));
    return true;
}

static bool Pe_Read32(const PeImage *pe, size_t offset, uint32_t *result)
{
    if (pe->size < 4 || pe->size - 4 < offset)
        return false;
    *result = (uint32_t)pe->data[offset] |
              ((uint32_t)pe->data[offset + 1] << 8) |
              ((uint32_t)pe->data[offset + 2] << 16) |
              ((uint32_t)pe->data[offset + 3] << 24);
    return true;
}

static bool Pe_Read64(const PeImage *pe, size_t offset, uint64_t *result)
{
    uint32_t lo, hi;
    if (!Pe_Read32(pe, offset, &lo) || !Pe_Read32(pe, offset + 4, &hi))
        return false;
    *result = ((uint64_t)hi << 32) | lo;
    return true;
}

static int Pe_Parse(PeImage *pe, const uint8_t *data, size_t size)
{
    memset(pe, 0, sizeof(*pe));
    pe->data = data;
    pe->size = size;

    uint16_t mz;
    uint32_t pe_offset, signature;
    if (!Pe_Read16(pe, 0, &mz) || mz != 0x5A4D ||
        !Pe_Read32(pe, 0x3C, &pe_offset) ||
        !Pe_Read32(pe, pe_offset, &signature) || signature != 0x00004550) {
        log_error("Not a PE executable");
        return ERR_UNSUCCESSFUL;
    }

    size_t file_header = (size_t)pe_offset + 4;
    uint16_t section_count, optional_header_size, magic;
    if (!Pe_Read16(pe, file_header + 2, &section_count) ||
        !Pe_Read16(pe, file_header + 16, &optional_header_size)) {
        log_error("Truncated PE file header");
        return ERR_UNSUCCESSFUL;
    }

    size_t optional_header = file_header + 20;
    if (!Pe_Read16(pe, optional_header, &magic)) {
        log_error("Truncated PE optional header");
        return ERR_UNSUCCESSFUL;
    }

    if (magic == 0x10B) {
        uint32_t base;
        if (!Pe_Read32(pe, optional_header + 28, &base)) {
            return ERR_UNSUCCESSFUL;
        }
        pe->image_base = base;
        pe->data_directories = optional_header + 96;
    } else if (magic == 0x20B) {
        if (!Pe_Read64(pe, optional_header + 24, &pe->image_base)) {
            return ERR_UNSUCCESSFUL;
        }
        pe->data_directories = optional_header + 112;
    } else {
        log_error("Unknown PE optional header magic 0x%X", magic);
        return ERR_UNSUCCESSFUL;
    }

    if (ARRAY_SIZE(pe->sections) < section_count) {
        log_error("Too many PE sections (%u)", section_count);
        return ERR_UNSUCCESSFUL;
    }

    if (!Pe_Read32(pe, optional_header + 32, &pe->section_alignment) ||
        !Pe_Read32(pe, optional_header + 36, &pe->file_alignment) ||
        !Pe_Read32(pe, optional_header + 56, &pe->size_of_image) ||
        !Pe_Read32(pe, optional_header + 60, &pe->size_of_headers) ||
        !Pe_Read32(pe, pe->data_directories - 4, &pe->data_directory_count)) {
        log_error("Truncated PE optional header");
        return ERR_UNSUCCESSFUL;
    }

    size_t section_table = optional_header + optional_header_size;
    pe->file_header = file_header;
    pe->optional_header = optional_header;
    pe->section_table = section_table;
    for (uint16_t idx = 0; idx < section_count; ++idx) {
        size_t entry = section_table + ((size_t)idx * 40);
        PeSection *section = &pe->sections[idx];
        if (pe->size < entry + 40) {
            log_error("Truncated PE section table");
            return ERR_UNSUCCESSFUL;
        }
        memcpy(section->name, pe->data + entry, 8);
        section->name[8] = 0;
        Pe_Read32(pe, entry + 8, &section->virtual_size);
        Pe_Read32(pe, entry + 12, &section->virtual_address);
        Pe_Read32(pe, entry + 16, &section->raw_size);
        Pe_Read32(pe, entry + 20, &section->raw_offset);
    }
    pe->section_count = section_count;

    return 0;
}

static const PeSection* Pe_FindSection(const PeImage *pe, const char *name)
{
    for (size_t idx = 0; idx < pe->section_count; ++idx) {
        if (strstr(pe->sections[idx].name, name) != NULL) {
            return &pe->sections[idx];
        }
    }
    return NULL;
}

// Raw bytes of a section, clamped to the file like `pefile`'s `get_data`.
static void Pe_SectionData(const PeImage *pe, const PeSection *section, const uint8_t **data, size_t *size)
{
    size_t offset = section->raw_offset;
    size_t length = section->raw_size;
    if (pe->size < offset) {
        offset = pe->size;
    }
    if (pe->size - offset < length) {
        length = pe->size - offset;
    }
    *data = pe->data + offset;
    *size = length;
}

static bool Pe_RvaToOffset(const PeImage *pe, uint64_t rva, size_t *result)
{
    for (size_t idx = 0; idx < pe->section_count; ++idx) {
        const PeSection *section = &pe->sections[idx];
        uint32_t span = section->virtual_size > section->raw_size ? section->virtual_size : section->raw_size;
        if (section->virtual_address <= rva && rva < (uint64_t)section->virtual_address + span) {
            uint64_t offset = rva - section->virtual_address + section->raw_offset;
            if (pe->size <= offset) {
                return false;
            }
            *result = (size_t)offset;
            return true;
        }
    }
    return false;
}

static ptrdiff_t PatchGw_Find(const uint8_t *data, size_t size, const void *pattern, size_t pattern_size)
{
    if (size < pattern_size) {
        return -1;
    }
    for (size_t idx = 0; idx <= size - pattern_size; ++idx) {
        if (memcmp(data + idx, pattern, pattern_size) == 0) {
            return (ptrdiff_t)idx;
        }
    }
    return -1;
}

static int PatchGw_ReadFile(const char *path, array_uint8_t *result)
{
    FILE *file;
    if ((file = fopen(path, "rb")) == NULL) {
        log_error("Couldn't open '%s'", path);
        return ERR_UNSUCCESSFUL;
    }

    int ret = 0;
    uint8_t buffer[64 * 1024];
    size_t count;
    while ((count = fread(buffer, 1, sizeof(buffer), file)) != 0) {
        uint8_t *dst;
        if ((dst = array_push(result, count)) == NULL) {
            ret = ERR_OUT_OF_MEMORY;
            break;
        }
        memcpy(dst, buffer, count);
    }

    if (ferror(file)) {
        log_error("Failed to read '%s'", path);
        ret = ERR_UNSUCCESSFUL;
    }

    fclose(file);
    return ret;
}

static int PatchGw_WriteMpi(uint8_t *dst, size_t size, const mbedtls_mpi *value)
{
    return mbedtls_mpi_write_binary_le(value, dst, size) == 0 ? 0 : ERR_UNSUCCESSFUL;
}

// Reads a null-terminated string at a file offset. False if it doesn't end in
// the file.
static bool Pe_ReadString(const PeImage *pe, size_t offset, const char **result)
{
    if (pe->size <= offset || memchr(pe->data + offset, 0, pe->size - offset) == NULL) {
        return false;
    }
    *result = (const char *)(pe->data + offset);
    return true;
}

static bool Pe_NameEquals(const char *a, const char *b)
{
    for (; *a != 0 && *b != 0; ++a, ++b) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a - 'A' + 'a') : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b - 'A' + 'a') : *b;
        if (ca != cb) {
            return false;
        }
    }
    return *a == *b;
}

// RVA of the import address table slot of `func` imported by name from `dll`.
// Only for 32-bit images.
static bool Pe_FindImport(const PeImage *pe, const char *dll, const char *func, uint32_t *result)
{
    uint32_t import_rva, import_size;
    size_t descriptor;
    if (pe->data_directory_count < 2 ||
        !Pe_Read32(pe, pe->data_directories + 8, &import_rva) ||
        !Pe_Read32(pe, pe->data_directories + 12, &import_size) ||
        import_rva == 0 ||
        !Pe_RvaToOffset(pe, import_rva, &descriptor)) {
        return false;
    }

    for (;; descriptor += 20) {
        uint32_t lookup_rva, name_rva, iat_rva;
        if (!Pe_Read32(pe, descriptor, &lookup_rva) ||
            !Pe_Read32(pe, descriptor + 12, &name_rva) ||
            !Pe_Read32(pe, descriptor + 16, &iat_rva)) {
            return false;
        }
        if (name_rva == 0 && iat_rva == 0) {
            return false;
        }

        size_t name_offset;
        const char *name;
        if (!Pe_RvaToOffset(pe, name_rva, &name_offset) ||
            !Pe_ReadString(pe, name_offset, &name) ||
            !Pe_NameEquals(name, dll)) {
            continue;
        }

        size_t thunk;
        if (!Pe_RvaToOffset(pe, lookup_rva != 0 ? lookup_rva : iat_rva, &thunk)) {
            return false;
        }
        for (uint32_t idx = 0;; ++idx) {
            uint32_t entry;
            if (!Pe_Read32(pe, thunk + (size_t)idx * 4, &entry) || entry == 0) {
                break;
            }
            if ((entry & 0x80000000) != 0) {
                continue; // Imported by ordinal.
            }
            size_t hint_name;
            const char *import_name;
            if (Pe_RvaToOffset(pe, entry, &hint_name) &&
                Pe_ReadString(pe, hint_name + 2, &import_name) &&
                strcmp(import_name, func) == 0) {
                *result = iat_rva + idx * 4;
                return true;
            }
        }
    }
}

static void PatchGw_Write32(uint8_t *dst, uint32_t value)
{
    dst[0] = (uint8_t)value;
    dst[1] = (uint8_t)(value >> 8);
    dst[2] = (uint8_t)(value >> 16);
    dst[3] = (uint8_t)(value >> 24);
}

static uint32_t PatchGw_AlignUp(uint32_t value, uint32_t alignment)
{
    return (value + alignment - 1) / alignment * alignment;
}

// Built from LoginMessageHook.S. Offsets in the header at the start of the
// code:
#define LOGIN_MESSAGE_HOOK_SECTION_RVA 0x00
#define LOGIN_MESSAGE_HOOK_IMPORTS     0x04
#define LOGIN_MESSAGE_HOOK_ENTRY       0x40
static const uint8_t login_message_hook_code[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xc7, 0x45, 0xe8, 0x00, 0x00, 0x00, 0x00, 0x60, 0x83, 0xec, 0x0c, 0xdb, 0x3c, 0x24, 0xe8, 0x00,
    0x00, 0x00, 0x00, 0x5b, 0x81, 0xeb, 0x53, 0x00, 0x00, 0x00, 0x8b, 0x43, 0x38, 0x85, 0xc0, 0x75,
    0x19, 0x83, 0x7b, 0x3c, 0x00, 0x75, 0x19, 0xc7, 0x43, 0x3c, 0x01, 0x00, 0x00, 0x00, 0xe8, 0x20,
    0x00, 0x00, 0x00, 0x89, 0x43, 0x38, 0x85, 0xc0, 0x74, 0x06, 0x89, 0x44, 0x24, 0x28, 0xeb, 0x0b,
    0x8b, 0x4c, 0x24, 0x10, 0x8b, 0x41, 0x10, 0x89, 0x44, 0x24, 0x28, 0xdb, 0x2c, 0x24, 0x83, 0xc4,
    0x0c, 0x61, 0xc3, 0x55, 0x89, 0xe5, 0x81, 0xec, 0x20, 0x02, 0x00, 0x00, 0x57, 0x56, 0x31, 0xc0,
    0x89, 0x45, 0xfc, 0x89, 0x45, 0xf8, 0x89, 0x45, 0xf4, 0x89, 0x45, 0xf0, 0x89, 0x45, 0xec, 0x89,
    0x45, 0xe0, 0x89, 0xdf, 0x2b, 0x3b, 0x8b, 0x43, 0x04, 0xff, 0x14, 0x07, 0x85, 0xc0, 0x0f, 0x84,
    0x17, 0x02, 0x00, 0x00, 0x89, 0xc6, 0x66, 0x83, 0x3e, 0x00, 0x0f, 0x84, 0x0b, 0x02, 0x00, 0x00,
    0x81, 0x3e, 0x2d, 0x00, 0x61, 0x00, 0x75, 0x2b, 0x81, 0x7e, 0x04, 0x75, 0x00, 0x74, 0x00, 0x75,
    0x22, 0x81, 0x7e, 0x08, 0x68, 0x00, 0x73, 0x00, 0x75, 0x19, 0x81, 0x7e, 0x0c, 0x72, 0x00, 0x76,
    0x00, 0x75, 0x10, 0x66, 0x8b, 0x46, 0x10, 0x66, 0x83, 0xf8, 0x20, 0x74, 0x0b, 0x66, 0x83, 0xf8,
    0x09, 0x74, 0x05, 0x83, 0xc6, 0x02, 0xeb, 0xbe, 0x83, 0xc6, 0x10, 0x66, 0x8b, 0x06, 0x66, 0x83,
    0xf8, 0x20, 0x74, 0x0c, 0x66, 0x83, 0xf8, 0x09, 0x74, 0x06, 0x66, 0x83, 0xf8, 0x22, 0x75, 0x05,
    0x83, 0xc6, 0x02, 0xeb, 0xe6, 0x8d, 0x95, 0xe0, 0xfd, 0xff, 0xff, 0x31, 0xc9, 0x66, 0x8b, 0x06,
    0x66, 0x85, 0xc0, 0x74, 0x2e, 0x66, 0x83, 0xf8, 0x20, 0x74, 0x28, 0x66, 0x83, 0xf8, 0x09, 0x74,
    0x22, 0x66, 0x83, 0xf8, 0x22, 0x74, 0x1c, 0x66, 0x83, 0xf8, 0x3a, 0x74, 0x16, 0x81, 0xf9, 0xff,
    0x00, 0x00, 0x00, 0x0f, 0x83, 0x82, 0x01, 0x00, 0x00, 0x66, 0x89, 0x04, 0x4a, 0x41, 0x83, 0xc6,
    0x02, 0xeb, 0xca, 0x85, 0xc9, 0x0f, 0x84, 0x70, 0x01, 0x00, 0x00, 0x66, 0xc7, 0x04, 0x4a, 0x00,
    0x00, 0x6a, 0x00, 0x6a, 0x00, 0x6a, 0x00, 0x6a, 0x01, 0x8d, 0x83, 0x2a, 0x03, 0x00, 0x00, 0x50,
    0x8b, 0x43, 0x14, 0xff, 0x14, 0x07, 0x85, 0xc0, 0x0f, 0x84, 0x4d, 0x01, 0x00, 0x00, 0x89, 0x45,
    0xfc, 0x68, 0xb8, 0x0b, 0x00, 0x00, 0x68, 0xb8, 0x0b, 0x00, 0x00, 0x68, 0xb8, 0x0b, 0x00, 0x00,
    0x68, 0xb8, 0x0b, 0x00, 0x00, 0x50, 0x8b, 0x43, 0x18, 0xff, 0x14, 0x07, 0x8d, 0x8d, 0xe0, 0xfd,
    0xff, 0xff, 0x6a, 0x00, 0x68, 0xc9, 0x19, 0x00, 0x00, 0x51, 0xff, 0x75, 0xfc, 0x8b, 0x43, 0x1c,
    0xff, 0x14, 0x07, 0x85, 0xc0, 0x0f, 0x84, 0x10, 0x01, 0x00, 0x00, 0x89, 0x45, 0xf8, 0x6a, 0x00,
    0x6a, 0x00, 0x6a, 0x00, 0x6a, 0x00, 0x8d, 0x8b, 0x46, 0x03, 0x00, 0x00, 0x51, 0x8d, 0x8b, 0x3e,
    0x03, 0x00, 0x00, 0x51, 0x50, 0x8b, 0x43, 0x20, 0xff, 0x14, 0x07, 0x85, 0xc0, 0x0f, 0x84, 0xe8,
    0x00, 0x00, 0x00, 0x89, 0x45, 0xf4, 0x6a, 0x00, 0x6a, 0x00, 0x6a, 0x00, 0x6a, 0x00, 0x6a, 0x00,
    0x6a, 0x00, 0x50, 0x8b, 0x43, 0x24, 0xff, 0x14, 0x07, 0x85, 0xc0, 0x0f, 0x84, 0xca, 0x00, 0x00,
    0x00, 0x6a, 0x00, 0xff, 0x75, 0xf4, 0x8b, 0x43, 0x28, 0xff, 0x14, 0x07, 0x85, 0xc0, 0x0f, 0x84,
    0xb7, 0x00, 0x00, 0x00, 0xc7, 0x45, 0xe8, 0x00, 0x00, 0x00, 0x00, 0xc7, 0x45, 0xe4, 0x04, 0x00,
    0x00, 0x00, 0x8d, 0x4d, 0xe4, 0x8d, 0x55, 0xe8, 0x6a, 0x00, 0x51, 0x52, 0x6a, 0x00, 0x68, 0x13,
    0x00, 0x00, 0x20, 0xff, 0x75, 0xf4, 0x8b, 0x43, 0x2c, 0xff, 0x14, 0x07, 0x85, 0xc0, 0x0f, 0x84,
    0x87, 0x00, 0x00, 0x00, 0x81, 0x7d, 0xe8, 0xc8, 0x00, 0x00, 0x00, 0x75, 0x7e, 0x6a, 0x04, 0x68,
    0x00, 0x30, 0x00, 0x00, 0x68, 0x0a, 0x00, 0x03, 0x00, 0x6a, 0x00, 0x8b, 0x43, 0x08, 0xff, 0x14,
    0x07, 0x85, 0xc0, 0x74, 0x66, 0x89, 0x45, 0xf0, 0xb8, 0x00, 0x00, 0x01, 0x00, 0x2b, 0x45, 0xec,
    0x74, 0x25, 0x8b, 0x55, 0xf0, 0x03, 0x55, 0xec, 0x8d, 0x4d, 0xe8, 0x51, 0x50, 0x52, 0xff, 0x75,
    0xf4, 0x8b, 0x43, 0x30, 0xff, 0x14, 0x07, 0x85, 0xc0, 0x74, 0x40, 0x8b, 0x45, 0xe8, 0x85, 0xc0,
    0x74, 0x05, 0x01, 0x45, 0xec, 0xeb, 0xd1, 0x8b, 0x4d, 0xec, 0x85, 0xc9, 0x74, 0x2d, 0x8b, 0x55,
    0xf0, 0x8d, 0x82, 0x08, 0x00, 0x01, 0x00, 0x68, 0x01, 0x00, 0x01, 0x00, 0x50, 0x51, 0x52, 0x6a,
    0x00, 0x68, 0xe9, 0xfd, 0x00, 0x00, 0x8b, 0x43, 0x10, 0xff, 0x14, 0x07, 0x85, 0xc0, 0x74, 0x0b,
    0x8b, 0x45, 0xf0, 0x05, 0x08, 0x00, 0x01, 0x00, 0x89, 0x45, 0xe0, 0x8b, 0x45, 0xf4, 0x85, 0xc0,
    0x74, 0x07, 0x50, 0x8b, 0x43, 0x34, 0xff, 0x14, 0x07, 0x8b, 0x45, 0xf8, 0x85, 0xc0, 0x74, 0x07,
    0x50, 0x8b, 0x43, 0x34, 0xff, 0x14, 0x07, 0x8b, 0x45, 0xfc, 0x85, 0xc0, 0x74, 0x07, 0x50, 0x8b,
    0x43, 0x34, 0xff, 0x14, 0x07, 0x83, 0x7d, 0xe0, 0x00, 0x75, 0x15, 0x8b, 0x45, 0xf0, 0x85, 0xc0,
    0x74, 0x0e, 0x68, 0x00, 0x80, 0x00, 0x00, 0x6a, 0x00, 0x50, 0x8b, 0x43, 0x0c, 0xff, 0x14, 0x07,
    0x8b, 0x45, 0xe0, 0x5e, 0x5f, 0x89, 0xec, 0x5d, 0xc3, 0x90, 0x4f, 0x00, 0x70, 0x00, 0x65, 0x00,
    0x6e, 0x00, 0x54, 0x00, 0x79, 0x00, 0x72, 0x00, 0x69, 0x00, 0x61, 0x00, 0x00, 0x00, 0x47, 0x00,
    0x45, 0x00, 0x54, 0x00, 0x00, 0x00, 0x2f, 0x00, 0x61, 0x00, 0x70, 0x00, 0x69, 0x00, 0x2f, 0x00,
    0x6c, 0x00, 0x6f, 0x00, 0x67, 0x00, 0x69, 0x00, 0x6e, 0x00, 0x2d, 0x00, 0x6d, 0x00, 0x65, 0x00,
    0x73, 0x00, 0x73, 0x00, 0x61, 0x00, 0x67, 0x00, 0x65, 0x00, 0x00, 0x00
};

// Adds LoginMessageHook.S to the executable in `content` in a new section and
// calls it from the code that draws the EULA. `content` can be resized.
static int PatchGw_AddLoginMessageHook(array_uint8_t *content)
{
    // The order matches the header of LoginMessageHook.S.
    static const struct { const char *dll; const char *func; } imports[] = {
        { "KERNEL32.dll", "GetCommandLineW" },
        { "KERNEL32.dll", "VirtualAlloc" },
        { "KERNEL32.dll", "VirtualFree" },
        { "KERNEL32.dll", "MultiByteToWideChar" },
        { "WINHTTP.dll",  "WinHttpOpen" },
        { "WINHTTP.dll",  "WinHttpSetTimeouts" },
        { "WINHTTP.dll",  "WinHttpConnect" },
        { "WINHTTP.dll",  "WinHttpOpenRequest" },
        { "WINHTTP.dll",  "WinHttpSendRequest" },
        { "WINHTTP.dll",  "WinHttpReceiveResponse" },
        { "WINHTTP.dll",  "WinHttpQueryHeaders" },
        { "WINHTTP.dll",  "WinHttpReadData" },
        { "WINHTTP.dll",  "WinHttpCloseHandle" },
    };

    // `mov eax, [esi+0x10]` and `mov dword ptr [ebp-0x18], 0` are replaced by
    // the call. The rest makes the match unique.
    static const uint8_t eula_text[] = {
        0x8B, 0x46, 0x10,
        0xC7, 0x45, 0xE8, 0x00, 0x00, 0x00, 0x00,
        0xC7, 0x45, 0xF4, 0x09, 0x00, 0x00, 0x00,
    };
    static const size_t eula_text_replaced = 10;

    int err;
    PeImage pe;
    if ((err = Pe_Parse(&pe, content->ptr, content->len)) != 0) {
        return err;
    }

    uint16_t machine;
    if (!Pe_Read16(&pe, pe.file_header, &machine) || machine != 0x14C) {
        log_error("The executable isn't a 32-bit x86 executable");
        return ERR_UNSUCCESSFUL;
    }

    const PeSection *text_section;
    if ((text_section = Pe_FindSection(&pe, ".text")) == NULL) {
        log_error("Couldn't find '.text' section");
        return ERR_UNSUCCESSFUL;
    }

    const uint8_t *text_data;
    size_t text_size;
    Pe_SectionData(&pe, text_section, &text_data, &text_size);

    log_info("[+] Searching for the code that shows the EULA");
    ptrdiff_t found = PatchGw_Find(text_data, text_size, eula_text, sizeof(eula_text));
    if (found < 0) {
        log_error("Couldn't find the code that shows the EULA");
        return ERR_UNSUCCESSFUL;
    }
    if (PatchGw_Find(text_data + found + 1, text_size - (size_t)found - 1, eula_text, sizeof(eula_text)) >= 0) {
        log_error("Found the code that shows the EULA more than once");
        return ERR_UNSUCCESSFUL;
    }
    size_t hook_file_pos = (size_t)(text_data - content->ptr) + (size_t)found;
    uint32_t hook_rva = text_section->virtual_address + (uint32_t)found;
    log_info("[+] EULA hook rva is: 0x%" PRIx32, hook_rva);

    uint32_t import_rvas[ARRAY_SIZE(imports)];
    for (size_t idx = 0; idx < ARRAY_SIZE(imports); ++idx) {
        if (!Pe_FindImport(&pe, imports[idx].dll, imports[idx].func, &import_rvas[idx])) {
            log_error("The executable doesn't import '%s' from '%s'", imports[idx].func, imports[idx].dll);
            return ERR_UNSUCCESSFUL;
        }
    }

    if (pe.section_count == 0 || pe.file_alignment == 0 || pe.section_alignment == 0) {
        log_error("Unexpected PE layout");
        return ERR_UNSUCCESSFUL;
    }

    // The new section header goes after the last one. The space must be unused.
    size_t header_pos = pe.section_table + pe.section_count * 40;
    size_t first_raw = pe.size_of_headers;
    for (size_t idx = 0; idx < pe.section_count; ++idx) {
        if (pe.sections[idx].raw_size != 0 && pe.sections[idx].raw_offset < first_raw) {
            first_raw = pe.sections[idx].raw_offset;
        }
    }
    if (first_raw < header_pos + 40 || content->len < header_pos + 40) {
        log_error("No room for another section header");
        return ERR_UNSUCCESSFUL;
    }
    for (size_t idx = 0; idx < 40; ++idx) {
        if (content->ptr[header_pos + idx] != 0) {
            log_error("No room for another section header");
            return ERR_UNSUCCESSFUL;
        }
    }

    // The section data goes after the last section. The data after it is
    // usually the Authenticode signature which the patch invalidates anyway
    // so it's dropped.
    uint32_t raw_end = 0;
    uint32_t virtual_end = 0;
    for (size_t idx = 0; idx < pe.section_count; ++idx) {
        const PeSection *section = &pe.sections[idx];
        uint32_t end = section->raw_offset + section->raw_size;
        if (section->raw_size != 0 && raw_end < end) {
            raw_end = end;
        }
        uint32_t size = section->virtual_size > section->raw_size ? section->virtual_size : section->raw_size;
        uint32_t vend = PatchGw_AlignUp(section->virtual_address + size, pe.section_alignment);
        if (virtual_end < vend) {
            virtual_end = vend;
        }
    }
    if (content->len < raw_end) {
        log_error("The executable is truncated");
        return ERR_UNSUCCESSFUL;
    }

    uint32_t section_raw = PatchGw_AlignUp(raw_end, pe.file_alignment);
    uint32_t section_raw_size = PatchGw_AlignUp(sizeof(login_message_hook_code), pe.file_alignment);
    uint32_t section_rva = virtual_end;
    uint32_t size_of_image = PatchGw_AlignUp(section_rva + (uint32_t)sizeof(login_message_hook_code), pe.section_alignment);
    size_t pe_header_pos = pe.file_header;
    size_t optional_header = pe.optional_header;
    size_t security_dir = pe.data_directory_count > 4 ? pe.data_directories + 4 * 8 : 0;
    uint16_t section_count = (uint16_t)(pe.section_count + 1);
    log_info("[+] EULA hook section rva is: 0x%" PRIx32, section_rva);

    // `pe` points into `content` and is invalid after this.
    if ((err = array_resize(content, (size_t)section_raw + section_raw_size)) != 0) {
        return err;
    }
    uint8_t *data = content->ptr;
    memset(data + raw_end, 0, content->len - raw_end);

    uint8_t *code = data + section_raw;
    memcpy(code, login_message_hook_code, sizeof(login_message_hook_code));
    PatchGw_Write32(code + LOGIN_MESSAGE_HOOK_SECTION_RVA, section_rva);
    for (size_t idx = 0; idx < ARRAY_SIZE(import_rvas); ++idx) {
        PatchGw_Write32(code + LOGIN_MESSAGE_HOOK_IMPORTS + idx * 4, import_rvas[idx]);
    }

    uint8_t *header = data + header_pos;
    memcpy(header, ".lgnmsg\0", 8);
    PatchGw_Write32(header + 8, (uint32_t)sizeof(login_message_hook_code));
    PatchGw_Write32(header + 12, section_rva);
    PatchGw_Write32(header + 16, section_raw_size);
    PatchGw_Write32(header + 20, section_raw);
    // IMAGE_SCN_CNT_CODE | IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE
    PatchGw_Write32(header + 36, 0xE0000020);

    data[pe_header_pos + 2] = (uint8_t)section_count;
    data[pe_header_pos + 3] = (uint8_t)(section_count >> 8);
    PatchGw_Write32(data + optional_header + 56, size_of_image);
    PatchGw_Write32(data + optional_header + 64, 0); // Checksum
    if (security_dir != 0) {
        PatchGw_Write32(data + security_dir, 0);
        PatchGw_Write32(data + security_dir + 4, 0);
    }

    // call login_message_hook then nops over the rest of the replaced instructions.
    uint32_t entry_rva = section_rva + LOGIN_MESSAGE_HOOK_ENTRY;
    data[hook_file_pos] = 0xE8;
    PatchGw_Write32(data + hook_file_pos + 1, entry_rva - (hook_rva + 5));
    memset(data + hook_file_pos + 5, 0x90, eula_text_replaced - 5);

    return 0;
}

int PatchGw(const char *input_path, const char *output_path, const DhmKeys *keys)
{
    int err;

    log_info("[+] Input: %s", input_path);
    log_info("[+] Output: %s", output_path);

    array_uint8_t content = {0};
    if ((err = PatchGw_ReadFile(input_path, &content)) != 0) {
        return err;
    }

    PeImage pe;
    if ((err = Pe_Parse(&pe, content.ptr, content.len)) != 0) {
        goto cleanup;
    }

    err = ERR_UNSUCCESSFUL;

    const PeSection *text_section, *rdata_section;
    if ((text_section = Pe_FindSection(&pe, ".text")) == NULL) {
        log_error("Couldn't find '.text' section in executable '%s'", input_path);
        goto cleanup;
    }
    if ((rdata_section = Pe_FindSection(&pe, ".rdata")) == NULL) {
        log_error("Couldn't find '.rdata' section in executable '%s'", input_path);
        goto cleanup;
    }

    const uint8_t *text_data, *rdata_data;
    size_t text_size, rdata_size;
    Pe_SectionData(&pe, text_section, &text_data, &text_size);
    Pe_SectionData(&pe, rdata_section, &rdata_data, &rdata_size);

    log_info("[+] Searching for the keys in the executable...");
    static const uint8_t keys_accessor[] = { 0x8B, 0x45, 0x08, 0xC7, 0x00, 0x88, 0x00, 0x00, 0x00, 0xB8 };
    ptrdiff_t found = PatchGw_Find(text_data, text_size, keys_accessor, sizeof(keys_accessor));
    if (found < 0 || text_size < (size_t)found + 0xA + 4) {
        log_error("Couldn't find the accessor of the Diffie-Hellman keys in text section");
        goto cleanup;
    }

    uint32_t keys_addr = (uint32_t)text_data[found + 0xA] |
                         ((uint32_t)text_data[found + 0xB] << 8) |
                         ((uint32_t)text_data[found + 0xC] << 16) |
                         ((uint32_t)text_data[found + 0xD] << 24);
    uint64_t keys_rva = keys_addr - pe.image_base;
    log_info("[+] Found DHL keys at address: 0x%" PRIx32, keys_addr);
    log_info("[+] DHL keys are at RVA: 0x%" PRIx64, keys_rva);

    // The first 4 bytes are unknown, but always 1.
    size_t key_file_pos;
    if (!Pe_RvaToOffset(&pe, keys_rva, &key_file_pos) || content.len < key_file_pos + 4 + 4 + 64 + 64) {
        log_error("The keys RVA 0x%" PRIx64 " isn't in the file", keys_rva);
        goto cleanup;
    }
    key_file_pos += 4;

    log_info("[+] Searching for mutex patch");
    static const uint8_t mutex_check[] = { 0x8B, 0xF8, 0x85, 0xFF, 0x74, 0x11, 0xFF, 0xD6, 0x3D, 0xB7 };
    if ((found = PatchGw_Find(text_data, text_size, mutex_check, sizeof(mutex_check))) < 0) {
        log_error("Couldn't find the code to patch `CreateMutexA`");
        goto cleanup;
    }

    static const uint8_t mutex_patch[] = { 0x31, 0xC0, 0x90, 0x90, 0x90, 0x0F, 0x84 };
    uint64_t mutex_patch_rva = (uint64_t)found + text_section->virtual_address + 0x8;
    log_info("[+] mutex patch rva is: 0x%" PRIx64, mutex_patch_rva);
    size_t mutex_patch_file_pos;
    if (!Pe_RvaToOffset(&pe, mutex_patch_rva, &mutex_patch_file_pos) || content.len < mutex_patch_file_pos + sizeof(mutex_patch)) {
        log_error("The mutex patch RVA 0x%" PRIx64 " isn't in the file", mutex_patch_rva);
        goto cleanup;
    }

    log_info("[+] Searching for mutex name");
    static const char mutex_name[] = "AN-Mutex-Window";
    if ((found = PatchGw_Find(rdata_data, rdata_size, mutex_name, sizeof(mutex_name) - 1)) < 0) {
        log_error("Couldn't find the mutex name in .rdata");
        goto cleanup;
    }
    size_t mutex_name_file_pos = (size_t)(rdata_data - content.ptr) + (size_t)found;
    log_info("[+] mutex_name_file_pos is 0x%zX", mutex_name_file_pos);

    log_info("[+] Patching executable...");
    uint8_t *data = content.ptr;
    if (PatchGw_WriteMpi(data + key_file_pos, 4, &keys->generator) != 0 ||
        PatchGw_WriteMpi(data + key_file_pos + 4, 64, &keys->prime) != 0 ||
        PatchGw_WriteMpi(data + key_file_pos + 68, 64, &keys->server_public) != 0) {
        log_error("The keys don't fit in the executable");
        goto cleanup;
    }
    memcpy(data + mutex_patch_file_pos, mutex_patch, sizeof(mutex_patch));
    memcpy(data + mutex_name_file_pos, "AN-Futex", 8);

    // The client works without the hook so a client update that moves the
    // EULA code doesn't stop it from connecting. The hook only changes
    // `content` once every check passed.
    if (PatchGw_AddLoginMessageHook(&content) != 0) {
        log_warn("[!] Couldn't add the login message hook. The client will show the user agreement.");
    }

    FILE *output;
    if ((output = fopen(output_path, "wb")) == NULL) {
        log_error("Couldn't open '%s' for writing", output_path);
        goto cleanup;
    }

    size_t written = fwrite(content.ptr, 1, content.len, output);
    if (fclose(output) != 0 || written != content.len) {
        log_error("Failed to write '%s'", output_path);
        goto cleanup;
    }

    log_info("[+] Patched executable written here '%s'", output_path);
    err = 0;

cleanup:
    array_free(&content);
    return err;
}

// The default output: "Gw.exe" -> "Gw.custom.exe".
void PatchGw_DefaultOutputPath(const char *input_path, char *result, size_t size)
{
    const char *dot = strrchr(input_path, '.');
    const char *slash = strrchr(input_path, '/');
    const char *backslash = strrchr(input_path, '\\');
    if (slash == NULL || (backslash != NULL && slash < backslash)) {
        slash = backslash;
    }

    if (dot == NULL || (slash != NULL && dot < slash)) {
        stbsp_snprintf(result, (int)size, "%s.custom", input_path);
    } else {
        stbsp_snprintf(result, (int)size, "%.*s.custom%s", (int)(dot - input_path), input_path, dot);
    }
}

// Finds the build of the Guild Wars executable at `path`: the number the
// client sends in AUTH_CMSG_VERSION when it connects. The code that writes the
// message stores its header (0xC0400) then calls a function that only returns
// the build:
//
//     C7 45 xx 00 04 0C 00    mov dword ptr [ebp+xx], 0xC0400
//     E8 rel32                call GetBuild
//   GetBuild:
//     B8 imm32                mov eax, build
//     C3                      ret
int PatchGw_GetClientBuild(const char *path, uint32_t *result)
{
    int err;
    array_uint8_t content = {0};
    if ((err = PatchGw_ReadFile(path, &content)) != 0) {
        return err;
    }

    PeImage pe;
    if ((err = Pe_Parse(&pe, content.ptr, content.len)) != 0) {
        goto cleanup;
    }

    err = ERR_UNSUCCESSFUL;
    const PeSection *text_section;
    if ((text_section = Pe_FindSection(&pe, ".text")) == NULL) {
        log_error("Couldn't find '.text' section in executable '%s'", path);
        goto cleanup;
    }

    const uint8_t *text_data;
    size_t text_size;
    Pe_SectionData(&pe, text_section, &text_data, &text_size);

    static const uint8_t store_header[] = { 0x00, 0x04, 0x0C, 0x00, 0xE8 };
    for (size_t idx = 0; idx + 12 <= text_size; ++idx) {
        if (text_data[idx] != 0xC7 || text_data[idx + 1] != 0x45 ||
            memcmp(text_data + idx + 3, store_header, sizeof(store_header)) != 0)
        {
            continue;
        }

        int32_t rel = (int32_t)le32dec(text_data + idx + 8);
        uint64_t target = (uint64_t)text_section->virtual_address + idx + 12 + (int64_t)rel;
        size_t offset;
        if (!Pe_RvaToOffset(&pe, target, &offset) || content.len - offset < 6) {
            continue;
        }

        const uint8_t *getter = content.ptr + offset;
        if (getter[0] == 0xB8 && getter[5] == 0xC3) {
            *result = le32dec(getter + 1);
            err = 0;
            goto cleanup;
        }
    }

    log_warn("Couldn't find the build number in executable '%s'", path);

cleanup:
    array_free(&content);
    return err;
}
