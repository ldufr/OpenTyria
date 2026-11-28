#pragma once

// A blocking HTTP/1.0 GET for the launcher's background lookups: the public
// address (api.ipify.org) and the player count of other servers
// (`/api/players` on their webgate). Responses are small so the whole reply is
// read into a fixed buffer.

#define HTTP_TIMEOUT_MS   3000
#define HTTP_RESPONSE_MAX 4096

typedef struct HttpResponse {
    int  status;
    // Seconds from the `Retry-After` header or 0.
    int  retry_after;
    char body[1024];
} HttpResponse;

// Resolves `host` (a name or a dotted IPv4 address) to an IPv4 address.
bool Net_ResolveIpv4(const char *host, uint8_t result[4])
{
    struct addrinfo hints = {0};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo *info = NULL;
    if (getaddrinfo(host, NULL, &hints, &info) != 0 || info == NULL) {
        return false;
    }
    memcpy(result, &((struct sockaddr_in *)info->ai_addr)->sin_addr.s_addr, 4);
    freeaddrinfo(info);
    return true;
}

// Splits "host" or "host:port" into its parts. `port` keeps its value if
// `address` has none.
bool Net_SplitHostPort(const char *address, char *host, size_t host_size, uint16_t *port)
{
    while (*address == ' ' || *address == '\t') {
        ++address;
    }
    const char *colon = strrchr(address, ':');
    size_t len = colon ? (size_t)(colon - address) : strlen(address);
    while (len != 0 && (address[len - 1] == ' ' || address[len - 1] == '\t')) {
        --len;
    }
    if (len == 0 || host_size <= len) {
        return false;
    }
    memcpy(host, address, len);
    host[len] = 0;

    if (colon != NULL) {
        char *end;
        unsigned long value = strtoul(colon + 1, &end, 10);
        if (end == colon + 1 || value == 0 || 65535 < value) {
            return false;
        }
        *port = (uint16_t)value;
    }
    return true;
}

static bool Http_ParseResponse(char *data, size_t len, HttpResponse *result)
{
    data[len] = 0;
    int major, minor;
    if (sscanf(data, "HTTP/%d.%d %d", &major, &minor, &result->status) != 3) {
        return false;
    }

    char *body = strstr(data, "\r\n\r\n");
    if (body == NULL) {
        return false;
    }
    *body = 0;
    body += 4;

    for (char *line = strstr(data, "\r\n"); line != NULL; line = strstr(line, "\r\n")) {
        line += 2;
        static const char header[] = "retry-after:";
        bool match = true;
        for (size_t idx = 0; idx < sizeof(header) - 1; ++idx) {
            char c = line[idx];
            if ('A' <= c && c <= 'Z') {
                c = (char)(c - 'A' + 'a');
            }
            if (c != header[idx]) {
                match = false;
                break;
            }
        }
        if (match) {
            result->retry_after = atoi(line + sizeof(header) - 1);
        }
    }

    stbsp_snprintf(result->body, sizeof(result->body), "%s", body);
    return true;
}

// GETs `path` from `host:port`. Returns 0 once a response was read whatever
// its status. Failures are only logged at debug level since the servers being
// asked are often offline.
int Http_Get(const char *host, uint16_t port, const char *path, HttpResponse *result)
{
    memset(result, 0, sizeof(*result));

    uint8_t ip[4];
    if (!Net_ResolveIpv4(host, ip)) {
        log_debug("Couldn't resolve '%s'", host);
        return ERR_UNSUCCESSFUL;
    }

    uintptr_t fd;
    if (sys_socket(&fd, AF_INET, SOCK_STREAM, IPPROTO_TCP) != 0) {
        return ERR_UNSUCCESSFUL;
    }

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    memcpy(&addr.sin_addr.s_addr, ip, sizeof(ip));

    int err;
    if ((err = sys_connect_timeout(fd, (struct sockaddr *)&addr, sizeof(addr), HTTP_TIMEOUT_MS)) != 0) {
        log_debug("Couldn't connect to %s:%u (err: %d)", host, port, err);
        sys_closesocket(fd);
        return ERR_UNSUCCESSFUL;
    }
    sys_set_timeouts(fd, HTTP_TIMEOUT_MS);

    char request[512];
    int request_len = stbsp_snprintf(
        request, sizeof(request),
        "GET %s HTTP/1.0\r\n"
        "Host: %s\r\n"
        "User-Agent: OpenTyria\r\n"
        "Accept: */*\r\n"
        "Connection: close\r\n"
        "\r\n",
        path, host);

    size_t offset = 0;
    while (offset < (size_t)request_len) {
        size_t sent;
        if (sys_send(fd, (const uint8_t *)request + offset, (size_t)request_len - offset, &sent) != 0 || sent == 0) {
            sys_closesocket(fd);
            return ERR_UNSUCCESSFUL;
        }
        offset += sent;
    }

    char *response = malloc(HTTP_RESPONSE_MAX + 1);
    if (response == NULL) {
        sys_closesocket(fd);
        return ERR_OUT_OF_MEMORY;
    }

    size_t len = 0;
    while (len < HTTP_RESPONSE_MAX) {
        size_t count;
        if (sys_recv(fd, (uint8_t *)response + len, HTTP_RESPONSE_MAX - len, &count) != 0 || count == 0) {
            break;
        }
        len += count;
    }
    sys_closesocket(fd);

    int ret = Http_ParseResponse(response, len, result) ? 0 : ERR_UNSUCCESSFUL;
    if (ret != 0) {
        log_debug("Invalid HTTP response from %s:%u", host, port);
    }
    free(response);
    return ret;
}
