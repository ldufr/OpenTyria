#pragma once

// The "webgate" the client logs in through. It's a plain HTTP/1.0 server: one
// request per connection and one connection at a time.

#define WEBGATE_DEFAULT_PORT 6601
#define WEBGATE_MAX_REQUEST  (64 * 1024)
#define WEBGATE_MAX_SESSIONS 256
// A client that stops sending or reading is dropped after this long so
// WebGate_Stop never waits on it for longer.
#define WEBGATE_IO_TIMEOUT_MS 2000
// `/api/players` answers each address once per this long.
#define WEBGATE_PLAYERS_INTERVAL_MS (60 * 1000)
#define WEBGATE_RATE_LIMIT_SLOTS    256

typedef struct WebGateUser {
    const char *email;
    const char *user_id;
    const char *token_id;
} WebGateUser;

// Must match the `users` rows in `db/0001_initial_seed.sql`.
static const WebGateUser WebGate_Users[] = {
    { "user1@example.com", "FA520EE2-4419-4EB4-AE49-6E9ABE6EF24F", "D8B9BF5D-90B1-4CBD-9B76-88DA7BE763B6" },
    { "user2@example.com", "5FB222BC-9D19-4308-AC3E-3C62685BC6AE", "224AEE30-D8A5-4F18-AD8E-B5FCBF121C4E" },
    { "user3@example.com", "9957C79C-B93C-4B60-9D84-9F38A1F62BE3", "CCDB4B8D-1C88-48C0-BDA0-0A5E8D87F4DA" },
};

typedef struct WebGateSession {
    char               id[37];
    const WebGateUser *user;
} WebGateSession;

// When an address last got an answer from `/api/players`.
typedef struct WebGateRateSlot {
    uint8_t  ip[16];
    uint64_t last_ms;
    bool     used;
} WebGateRateSlot;

typedef struct WebGateRateLimit {
    WebGateRateSlot slots[WEBGATE_RATE_LIMIT_SLOTS];
} WebGateRateLimit;

typedef struct WebGate {
    uintptr_t       listen_fd;
    bool            listening;
    bool volatile   stopping;
    Thread          thread;
    WebGateSession  sessions[WEBGATE_MAX_SESSIONS];
    size_t          next_session;
    // The server's count of logged in players. NULL until a server runs
    // next to the webgate.
    const uint32_t volatile *volatile player_count;
    WebGateRateLimit players_limit;
} WebGate;

typedef struct WebGateRequest {
    char        method[8];
    char        path[256];
    char        authorization[128];
    const char *body;
    size_t      body_len;
} WebGateRequest;

static void WebGate_SendAll(uintptr_t fd, const char *data, size_t size)
{
    while (size != 0) {
        size_t sent;
        if (sys_send(fd, (const uint8_t *)data, size, &sent) != 0 || sent == 0) {
            return;
        }
        data += sent;
        size -= sent;
    }
}

static const char* WebGate_StatusText(int status)
{
    switch (status) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 404: return "Not Found";
    case 429: return "Too Many Requests";
    default:  return "Error";
    }
}

// `extra_headers` is NULL or whole header lines, each ending with "\r\n".
static void WebGate_ReplyWithHeaders(uintptr_t fd, int status, const char *content_type, const char *extra_headers, const char *body)
{
    size_t body_len = body ? strlen(body) : 0;
    log_debug("webgate: reply %d %s (%zu bytes)", status, WebGate_StatusText(status), body_len);

    char header[512];
    int len = stbsp_snprintf(
        header, sizeof(header),
        "HTTP/1.0 %d %s\r\n"
        "Server: OpenTyria-WebGate\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "%s"
        "\r\n",
        status, WebGate_StatusText(status), content_type, body_len, extra_headers ? extra_headers : "");

    WebGate_SendAll(fd, header, (size_t)len);
    if (body_len != 0) {
        WebGate_SendAll(fd, body, body_len);
    }
}

