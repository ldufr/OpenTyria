#pragma once

// Diffie-Hellman parameters shared by the server and the patched client.
// The launcher and the server keep them in the database (see Db_LoadKeys). Key
// files use the format of the old `keys.txt` so one can still be imported:
//
//     generator      = 4
//     prime          = <decimal>
//     server_private = <decimal>
//     server_public  = <decimal>
//
// A client only needs the generator, the prime, and the public key. A file
// without `server_private` is enough to patch one.

#define DHM_KEY_BITS 512
#define DHM_KEY_BYTES (DHM_KEY_BITS / 8)
#define DHM_GENERATOR 4
// Room for one value in decimal. 512 bits are at most 155 digits.
#define DHM_DECIMAL_MAX 512
// Room for every field in the key file format.
#define DHM_KEYS_TEXT_MAX 1024
// Key files are a few hundred bytes. Anything much larger isn't one.
#define DHM_KEYS_FILE_MAX 8192

typedef struct DhmKeys {
    mbedtls_mpi generator;
    mbedtls_mpi prime;
    mbedtls_mpi server_private;
    mbedtls_mpi server_public;
} DhmKeys;

void DhmKeys_Init(DhmKeys *keys)
{
    mbedtls_mpi_init(&keys->generator);
    mbedtls_mpi_init(&keys->prime);
    mbedtls_mpi_init(&keys->server_private);
    mbedtls_mpi_init(&keys->server_public);
}

void DhmKeys_Free(DhmKeys *keys)
{
    mbedtls_mpi_free(&keys->generator);
    mbedtls_mpi_free(&keys->prime);
    mbedtls_mpi_free(&keys->server_private);
    mbedtls_mpi_free(&keys->server_public);
}

static int DhmKeys_Rng(void *param, unsigned char *output, size_t len)
{
    UNREFERENCED_PARAMETER(param);
    return sys_getrandom(output, len) == 0 ? 0 : MBEDTLS_ERR_MPI_BAD_INPUT_DATA;
}

int DhmKeys_Generate(DhmKeys *keys)
{
    int ret;

    if ((ret = mbedtls_mpi_lset(&keys->generator, DHM_GENERATOR)) != 0) {
        return ret;
    }

    if ((ret = mbedtls_mpi_gen_prime(&keys->prime, DHM_KEY_BITS, 0, DhmKeys_Rng, NULL)) != 0) {
        log_error("Failed to generate a %d bits prime (ret: %d)", DHM_KEY_BITS, ret);
        return ret;
    }

    uint8_t random_bytes[DHM_KEY_BYTES];
    if ((ret = sys_getrandom(random_bytes, sizeof(random_bytes))) != 0) {
        log_error("Failed to get %zu random bytes", sizeof(random_bytes));
        return ret;
    }

    if ((ret = mbedtls_mpi_read_binary_le(&keys->server_private, random_bytes, sizeof(random_bytes))) != 0) {
        return ret;
    }

    ret = mbedtls_mpi_exp_mod(&keys->server_public, &keys->generator, &keys->server_private, &keys->prime, NULL);
    if (ret != 0) {
        log_error("Failed to compute the server public key (ret: %d)", ret);
        return ret;
    }

    return 0;
}

// Checks keys read from `source` (a file or the database, for the logs). With
// `has_private` the public key must also match the private key.
int DhmKeys_Validate(const DhmKeys *keys, bool has_private, const char *source, bool quiet)
{
    // The client only gets 64 bytes for the prime and the public key.
    if (mbedtls_mpi_size(&keys->prime) > DHM_KEY_BYTES || mbedtls_mpi_size(&keys->server_public) > DHM_KEY_BYTES) {
        if (!quiet) {
            log_error("The keys in '%s' are larger than %d bits", source, DHM_KEY_BITS);
        }
        return ERR_UNSUCCESSFUL;
    }

    if (mbedtls_mpi_cmp_int(&keys->generator, 1) <= 0 || mbedtls_mpi_cmp_int(&keys->prime, 2) <= 0) {
        if (!quiet) {
            log_error("The generator or the prime in '%s' is invalid", source);
        }
        return ERR_UNSUCCESSFUL;
    }

    if (!has_private) {
        return 0;
    }

    mbedtls_mpi expected;
    mbedtls_mpi_init(&expected);
    int ret = mbedtls_mpi_exp_mod(&expected, &keys->generator, &keys->server_private, &keys->prime, NULL);
    if (ret == 0 && mbedtls_mpi_cmp_mpi(&expected, &keys->server_public) != 0) {
        ret = ERR_UNSUCCESSFUL;
    }
    mbedtls_mpi_free(&expected);

    if (ret != 0 && !quiet) {
        log_error("The public key in '%s' doesn't match its private key", source);
    }
    return ret;
}

int DhmKeys_ToDecimal(const mbedtls_mpi *value, char *result, size_t size)
{
    size_t olen;
    return mbedtls_mpi_write_string(value, 10, result, size, &olen);
}

// Writes the keys in the key file format. Leave out the private key for
// anything meant for a client.
int DhmKeys_Format(const DhmKeys *keys, bool include_private, char *result, size_t size)
{
    struct { const char *name; const mbedtls_mpi *value; } fields[] = {
        { "generator",      &keys->generator },
        { "prime",          &keys->prime },
        { "server_private", &keys->server_private },
        { "server_public",  &keys->server_public },
    };

    size_t len = 0;
    result[0] = 0;
    for (size_t idx = 0; idx < ARRAY_SIZE(fields); ++idx) {
        if (!include_private && fields[idx].value == &keys->server_private) {
            continue;
        }

        char digits[DHM_DECIMAL_MAX];
        int ret;
        if ((ret = DhmKeys_ToDecimal(fields[idx].value, digits, sizeof(digits))) != 0) {
            return ret;
        }

        int written = stbsp_snprintf(result + len, (int)(size - len), "%-14s = %s\n", fields[idx].name, digits);
        if (written < 0 || size - len <= (size_t)written) {
            return ERR_UNSUCCESSFUL;
        }
        len += (size_t)written;
    }
    return 0;
}