static void WebGate_Reply(uintptr_t fd, int status, const char *content_type, const char *body)
{
    WebGate_ReplyWithHeaders(fd, status, content_type, NULL, body);
}

static void WebGate_ReplyXml(uintptr_t fd, const char *body)
{
    WebGate_Reply(fd, 200, "application/xml", body);
}

// The login message patched clients show on the EULA screen (see
// LoginMessageHook.S) as UTF-8. 404 when none is set so they show the user
// agreement. It's read on every request so a change applies to the next
// client that starts.
static void WebGate_HandleLoginMessage(uintptr_t fd)
{
    char *message = malloc(LAUNCHER_LOGIN_MESSAGE_MAX);
    bool found = false;
    if (message != NULL &&
        Db_GetSetting(Db_DefaultPath(), DB_SETTING_LOGIN_MESSAGE, message, LAUNCHER_LOGIN_MESSAGE_MAX, &found) == 0 &&
        found && message[0] != 0) {
        WebGate_Reply(fd, 200, "text/plain; charset=utf-8", message);
    } else {
        WebGate_Reply(fd, 404, "text/plain", NULL);
    }
    free(message);
}

// Copies the text of the first `<tag>...</tag>` in `xml` into `result`.
static bool WebGate_XmlText(const char *xml, size_t xml_len, const char *tag, char *result, size_t size)
{
    char open[64], close[64];
    stbsp_snprintf(open, sizeof(open), "<%s>", tag);
    stbsp_snprintf(close, sizeof(close), "</%s>", tag);

    // `xml` isn't null-terminated; search in a bounded copy.
    char buffer[4096];
    size_t len = min_size_t(xml_len, sizeof(buffer) - 1);
    memcpy(buffer, xml, len);
    buffer[len] = 0;

    const char *start, *end;
    if ((start = strstr(buffer, open)) == NULL) {
        return false;
    }
    start += strlen(open);
    if ((end = strstr(start, close)) == NULL) {
        return false;
    }

    size_t text_len = (size_t)(end - start);
    if (size <= text_len) {
        return false;
    }
    memcpy(result, start, text_len);
    result[text_len] = 0;
    return true;
}

static void WebGate_NewUuid(char result[37])
{
    uint8_t bytes[16];
    if (sys_getrandom(bytes, sizeof(bytes)) != 0) {
        memset(bytes, 0, sizeof(bytes));
    }
    bytes[6] = (uint8_t)((bytes[6] & 0x0F) | 0x40); // version 4
    bytes[8] = (uint8_t)((bytes[8] & 0x3F) | 0x80); // RFC 4122 variant
    stbsp_snprintf(
        result, 37,
        "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X",
        bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5], bytes[6], bytes[7],
        bytes[8], bytes[9], bytes[10], bytes[11], bytes[12], bytes[13], bytes[14], bytes[15]);
}

static WebGateSession* WebGate_GetSession(WebGate *gate, const WebGateRequest *req)
{
    const char prefix[] = "Arena ";
    if (strncmp(req->authorization, prefix, sizeof(prefix) - 1) != 0) {
        return NULL;
    }

    const char *session_id = req->authorization + sizeof(prefix) - 1;
    for (size_t idx = 0; idx < ARRAY_SIZE(gate->sessions); ++idx) {
        if (gate->sessions[idx].id[0] != 0 && strcmp(gate->sessions[idx].id, session_id) == 0) {
            return &gate->sessions[idx];
        }
    }

    log_warn("webgate: InvalidSession(id: \"%s\")", req->authorization);
    return NULL;
}

static void WebGate_HandleSessionCreate(WebGate *gate, uintptr_t fd)
{
    // Sessions are never deleted, so recycle the oldest one when full.
    WebGateSession *session = &gate->sessions[gate->next_session];
    gate->next_session = (gate->next_session + 1) % ARRAY_SIZE(gate->sessions);

    WebGate_NewUuid(session->id);
    session->user = NULL;
    log_info("webgate: created session %s", session->id);

    char body[256];
    stbsp_snprintf(body, sizeof(body), "<Reply>\n<Session>%s</Session>\n</Reply>\n", session->id);
    WebGate_ReplyXml(fd, body);
}

static void WebGate_HandleUsersLogin(WebGate *gate, uintptr_t fd, const WebGateRequest *req)
{
    WebGateSession *session;
    if ((session = WebGate_GetSession(gate, req)) == NULL) {
        WebGate_Reply(fd, 401, "text/html", NULL);
        return;
    }

    char provider[64];
    if (!WebGate_XmlText(req->body, req->body_len, "Provider", provider, sizeof(provider))) {
        log_warn("webgate: login without a <Provider> (body: '%.*s')", (int)req->body_len, req->body);
        WebGate_Reply(fd, 400, "text/html", "Missing provider");
        return;
    }

    if (strcmp(provider, "Portal") != 0) {
        log_warn("webgate: login with unsupported provider '%s'", provider);
        WebGate_Reply(fd, 400, "text/html", "Unsupported provider");
        return;
    }

    char email[256];
    if (!WebGate_XmlText(req->body, req->body_len, "LoginName", email, sizeof(email))) {
        log_warn("webgate: login without a <LoginName> (body: '%.*s')", (int)req->body_len, req->body);
        WebGate_Reply(fd, 400, "text/html", "who are you?");
        return;
    }

    const WebGateUser *user = NULL;
    for (size_t idx = 0; idx < ARRAY_SIZE(WebGate_Users); ++idx) {
        if (strcmp(WebGate_Users[idx].email, email) == 0) {
            user = &WebGate_Users[idx];
            break;
        }
    }

    if (user == NULL) {
        log_warn("webgate: unknown user '%s'", email);
        WebGate_Reply(fd, 400, "text/html", "who are you?");
        return;
    }

    session->user = user;
    log_info("webgate: '%s' logged in on session %s (user id %s)", user->email, session->id, user->user_id);

    char body[1024];
    stbsp_snprintf(
        body, sizeof(body),
        "<Reply>\n"
        "<UserId>%s</UserId>\n"
        "<UserCenter>1</UserCenter>\n"
        "<UserName>:John.10</UserName>\n"
        "<Parts/>\n"
        "<ResumeToken>AAAAAAAA-BBBB-CCCC-DDDD-FFFFFFFFFFFF</ResumeToken>\n"
        "<LoginName>%s</LoginName>\n"
        "<Provider>%s</Provider>\n"
        "<EmailVerified>1</EmailVerified>\n"
        "</Reply>\n",
        user->user_id, user->email, provider);
    WebGate_ReplyXml(fd, body);
}

static void WebGate_HandleGameAccounts(WebGate *gate, uintptr_t fd, const WebGateRequest *req)
{
    WebGateSession *session;
    if ((session = WebGate_GetSession(gate, req)) == NULL) {
        WebGate_Reply(fd, 401, "text/html", NULL);
        return;
    }

    char game_code[64];
    if (!WebGate_XmlText(req->body, req->body_len, "GameCode", game_code, sizeof(game_code))) {
        log_warn("webgate: game accounts without a <GameCode> (body: '%.*s')", (int)req->body_len, req->body);
        WebGate_Reply(fd, 400, "text/html", "Missing GameCode");
        return;
    }

    log_info(
        "webgate: game accounts for '%s' (game code '%s')",
        session->user ? session->user->email : "<not logged in>", game_code);

    char body[512];
    stbsp_snprintf(
        body, sizeof(body),
        "<Reply type=\"array\">\n"
        "<Row>\n"
        "<GameCode>%s</GameCode>\n"
        "<Alias>gw1</Alias>\n"
        "<Created>2005-01-01T12:00:00Z</Created>\n"
        "</Row>\n"
        "</Reply>\n",
        game_code);
    WebGate_ReplyXml(fd, body);
}