int DhmKeys_Write(const DhmKeys *keys, bool include_private, FILE *file)
{
    char text[DHM_KEYS_TEXT_MAX];
    int ret;
    if ((ret = DhmKeys_Format(keys, include_private, text, sizeof(text))) != 0) {
        return ret;
    }
    return fputs(text, file) < 0 ? ERR_UNSUCCESSFUL : 0;
}

// A new file with the private key is only readable by its owner on Linux.
static FILE* DhmKeys_OpenForWriting(const char *path, bool include_private)
{
#if PLATFORM_LINUX
    if (include_private) {
        int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd < 0) {
            return NULL;
        }
        FILE *file = fdopen(fd, "w");
        if (file == NULL) {
            close(fd);
        }
        return file;
    }
#else
    UNREFERENCED_PARAMETER(include_private);
#endif
    return fopen(path, "w");
}

int DhmKeys_Save(const DhmKeys *keys, bool include_private, const char *path)
{
    FILE *file;
    if ((file = DhmKeys_OpenForWriting(path, include_private)) == NULL) {
        log_error("Couldn't open '%s' for writing", path);
        return ERR_UNSUCCESSFUL;
    }

    int ret = DhmKeys_Write(keys, include_private, file);
    if (fclose(file) != 0 && ret == 0) {
        ret = ERR_UNSUCCESSFUL;
    }

    if (ret != 0) {
        log_error("Failed to write the keys to '%s'", path);
    }
    return ret;
}

static char* DhmKeys_Trim(char *str)
{
    while (*str == ' ' || *str == '\t') {
        ++str;
    }
    size_t len = strlen(str);
    while (len != 0 && (str[len - 1] == ' ' || str[len - 1] == '\t' || str[len - 1] == '\r' || str[len - 1] == '\n')) {
        str[--len] = 0;
    }
    return str;
}

// Parses `text` in the key file format and changes it while doing so.
// `source` names it in the logs. The generator, the prime, and the public key
// are always required and the private key only with `require_private`. A
// private key that is there is checked against the public key either way.
// `quiet` silences the error logs.
int DhmKeys_Parse(DhmKeys *keys, char *text, const char *source, bool require_private, bool quiet)
{
    enum { HAS_GENERATOR = 1, HAS_PRIME = 2, HAS_PRIVATE = 4, HAS_PUBLIC = 8 };
    unsigned found = 0;

    char *line = text;
    while (line != NULL && *line != 0) {
        char *next = strchr(line, '\n');
        if (next != NULL) {
            *next++ = 0;
        }

        char *sep = strchr(line, '=');
        if (sep != NULL) {
            *sep = 0;
            const char *key = DhmKeys_Trim(line);
            const char *val = DhmKeys_Trim(sep + 1);

            mbedtls_mpi *dst = NULL;
            unsigned flag = 0;
            if (strcmp(key, "generator") == 0) {
                dst = &keys->generator, flag = HAS_GENERATOR;
            } else if (strcmp(key, "prime") == 0) {
                dst = &keys->prime, flag = HAS_PRIME;
            } else if (strcmp(key, "server_private") == 0) {
                dst = &keys->server_private, flag = HAS_PRIVATE;
            } else if (strcmp(key, "server_public") == 0) {
                dst = &keys->server_public, flag = HAS_PUBLIC;
            }

            if (dst != NULL) {
                if (mbedtls_mpi_read_string(dst, 10, val) != 0) {
                    if (!quiet) {
                        log_error("Invalid value for '%s' in '%s'", key, source);
                    }
                    return ERR_UNSUCCESSFUL;
                }
                found |= flag;
            }
        }

        line = next;
    }

    unsigned required = HAS_GENERATOR | HAS_PRIME | HAS_PUBLIC | (require_private ? HAS_PRIVATE : 0);
    if ((found & required) != required) {
        if (!quiet) {
            log_error(
                "The keys in '%s' are missing one or more of generator, prime, %sserver_public",
                source, require_private ? "server_private, " : "");
        }
        return ERR_UNSUCCESSFUL;
    }

    return DhmKeys_Validate(keys, (found & HAS_PRIVATE) != 0, source, quiet);
}

// Loads a key file. See DhmKeys_Parse.
int DhmKeys_Load(DhmKeys *keys, const char *path, bool require_private, bool quiet)
{
    FILE *file;
    if ((file = fopen(path, "rb")) == NULL) {
        if (!quiet) {
            log_error("Couldn't open the keys file '%s'", path);
        }
        return ERR_UNSUCCESSFUL;
    }

    char text[DHM_KEYS_FILE_MAX + 1];
    size_t len = fread(text, 1, sizeof(text), file);
    bool read_error = ferror(file) != 0;
    fclose(file);

    if (read_error || DHM_KEYS_FILE_MAX < len) {
        if (!quiet) {
            log_error("Couldn't read '%s' as a keys file", path);
        }
        return ERR_UNSUCCESSFUL;
    }

    text[len] = 0;
    return DhmKeys_Parse(keys, text, path, require_private, quiet);
}