static void WebGate_HandleGameToken(WebGate *gate, uintptr_t fd, const WebGateRequest *req)
{
    WebGateSession *session;
    if ((session = WebGate_GetSession(gate, req)) == NULL) {
        WebGate_Reply(fd, 401, "text/html", NULL);
        return;
    }

    if (session->user == NULL) {
        log_warn("webgate: token requested before login");
        WebGate_Reply(fd, 401, "text/html", NULL);
        return;
    }

    // The client sends this token to AuthSrv as the session id of its
    // portal login. It must match a row in the `sessions` table.
    log_info("webgate: issued token %s to '%s'", session->user->token_id, session->user->email);

    char body[256];
    stbsp_snprintf(body, sizeof(body), "<Reply>\n<Token>%s</Token>\n</Reply>\n", session->user->token_id);
    WebGate_ReplyXml(fd, body);
}

// Returns 0 if `ip` may get an answer now and records it, or how many
// milliseconds are left until it may. The oldest slot is recycled when every
// slot is in use.
uint64_t WebGate_RateLimitHit(WebGateRateLimit *limit, const uint8_t ip[16], uint64_t now_ms, uint64_t interval_ms)
{
    WebGateRateSlot *free_slot = NULL;
    WebGateRateSlot *oldest = &limit->slots[0];
    for (size_t idx = 0; idx < ARRAY_SIZE(limit->slots); ++idx) {
        WebGateRateSlot *slot = &limit->slots[idx];
        if (!slot->used) {
            if (free_slot == NULL) {
                free_slot = slot;
            }
            continue;
        }
        if (memcmp(slot->ip, ip, sizeof(slot->ip)) == 0) {
            uint64_t elapsed = now_ms - slot->last_ms;
            if (elapsed < interval_ms) {
                return interval_ms - elapsed;
            }
            slot->last_ms = now_ms;
            return 0;
        }
        if (slot->last_ms < oldest->last_ms) {
            oldest = slot;
        }
    }

    WebGateRateSlot *slot = free_slot ? free_slot : oldest;
    memcpy(slot->ip, ip, sizeof(slot->ip));
    slot->last_ms = now_ms;
    slot->used = true;
    return 0;
}

static void WebGate_HandlePlayers(WebGate *gate, uintptr_t fd, const uint8_t peer_ip[16])
{
    uint64_t wait_ms = WebGate_RateLimitHit(&gate->players_limit, peer_ip, sys_get_monotonic_time_ms(), WEBGATE_PLAYERS_INTERVAL_MS);
    if (wait_ms != 0) {
        char headers[64];
        stbsp_snprintf(headers, sizeof(headers), "Retry-After: %u\r\n", (unsigned)((wait_ms + 999) / 1000));
        WebGate_ReplyWithHeaders(fd, 429, "application/json", headers, "{\"error\":\"rate limited\"}");
        return;
    }

    const uint32_t volatile *player_count = gate->player_count;
    uint32_t count = player_count ? *player_count : 0;
    char body[64];
    stbsp_snprintf(body, sizeof(body), "{\"players\":%u}", count);
    WebGate_Reply(fd, 200, "application/json", body);
}

static bool WebGate_HeaderValue(const char *headers, const char *name, char *result, size_t size)
{
    size_t name_len = strlen(name);
    const char *line = headers;
    while (line != NULL && *line != 0) {
        const char *eol = strstr(line, "\r\n");
        size_t line_len = eol ? (size_t)(eol - line) : strlen(line);
        if (line_len == 0) {
            break;
        }

        if (name_len < line_len && line[name_len] == ':') {
            bool match = true;
            for (size_t idx = 0; idx < name_len; ++idx) {
                char a = line[idx], b = name[idx];
                if ('A' <= a && a <= 'Z') a = (char)(a - 'A' + 'a');
                if ('A' <= b && b <= 'Z') b = (char)(b - 'A' + 'a');
                if (a != b) {
                    match = false;
                    break;
                }
            }

            if (match) {
                const char *value = line + name_len + 1;
                const char *end = line + line_len;
                while (value < end && (*value == ' ' || *value == '\t')) {
                    ++value;
                }
                size_t value_len = (size_t)(end - value);
                if (size <= value_len) {
                    return false;
                }
                memcpy(result, value, value_len);
                result[value_len] = 0;
                return true;
            }
        }

        line = eol ? eol + 2 : NULL;
    }
    return false;
}

// `peer_ip` is the client's IPv4 address in the first 4 bytes (the rest zero)
// or its IPv6 address.
static void WebGate_HandleConnection(WebGate *gate, uintptr_t fd, const uint8_t peer_ip[16])
{
    static char buffer[WEBGATE_MAX_REQUEST + 1];
    size_t len = 0;
    char *headers_end = NULL;

    while (headers_end == NULL) {
        if (WEBGATE_MAX_REQUEST <= len) {
            WebGate_Reply(fd, 400, "text/html", "Request too large");
            return;
        }

        size_t count;
        int err;
        if ((err = sys_recv(fd, (uint8_t *)buffer + len, WEBGATE_MAX_REQUEST - len, &count)) != 0 || count == 0) {
            // A TLS client shows up here too since its first bytes never
            // contain "\r\n\r\n".
            log_warn(
                "webgate: connection ended before the headers were complete (%zu bytes read, err: %d)",
                len, err);
            return;
        }
        len += count;
        buffer[len] = 0;
        headers_end = strstr(buffer, "\r\n\r\n");
    }

    WebGateRequest req = {0};
    const char *headers = strstr(buffer, "\r\n") + 2;
    if (sscanf(buffer, "%7s %255s", req.method, req.path) != 2) {
        WebGate_Reply(fd, 400, "text/html", "Bad request line");
        return;
    }

    WebGate_HeaderValue(headers, "Authorization", req.authorization, sizeof(req.authorization));

    char content_length[32];
    size_t body_len = 0;
    if (WebGate_HeaderValue(headers, "Content-Length", content_length, sizeof(content_length))) {
        body_len = (size_t)strtoull(content_length, NULL, 10);
    }

    size_t body_offset = (size_t)(headers_end - buffer) + 4;
    if (WEBGATE_MAX_REQUEST - body_offset < body_len) {
        WebGate_Reply(fd, 400, "text/html", "Request too large");
        return;
    }

    while (len < body_offset + body_len) {
        size_t count;
        int err;
        if ((err = sys_recv(fd, (uint8_t *)buffer + len, body_offset + body_len - len, &count)) != 0 || count == 0) {
            log_warn(
                "webgate: %s %s ended before the body was complete (%zu of %zu bytes, err: %d)",
                req.method, req.path, len - body_offset, body_len, err);
            return;
        }
        len += count;
    }
    buffer[body_offset + body_len] = 0;

    req.body = buffer + body_offset;
    req.body_len = body_len;

    log_debug(
        "webgate: %s %s (authorization: '%s', %zu byte body)",
        req.method, req.path, req.authorization, req.body_len);

    if (strcmp(req.method, "GET") == 0) {
        if (strcmp(req.path, "/Spawned/WebGate/session/create.xml") == 0) {
            WebGate_HandleSessionCreate(gate, fd);
        } else if (strcmp(req.path, "/api/players") == 0) {
            WebGate_HandlePlayers(gate, fd, peer_ip);
        } else if (strcmp(req.path, "/api/login-message") == 0) {
            WebGate_HandleLoginMessage(fd);
        } else {
            log_info("webgate: GET %s", req.path);
            WebGate_Reply(fd, 404, "text/html", NULL);
        }
    } else if (strcmp(req.method, "POST") == 0) {
        if (strcmp(req.path, "/Spawned/WebGate/users/login.xml") == 0) {
            WebGate_HandleUsersLogin(gate, fd, &req);
        } else if (strcmp(req.path, "/Spawned/WebGate/my_account/game_accounts.xml") == 0) {
            WebGate_HandleGameAccounts(gate, fd, &req);
        } else if (strcmp(req.path, "/Spawned/WebGate/my_account/token.xml") == 0) {
            WebGate_HandleGameToken(gate, fd, &req);
        } else {
            log_info("webgate: POST %s", req.path);
            WebGate_Reply(fd, 404, "text/html", NULL);
        }
    } else {
        WebGate_Reply(fd, 400, "text/html", "Unsupported method");
    }
}

int WebGate_Listen(WebGate *gate, uint16_t port)
{
    int err;

    memset(gate, 0, sizeof(*gate));

    if ((err = sys_socket(&gate->listen_fd, AF_INET, SOCK_STREAM, IPPROTO_TCP)) != 0) {
        log_error("webgate: socket failed (err: %d)", err);
        return ERR_UNSUCCESSFUL;
    }

#if PLATFORM_LINUX
    // Allows restarting right away while old connections are in TIME_WAIT.
    // (On Windows SO_REUSEADDR would let another process steal the port.)
    sys_set_reuseaddr(gate->listen_fd, true);
#endif

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    // Every interface so players on other computers can log in.
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if ((err = sys_bind(gate->listen_fd, (struct sockaddr *)&addr, sizeof(addr))) != 0) {
        log_error("webgate: couldn't bind 0.0.0.0:%u (err: %d), is something else using the port?", port, err);
        sys_closesocket(gate->listen_fd);
        return ERR_UNSUCCESSFUL;
    }

    if ((err = sys_listen(gate->listen_fd, 16)) != 0) {
        log_error("webgate: listen failed (err: %d)", err);
        sys_closesocket(gate->listen_fd);
        return ERR_UNSUCCESSFUL;
    }

    gate->listening = true;
    log_info("webgate: listening on 0.0.0.0:%u", port);
    return 0;
}

// Serves until `WebGate_Stop` is called.
void WebGate_Serve(WebGate *gate)
{
    while (!gate->stopping) {
        uintptr_t fd;
        struct sockaddr_storage peer;
        int peer_len = sizeof(peer);
        if (sys_accept(&fd, gate->listen_fd, (struct sockaddr *)&peer, &peer_len) != 0) {
            if (gate->stopping) {
                break;
            }
            continue;
        }

        uint8_t peer_ip[16] = {0};
        if (peer.ss_family == AF_INET) {
            memcpy(peer_ip, &((struct sockaddr_in *)&peer)->sin_addr.s_addr, 4);
        } else if (peer.ss_family == AF_INET6) {
            memcpy(peer_ip, ((struct sockaddr_in6 *)&peer)->sin6_addr.s6_addr, 16);
        }

        sys_set_timeouts(fd, WEBGATE_IO_TIMEOUT_MS);
        WebGate_HandleConnection(gate, fd, peer_ip);
        sys_shutdown(fd, SYS_SHUT_BOTH);
        sys_closesocket(fd);
    }
}

static void WebGate_ThreadMain(void *param)
{
    WebGate_Serve((WebGate *)param);
}

int WebGate_Start(WebGate *gate, uint16_t port)
{
    int err;
    if ((err = WebGate_Listen(gate, port)) != 0) {
        return err;
    }

    if ((err = sys_thread_create(&gate->thread, WebGate_ThreadMain, gate)) != 0) {
        log_error("webgate: couldn't start the thread (err: %d)", err);
        sys_closesocket(gate->listen_fd);
        gate->listening = false;
        return ERR_UNSUCCESSFUL;
    }

    return 0;
}

void WebGate_Stop(WebGate *gate)
{
    if (!gate->listening) {
        return;
    }
    // The shutdown wakes up the blocked accept. The socket is only closed once
    // the thread is gone so it never accepts on a reused descriptor.
    gate->stopping = true;
    sys_shutdown(gate->listen_fd, SYS_SHUT_BOTH);
#if PLATFORM_WINDOWS
    // Windows doesn't wake up accept on shutdown, only on close.
    sys_closesocket(gate->listen_fd);
    sys_thread_join(&gate->thread);
#else
    sys_thread_join(&gate->thread);
    sys_closesocket(gate->listen_fd);
#endif
    gate->listening = false;
    log_info("webgate: stopped");
}
