#define IPV4_MAX_LENGTH sizeof("123.123.123.123:65535")
#define IPV6_MAX_LENGTH sizeof("[e9c2:e2e3:ea8b:9f36:e151:9b65:b631:c87d]:65535")
#define AUTH_READ_CHUNK_SIZE 4096

mbedtls_mpi prime_modulus;
mbedtls_mpi server_private;

void arc4_hash(const uint8_t *key, uint8_t *digest)
{
    uint32_t A = 0x67452301;
    uint32_t B = 0xEFCDAB89;
    uint32_t C = 0x98BADCFE;
    uint32_t D = 0x10325476;
    uint32_t E = 0xC3D2E1F0;
    uint32_t F;

    uint32_t input[5];
    input[0] = le32dec(&key[0]);
    input[1] = le32dec(&key[4]);
    input[2] = le32dec(&key[8]);
    input[3] = le32dec(&key[12]);
    input[4] = le32dec(&key[16]);

    F = (D ^ (B & (C ^ D)));
    E += input[0] + ROL32(A, 5) + F + 0x5A827999;
    B = ROL32(B, 30);

    F = (C ^ (A & (B ^ C)));
    D += input[1] + ROL32(E, 5) + F + 0x5A827999;
    A = ROL32(A, 30);

    F = (B ^ (E & (A ^ B)));
    C += input[2] + ROL32(D, 5) + F + 0x5A827999;
    E = ROL32(E, 30);

    F = (B ^ C ^ D);
    E += input[3] + ROL32(A, 5) + F + 0x6ED9EBA1;
    B = ROL32(B, 30);

    F = (A ^ B ^ C);
    D += input[4] + ROL32(E, 5) + F + 0x6ED9EBA1;
    A = ROL32(A, 30);

    le32enc(&digest[0], input[0] + A);
    le32enc(&digest[4], input[1] + B);
    le32enc(&digest[8], input[2] + C);
    le32enc(&digest[12], input[3] + D);
    le32enc(&digest[16], input[4] + E);
}

// For log lines. `header` may or may not have AUTH_CMSG_MASK set.
static const char* AuthSrv_CmsgName(uint16_t header)
{
    switch (header | AUTH_CMSG_MASK) {
    case AUTH_CMSG_HEARTBEAT:                 return "HEARTBEAT";
    case AUTH_CMSG_SEND_COMPUTER_INFO:        return "SEND_COMPUTER_INFO";
    case AUTH_CMSG_SEND_COMPUTER_HASH:        return "SEND_COMPUTER_HASH";
    case AUTH_CMSG_ACCOUNT_CREATE:            return "ACCOUNT_CREATE";
    case AUTH_CMSG_ACCOUNT_LOGIN:             return "ACCOUNT_LOGIN";
    case AUTH_CMSG_DELETE_CHARACTER:          return "DELETE_CHARACTER";
    case AUTH_CMSG_UPDATE_CHARACTER_SETTINGS: return "UPDATE_CHARACTER_SETTINGS";
    case AUTH_CMSG_CHANGE_PLAY_CHARACTER:     return "CHANGE_PLAY_CHARACTER";
    case AUTH_CMSG_DISCONNECT:                return "DISCONNECT";
    case AUTH_CMSG_SET_PLAYER_STATUS:         return "SET_PLAYER_STATUS";
    case AUTH_CMSG_FRIEND_ADD:                return "FRIEND_ADD";
    case AUTH_CMSG_ADD_ACCESS_KEY:            return "ADD_ACCESS_KEY";
    case AUTH_CMSG_SETTING_UPDATE_CONTENT:    return "SETTING_UPDATE_CONTENT";
    case AUTH_CMSG_SETTING_UPDATE_SIZE:       return "SETTING_UPDATE_SIZE";
    case AUTH_CMSG_REQUEST_GUILD_HALL:        return "REQUEST_GUILD_HALL";
    case AUTH_CMSG_ACCEPT_EULA:               return "ACCEPT_EULA";
    case AUTH_CMSG_REQUEST_GAME_INSTANCE:     return "REQUEST_GAME_INSTANCE";
    case AUTH_CMSG_ASK_SERVER_RESPONSE:       return "ASK_SERVER_RESPONSE";
    case AUTH_CMSG_PORTAL_ACCOUNT_LOGIN:      return "PORTAL_ACCOUNT_LOGIN";
    default:                                  return "?";
    }
}

static const char* AuthSrv_SmsgName(uint16_t header)
{
    switch (header) {
    case AUTH_SMSG_HEARTBEAT:              return "HEARTBEAT";
    case AUTH_SMSG_SESSION_INFO:           return "SESSION_INFO";
    case AUTH_SMSG_REQUEST_RESPONSE:       return "REQUEST_RESPONSE";
    case AUTH_SMSG_CHARACTER_INFO:         return "CHARACTER_INFO";
    case AUTH_SMSG_GAME_SERVER_INFO:       return "GAME_SERVER_INFO";
    case AUTH_SMSG_FRIEND_UPDATE_INFO:     return "FRIEND_UPDATE_INFO";
    case AUTH_SMSG_FRIEND_UPDATE_STATUS:   return "FRIEND_UPDATE_STATUS";
    case AUTH_SMSG_WHISPER_RECEIVED:       return "WHISPER_RECEIVED";
    case AUTH_SMSG_ACCOUNT_INFO:           return "ACCOUNT_INFO";
    case AUTH_SMSG_FRIEND_STREAM_END:      return "FRIEND_STREAM_END";
    case AUTH_SMSG_ACCOUNT_SETTINGS:       return "ACCOUNT_SETTINGS";
    case AUTH_SMSG_FRIEND_UPDATE_LOCATION: return "FRIEND_UPDATE_LOCATION";
    case AUTH_SMSG_SERVER_RESPONSE:        return "SERVER_RESPONSE";
    default:                               return "?";
    }
}

static const char* AuthSrv_ConnStateName(int state)
{
    switch (state) {
    case ConnState_AwaitHello:       return "AwaitHello";
    case ConnState_AwaitKeyExchange: return "AwaitKeyExchange";
    case ConnState_AwaitDone:        return "AwaitDone";
    default:                         return "?";
    }
}

void Connection_Free(Connection *conn)
{
    IoSource_free(&conn->source);
}

void Connection_RemoveIncoming(Connection *conn, size_t count)
{
    if (count < conn->n_incoming) {
        size_t rem = conn->n_incoming - count;
        memmove(conn->incoming, &conn->incoming[count], rem);
        conn->n_incoming = rem;
    } else {
        conn->n_incoming = 0;
    }
}

int Connection_ReadVersion(Connection *conn)
{
    size_t consumed = 0;
    const uint8_t *data = conn->incoming;
    size_t size = conn->n_incoming;

    uint32_t header;
    if (!read_u32(data, size, &header, &consumed)) {
        return ERR_WOULDBLOCK;
    }

    if (header == AUTH_CMSG_VERSION_HEADER) {
        if (size < sizeof(AUTH_CMSG_VERSION)) {
            return ERR_WOULDBLOCK;
        }

        AUTH_CMSG_VERSION version;
        version.header = header;
        if (!read_u32(data, size, &version.version, &consumed) ||
            !read_u32(data, size, &version.h0008, &consumed) ||
            !read_u32(data, size, &version.h000C, &consumed))
        {
            return ERR_WOULDBLOCK;
        }

        Connection_RemoveIncoming(conn, consumed);
        conn->state = ConnState_AwaitKeyExchange;
        conn->type = ConnType_Auth;
        conn->auth_version = version;
        return ERR_OK;
    } else if (header == GAME_CMSG_VERSION_HEADER) {
        if (size < sizeof(GAME_CMSG_VERSION)) {
            return ERR_WOULDBLOCK;
        }

        GAME_CMSG_VERSION version;
        version.header = header;
        if (!read_u32(data, size, &version.version, &consumed) ||
            !read_u32(data, size, &version.h0008, &consumed) ||
            !read_u32(data, size, &version.map_token, &consumed) ||
            !read_u32(data, size, &version.map_id, &consumed) ||
            !read_u32(data, size, &version.player_token, &consumed) ||
            !read_array_u8_exact(data, size, version.account_uuid, sizeof(version.account_uuid), &consumed) ||
            !read_array_u8_exact(data, size, version.character_uuid, sizeof(version.character_uuid), &consumed) ||
            !read_u32(data, size, &version.h0038, &consumed) ||
            !read_u32(data, size, &version.h003C, &consumed))
        {
            return ERR_WOULDBLOCK;
        }

        Connection_RemoveIncoming(conn, consumed);
        conn->state = ConnState_AwaitKeyExchange;
        conn->type = ConnType_Game;
        conn->game_version = version;
        return ERR_OK;
    } else if (header == CTRL_CMSG_VERSION_HEADER) {
        if (size < sizeof(CTRL_CMSG_VERSION)) {
            return ERR_WOULDBLOCK;
        }

        CTRL_CMSG_VERSION version;
        version.header = header;

        Connection_RemoveIncoming(conn, consumed);
        conn->state = ConnState_AwaitDone;
        conn->type = ConnType_Ctrl;
        conn->ctrl_version = version;
        return ERR_OK;
    } else {
        log_warn("Connection %04" PRIXPTR " sent an unknown version header 0x%08" PRIX32, conn->token, header);
        return ERR_BAD_USER_DATA;
    }
}

int Connection_DoKeyExchange(Connection *conn)
{
    int err;

    size_t consumed = 0;
    const uint8_t *data = conn->incoming;
    size_t size = conn->n_incoming;

    MSG_CLIENT_SEED client_seed;
    if (!read_u16(data, size, &client_seed.header, &consumed) ||
        !read_array_u8_exact(data, size, client_seed.seed, sizeof(client_seed.seed), &consumed))
    {
        return ERR_WOULDBLOCK;
    }

    if (client_seed.header != CMSG_CLIENT_SEED_HEADER) {
        log_warn(
            "Connection %04" PRIXPTR " sent seed header 0x%04" PRIX16 " instead of 0x%04X",
            conn->token, client_seed.header, CMSG_CLIENT_SEED_HEADER);
        return ERR_BAD_USER_DATA;
    }

    Connection_RemoveIncoming(conn, consumed);

    mbedtls_mpi client_public;
    mbedtls_mpi_init(&client_public);
    if ((err = mbedtls_mpi_read_binary_le(&client_public, client_seed.seed, sizeof(client_seed.seed))) != 0) {
        log_error("mbedtls_mpi_read_binary_le failed on client public key, err: %d", err);
        mbedtls_mpi_free(&client_public);
        return ERR_UNSUCCESSFUL;
    }

    mbedtls_mpi shared_secret;
    mbedtls_mpi_init(&shared_secret);
    if ((err = mbedtls_mpi_exp_mod(&shared_secret, &client_public, &server_private, &prime_modulus, NULL)) != 0) {
        log_error("mbedtls_mpi_exp_mod failed, couldn't compute shared secret, err: %d", err);
        mbedtls_mpi_free(&client_public);
        mbedtls_mpi_free(&shared_secret);
        return ERR_UNSUCCESSFUL;
    }

    uint8_t shared_secret_bytes[64];
    err = mbedtls_mpi_write_binary_le(&shared_secret, shared_secret_bytes, sizeof(shared_secret_bytes));
    mbedtls_mpi_free(&client_public);
    mbedtls_mpi_free(&shared_secret);

    if (err != 0) {
        log_error("mbedtls_mpi_write_binary_le failed, err: %d", err);
        return ERR_UNSUCCESSFUL;
    }

    if ((err = sys_getrandom(conn->master_secret, sizeof(conn->master_secret))) != 0) {
        log_error("sys_getrandom failed, err: %d", err);
        return ERR_UNSUCCESSFUL;
    }

    MSG_SERVER_SEED server_seed;
    STATIC_ASSERT(sizeof(conn->master_secret) == sizeof(server_seed.seed));
    server_seed.header = SMSG_SERVER_SEED_HEADER;
    for (size_t idx = 0; idx < sizeof(server_seed.seed); ++idx) {
        server_seed.seed[idx] = conn->master_secret[idx] ^ shared_secret_bytes[idx];
    }

    // @Cleanup: Only works on little endian machine.
    size_t bytes_sent;
    const uint8_t *bytes = (const uint8_t *)&server_seed;
    if ((err = sys_send(conn->source.socket, bytes, sizeof(server_seed), &bytes_sent)) != 0) {
        log_error("Failed to send %zu bytes, err: %d", sizeof(server_seed), err);
        return ERR_UNSUCCESSFUL;
    }

    if (bytes_sent != sizeof(server_seed)) {
        log_error("Failed to send %zu bytes, only %zu were sent", sizeof(server_seed), bytes_sent);
        return ERR_UNSUCCESSFUL;
    }

    log_debug("Connection %04" PRIXPTR " key exchange done, sent the server seed", conn->token);
    conn->state = ConnState_AwaitDone;
    return ERR_OK;
}

void AuthConnection_Free(AuthConnection *conn)
{
    IoSource_free(&conn->source);
    array_free(&conn->incoming);
    array_free(&conn->outgoing);
    arc4_free(&conn->cipher_enc);
    arc4_free(&conn->cipher_dec);
    array_free(&conn->messages);
    array_free(&conn->characters);
}

AuthSrvMsg* AuthConnection_BuildMsg(AuthConnection *conn, uint16_t header)
{
    memset(&conn->srv_msg, 0, sizeof(conn->srv_msg));
    conn->srv_msg.header = header;
    return &conn->srv_msg;
}

int AuthConnection_FlushOutgoingBuffer(AuthConnection *conn)
{
    int err;
    size_t bytes_sent;
    if ((err = sys_send(conn->source.socket, conn->outgoing.ptr, conn->outgoing.len, &bytes_sent)) != 0) {
        if (sys_would_block(err)) {
            conn->writable = false;
            return ERR_OK;
        }

        log_error("Failed to send %zu bytes, err: %d", conn->outgoing.len, err);
        return ERR_UNSUCCESSFUL;
    }

    log_trace("Flushed %zu of %zu bytes to %04" PRIXPTR, bytes_sent, conn->outgoing.len, conn->token);

    if (bytes_sent != conn->outgoing.len) {
        conn->writable = false;
        array_remove_range_ordered(&conn->outgoing, 0, bytes_sent);
    } else {
        array_clear(&conn->outgoing);
    }

    return ERR_OK;
}

int AuthConnection_SendMessage(AuthConnection *conn, AuthSrvMsg *msg, size_t size)
{
    int err;

    // We may want to send packet in response to packets after we close the socket,
    // because we keep processing all packets we received. In this case, we just
    // skip writing any data.
    if (conn->source.socket == 0) {
        log_debug(
            "Not sending %s (%" PRIu16 ") to %04" PRIXPTR ", the socket is closed",
            AuthSrv_SmsgName(msg->header), msg->header, conn->token);
        return ERR_OK;
    }

    assert(msg->header < ARRAY_SIZE(AUTH_SMSG_FORMATS));
    MsgFormat format = AUTH_SMSG_FORMATS[msg->header];

    size_t size_before = array_size(&conn->outgoing);

    uint8_t *dst;
    if ((dst = array_push(&conn->outgoing, MSG_MAX_BUFFER_SIZE)) == NULL) {
        return ERR_OUT_OF_MEMORY;
    }

    size_t written;
    if ((err = pack_msg(format, &written, msg->buffer, size, dst, MSG_MAX_BUFFER_SIZE)) != 0) {
        // The callers ignore this error so the message is silently dropped.
        log_error(
            "Couldn't pack %s (%" PRIu16 ") for %04" PRIXPTR ", err: %d. The message isn't sent",
            AuthSrv_SmsgName(msg->header), msg->header, conn->token, err);
        array_shrink(&conn->outgoing, size_before);
        return err;
    }

    MsgTrace_Log(MsgChannel_Auth, false, 0, conn->token, &format, msg->buffer, size, dst, written);

    if (msg->header == AUTH_SMSG_HEARTBEAT) {
        log_trace("Sending HEARTBEAT to %04" PRIXPTR, conn->token);
    } else {
        log_debug(
            "Sending %s (%" PRIu16 ", %zu bytes) to %04" PRIXPTR,
            AuthSrv_SmsgName(msg->header), msg->header, written, conn->token);
    }

    array_shrink(&conn->outgoing, size_before + written);
    arc4_crypt_inplace(&conn->cipher_enc, dst, written);
    return ERR_OK;
}

int AuthSrv_Setup(AuthSrv *srv)
{
    int err;

    unsigned char random_key[32];
    if ((err = sys_getrandom(random_key, 32)) != 0) {
        log_error("Failed to get %zu random bytes", sizeof(random_key));
        return err;
    }

    memset(srv, 0, sizeof(*srv));

    if ((err = iocp_setup(&srv->iocp)) != 0) {
        return err;
    }

    // @Cleanup: How to move that out.
    const char *path = Db_DefaultPath();
    if ((err = Db_Open(&srv->database, path)) != 0) {
        iocp_free(&srv->iocp);
        return ERR_UNSUCCESSFUL;
    }

    random_init(&srv->random, random_key);
    return 0;
}

void AuthSrv_Free(AuthSrv *srv)
{
    iocp_free(&srv->iocp);
    stbds_hmfree(srv->objects);
    array_free(&srv->objects_with_event);
    array_free(&srv->objects_to_remove);
    array_free(&srv->events);
    mbedtls_chacha20_free(&srv->random);
    Db_Close(&srv->database);
    stbds_hmfree(srv->accounts);
    stbds_hmfree(srv->games);
}

bool AuthSrv_IssueNextToken(AuthSrv *srv, uintptr_t *result)
{
    if (++srv->last_token_issued == UINTPTR_MAX) {
        log_error("Can't issue any more token, all values were exhausted");
        return false;
    }

    *result = srv->last_token_issued;
    return true;
}

IoObject *AuthSrv_GetObject(AuthSrv *srv, uintptr_t token)
{
    ptrdiff_t idx;
    if ((idx = stbds_hmgeti(srv->objects, token)) == -1) {
        return NULL;
    }
    return &srv->objects[(size_t)idx].value;
}

AuthConnection *AuthSrv_GetAuthConnection(AuthSrv *srv, uintptr_t token)
{
    IoObject *obj = AuthSrv_GetObject(srv, token);
    if (obj == NULL || obj->type != IoObjectType_AuthConnection) {
        return NULL;
    }
    return &obj->auth_connection;
}

static bool AuthSrv_IsLocalNetwork(const SocketAddr *addr)
{
    if (addr->af != AddressFamily_V4) {
        return false;
    }
    const uint8_t *b = addr->v4.bytes;
    return b[0] == 127 || b[0] == 10 ||
           (b[0] == 172 && (b[1] & 0xF0) == 16) ||
           (b[0] == 192 && b[1] == 168);
}

// The game server address sent to the client of `conn`. A client on this
// computer or the local network gets the address it reached the server on so
// it doesn't depend on the router forwarding traffic back in. Anyone else gets
// the public address. `conn` may be NULL if the client is gone.
SocketAddr AuthSrv_GameAddressFor(AuthSrv *srv, const AuthConnection *conn)
{
    SocketAddr result = SocketAddr_LocalHostV4();
    if (conn != NULL && AuthSrv_IsLocalNetwork(&conn->peer_addr) && conn->local_addr.af == AddressFamily_V4) {
        memcpy(result.v4.bytes, conn->local_addr.v4.bytes, sizeof(result.v4.bytes));
    } else if (srv->has_public_address) {
        memcpy(result.v4.bytes, srv->public_address.v4.bytes, sizeof(result.v4.bytes));
    } else if (conn != NULL && conn->local_addr.af == AddressFamily_V4) {
        memcpy(result.v4.bytes, conn->local_addr.v4.bytes, sizeof(result.v4.bytes));
    }
    return result;
}

GlobalAccountRegistry* AuthSrv_GetAccount(AuthSrv *srv, GmUuid account_id);

// The auth connection of the account if it's still open.
static AuthConnection* AuthSrv_GetAccountAuthConnection(AuthSrv *srv, GmUuid account_id)
{
    GlobalAccountRegistry *account;
    if ((account = AuthSrv_GetAccount(srv, account_id)) == NULL) {
        return NULL;
    }
    return AuthSrv_GetAuthConnection(srv, account->auth_conn_token);
}

CtrlConnection *AuthSrv_GetCtrlConnection(AuthSrv *srv, uintptr_t token)
{
    IoObject *obj = AuthSrv_GetObject(srv, token);
    if (obj == NULL || obj->type != IoObjectType_CtrlConnection) {
        return NULL;
    }
    return &obj->ctrl_connection;
}

GlobalAccountRegistry* AuthSrv_GetAccount(AuthSrv *srv, GmUuid account_id)
{
    ptrdiff_t idx;
    if ((idx = stbds_hmgeti(srv->accounts, account_id)) == -1) {
        return NULL;
    }
    return &srv->accounts[(size_t)idx];
}

void AuthSrv_MarkAccountAuthDisconnected(AuthSrv *srv, GmUuid account_id)
{
    GlobalAccountRegistry *account;
    if ((account = AuthSrv_GetAccount(srv, account_id)) != NULL) {
        account->auth_conn_token = 0;
        if (account->current_server_id == 0) {
            stbds_hmdel(srv->accounts, account_id);
        }
    }
}

void AuthSrv_MarkAccountGameDisconnected(AuthSrv *srv, GmUuid account_id)
{
    GlobalAccountRegistry *account;
    if ((account = AuthSrv_GetAccount(srv, account_id)) != NULL) {
        account->current_server_id = 0;
        account->current_player_id = 0;
        if (account->auth_conn_token == 0) {
            stbds_hmdel(srv->accounts, account_id);
        }
    }
}

GlobalAccountRegistry* AuthSrv_AddConnectedAccount(AuthSrv *srv, GmUuid account_id)
{
    GlobalAccountRegistry connected = {0};
    connected.key = account_id;
    stbds_hmputs(srv->accounts, connected);
    return &srv->accounts[stbds_temp(srv->accounts - 1)];
}

void AuthSrv_KillAuthConnectionByToken(AuthSrv *srv, uintptr_t token)
{
    IoObject *object;
    if ((object = AuthSrv_GetObject(srv, token)) == NULL) {
        return;
    }

    switch (object->type) {
    case IoObjectType_AuthConnection:
        AuthConnection_Free(&object->auth_connection);
        *object = (IoObject){0};
        array_add(&srv->objects_to_remove, token);
        break;
    case IoObjectType_CtrlConnection:
        CtrlConn_Free(&object->ctrl_connection);
        *object = (IoObject){0};
        break;
    default:
        abort();
    }
}

void AuthSrv_CloseAuthConnection(AuthSrv *srv, AuthConnection *conn)
{
    log_info("Closing auth connection %04" PRIXPTR " (%zu bytes unsent)", conn->token, conn->outgoing.len);
    IoSource_reset(&conn->source);
    array_clear(&conn->outgoing);
    array_add(&srv->objects_to_remove, conn->token);
    AuthSrv_MarkAccountAuthDisconnected(srv, conn->account_id);
}

void AuthSrv_CloseCtrlConnection(AuthSrv *srv, CtrlConnection *conn)
{
    IoSource_reset(&conn->source);
    array_clear(&conn->outgoing);
    array_add(&srv->objects_to_remove, conn->token);
}

void AuthSrv_GetMessages(AuthSrv *srv, AuthConnection *conn)
{
    int err;
    uint16_t header;
    size_t total_consumed = 0;

    while (sizeof(header) <= (conn->incoming.len - total_consumed)) {
        const uint8_t *input = &conn->incoming.ptr[total_consumed];
        size_t size = conn->incoming.len - total_consumed;

        header = le16dec(input) & ~AUTH_CMSG_MASK;
        if (ARRAY_SIZE(AUTH_CMSG_FORMATS) <= header) {
            log_warn(
                "Client %04" PRIXPTR " sent message header %" PRIu16 " (raw 0x%04" PRIX16 ") which is out of range, closing",
                conn->token, header, le16dec(input));
            AuthSrv_CloseAuthConnection(srv, conn);
            break;
        }

        MsgFormat format = AUTH_CMSG_FORMATS[header];

        size_t consumed;
        AuthCliMsg *msg = malloc(sizeof(*msg));
        if ((err = unpack_msg(format, &consumed, input, size, msg->buffer, sizeof(msg->buffer))) != 0) {
            free(msg);

            if (err != ERR_NOT_ENOUGH_DATA) {
                log_warn(
                    "Received invalid %s (%" PRIu16 ") from client %04" PRIXPTR " (%zu bytes buffered), err: %d",
                    AuthSrv_CmsgName(header), header, conn->token, size, err);
                AuthSrv_CloseAuthConnection(srv, conn);
            } else {
                log_trace(
                    "Waiting for more data for %s (%" PRIu16 ") from %04" PRIXPTR " (%zu bytes buffered)",
                    AuthSrv_CmsgName(header), header, conn->token, size);
            }

            break;
        }

        MsgTrace_Log(MsgChannel_Auth, true, 0, conn->token, &format, msg->buffer, format.unpack_size, input, consumed);
        array_add(&conn->messages, msg);
        total_consumed += consumed;
    }

    array_remove_range_ordered(&conn->incoming, 0, total_consumed);
}

void AuthSrv_PeerDisconnected(AuthSrv *srv, AuthConnection *conn)
{
    size_t count = array_size(&conn->messages);
    if (count != 0 && array_at(&conn->messages, count - 1) == NULL) {
        log_warn("Tried to peer disconnect twice");
        return;
    }

    log_info("Client %04" PRIXPTR " disconnected", conn->token);
    AuthSrv_GetMessages(srv, conn);
    array_add(&conn->messages, NULL);
    AuthSrv_CloseAuthConnection(srv, conn);
}

void AuthSrv_SendSessionInfo(AuthSrv *srv, AuthConnection *conn)
{
    random_get_bytes(&srv->random, &conn->server_salt, sizeof(conn->server_salt));
    AuthSrvMsg *msg = AuthConnection_BuildMsg(conn, AUTH_SMSG_SESSION_INFO);
    msg->session_info.server_salt = conn->server_salt;

    AuthConnection_SendMessage(conn, msg, sizeof(msg->session_info));
}

void AuthSrv_SendRequestResponse(AuthConnection *conn, uint32_t req_id, uint32_t status)
{
    AuthSrvMsg *msg = AuthConnection_BuildMsg(conn, AUTH_SMSG_REQUEST_RESPONSE);
    msg->request_response.req_id = req_id;
    msg->request_response.status = status;

    AuthConnection_SendMessage(conn, msg, sizeof(msg->request_response));
}

void AuthSrv_SendAccountInfo(AuthConnection *conn, uint32_t req_id)
{
    static const uint8_t features[] = "\x01\x00\x04\x00\x57\x00\x01\x00";
    //                                           ^^ Number of slots. (2 are unaccounted for)

    AuthSrvMsg *msg = AuthConnection_BuildMsg(conn, AUTH_SMSG_ACCOUNT_INFO);
    msg->account_info.req_id = req_id;
    msg->account_info.h0006 = 0;
    msg->account_info.h000A = 4;
    memcpy_literal(msg->account_info.h000E, "\x3F\x00\x00\x00\x00\x00\x00\x00");
    memcpy_literal(msg->account_info.h0016, "\x80\x3F\x42\x00\x83\x00\x0C\x02"); // control which campaigns are owned.
    uuid_enc_le(msg->account_info.account_uuid, &conn->account_id);
    // The client plays this character unless it sends CHANGE_PLAY_CHARACTER.
    // It must be the one REQUEST_GAME_INSTANCE registers or the game server
    // rejects the connection.
    if (conn->selected_character_idx < conn->characters.len) {
        uuid_enc_le(msg->account_info.character_uuid, &conn->characters.ptr[conn->selected_character_idx].char_id);
    }
    msg->account_info.h003E = 8;
    msg->account_info.n_unk4 = sizeof(features) - 1;
    memcpy(msg->account_info.unk4, features, msg->account_info.n_unk4);
    msg->account_info.account_flags = AUTH_ACCOUNT_FLAGS_DEFAULT;
    if (!conn->show_login_message) {
        msg->account_info.account_flags |= AUTH_ACCOUNT_FLAG_EULA_ACCEPTED;
    }
    msg->account_info.unk5 = 3;

    AuthConnection_SendMessage(conn, msg, sizeof(msg->account_info));
}

// The client takes the first character it receives as the one it plays and
// selects it on the character screen. It only sends CHANGE_PLAY_CHARACTER when
// the player picks another one so the selected character must be sent first.
void AuthSrv_SendCharactersInfo(AuthConnection *conn, uint32_t req_id)
{
    DbCharacterArray characters = conn->characters;
    size_t first = conn->selected_character_idx < characters.len ? conn->selected_character_idx : 0;
    for (size_t i = 0; i < characters.len; ++i) {
        size_t idx = i == 0 ? first : (i <= first ? i - 1 : i);
        DbCharacter *ch = &characters.ptr[idx];

        AuthSrvMsg *msg = AuthConnection_BuildMsg(conn, AUTH_SMSG_CHARACTER_INFO);
        msg->character_info.req_id = req_id;
        uuid_enc_le(msg->character_info.uuid, &ch->char_id);
        // msg.character_info.unk0 = ;
        msg->character_info.n_name = (uint32_t)ch->charname.len;
        STATIC_ASSERT(sizeof(msg->character_info.name) == sizeof(ch->charname.buf));
        memcpy_u16(msg->character_info.name, ch->charname.buf, ch->charname.len);

        CharacterSettings settings = CharacterSettings_FromDbCharacter(ch);
        STATIC_ASSERT(sizeof(settings) <= sizeof(msg->character_info.extended));
        msg->character_info.n_extended = sizeof(settings);
        memcpy(msg->character_info.extended, &settings, sizeof(settings));
        AuthConnection_SendMessage(conn, msg, sizeof(msg->character_info));
    }
}

// The account settings hold the positions of the windows and other client
// options. A new account has none so the client lays out the HUD with its own
// defaults. OpenTyria doesn't save the settings the client sends back (see
// AuthSrv_HandleSettingUpdateContent) so every account gets the defaults.
void AuthSrv_SendAccountSettings(AuthConnection *conn, uint32_t req_id)
{
    AuthSrv_AccountSettings *msg = &AuthConnection_BuildMsg(conn, AUTH_SMSG_ACCOUNT_SETTINGS)->account_settings;
    msg->req_id = req_id;
    msg->n_data = 0;

    AuthConnection_SendMessage(conn, &conn->srv_msg, sizeof(*msg));
}

// The ACCOUNT_INFO the official servers send in reply to CHANGE_PLAY_CHARACTER.
// It differs from the one sent at login: h000E, h0016, and the feature list are
// empty, h003E is 3, and unk5 is 0. `character_uuid` is the selected character.
void AuthSrv_SendPlayCharacterAccountInfo(AuthConnection *conn, uint32_t req_id, GmUuid char_id)
{
    AuthSrvMsg *msg = AuthConnection_BuildMsg(conn, AUTH_SMSG_ACCOUNT_INFO);
    msg->account_info.req_id = req_id;
    msg->account_info.h0006 = 0;
    msg->account_info.h000A = 4;
    memset(msg->account_info.h000E, 0, sizeof(msg->account_info.h000E));
    memset(msg->account_info.h0016, 0, sizeof(msg->account_info.h0016));
    uuid_enc_le(msg->account_info.account_uuid, &conn->account_id);
    uuid_enc_le(msg->account_info.character_uuid, &char_id);
    msg->account_info.h003E = 3;
    msg->account_info.n_unk4 = 0;
    msg->account_info.account_flags = AUTH_ACCOUNT_FLAGS_DEFAULT;
    if (!conn->show_login_message) {
        msg->account_info.account_flags |= AUTH_ACCOUNT_FLAG_EULA_ACCEPTED;
    }
    msg->account_info.unk5 = 0;

    AuthConnection_SendMessage(conn, msg, sizeof(msg->account_info));
}

void AuthSrv_SendFriendStreamEnd(AuthConnection *conn, uint32_t req_id)
{
    AuthSrvMsg *msg = AuthConnection_BuildMsg(conn, AUTH_SMSG_FRIEND_STREAM_END);
    msg->friend_stream_end.unk1 = req_id;
    msg->friend_stream_end.unk2 = req_id;
    AuthConnection_SendMessage(conn, msg, sizeof(msg->friend_stream_end));
}

void AuthSrv_SendHeartbeat(AuthConnection *conn)
{
    AuthSrvMsg *msg = AuthConnection_BuildMsg(conn, AUTH_SMSG_HEARTBEAT);
    msg->heartbeat.tick = 16;
    AuthConnection_SendMessage(conn, msg, sizeof(msg->heartbeat));
}

void AuthSrv_SendGameServerInfo(
    AuthConnection *conn,
    uint32_t   req_id,
    SocketAddr address,
    uint32_t   map_token,
    uint32_t   player_token,
    uint32_t   map_id)
{
    AuthSrvMsg *msg = AuthConnection_BuildMsg(conn, AUTH_SMSG_GAME_SERVER_INFO);
    msg->game_server_info.req_id = req_id;
    msg->game_server_info.map_token = map_token;
    msg->game_server_info.map_id = map_id;
    msg->game_server_info.player_token = player_token;

    switch (address.af)
    {
    case AddressFamily_V4:
        le16enc(&msg->game_server_info.host[0], AF_INET);
        be16enc(&msg->game_server_info.host[2], address.v4.port);
        memcpy(&msg->game_server_info.host[4], address.v4.bytes, sizeof(address.v4.bytes));
        break;
    case AddressFamily_V6:
        le16enc(&msg->game_server_info.host[0], AF_INET6);
        be16enc(&msg->game_server_info.host[2], address.v6.port);
        memcpy(&msg->game_server_info.host[4], address.v6.bytes, sizeof(address.v6.bytes));
        break;
    default:
        abort();
    }

    AuthConnection_SendMessage(conn, msg, sizeof(msg->game_server_info));
}

int AuthSrv_HandlePortalAccountLogin(AuthSrv *srv, AuthConnection *conn, AuthCliMsg *cli_msg)
{
    int err;

    assert(cli_msg->header == AUTH_CMSG_PORTAL_ACCOUNT_LOGIN);
    AuthSrv_PortalAccountLogin *msg = &cli_msg->portal_account_login;

    GmUuid session_id, user_id;
    uuid_dec_le(&user_id, msg->user_id);
    uuid_dec_le(&session_id, msg->session_id);

    log_info(
        "Portal login from %04" PRIXPTR ": user id: %U, session id: %U, req id: %" PRIu32,
        conn->token, &user_id, &session_id, msg->req_id);

    DbSession session;
    if ((err = Db_GetSession(&srv->database, user_id, session_id, &session)) != 0) {
        log_warn(
            "No session in the database for user id %U and session id %U (err: %d), sending GM_ERROR_AUTH_ERROR",
            &user_id, &session_id, err);
        AuthSrv_SendRequestResponse(conn, msg->req_id, GM_ERROR_AUTH_ERROR);
        return ERR_OK;
    }

    log_debug("Session found, account id: %U", &session.account_id);

    GlobalAccountRegistry *account;
    if ((account = AuthSrv_GetAccount(srv, session.account_id)) != NULL) {
        log_info("There was already a connection connected to the account, closing it");
        AuthSrv_KillAuthConnectionByToken(srv, account->auth_conn_token);
        account->auth_conn_token = conn->token;
    } else {
        account = AuthSrv_AddConnectedAccount(srv, session.account_id);
        account->auth_conn_token = conn->token;
    }

    conn->user_id = user_id;
    conn->session_id = session_id;
    conn->account_id = session.account_id;
    conn->connected = true;

    if ((err = Db_GetAccount(&srv->database, conn->account_id, &conn->account)) != 0) {
        log_warn("Couldn't load account %U (err: %d), sending GM_ERROR_NETWORK_ERROR", &conn->account_id, err);
        AuthSrv_SendRequestResponse(conn, msg->req_id, GM_ERROR_NETWORK_ERROR);
        AuthSrv_MarkAccountAuthDisconnected(srv, account->account_id);
        return ERR_OK;
    }

    array_clear(&conn->characters);
    if ((err = Db_GetCharacters(&srv->database, conn->account_id, &conn->characters)) != 0) {
        log_warn("Couldn't load the characters of account %U (err: %d), sending GM_ERROR_NETWORK_ERROR", &conn->account_id, err);
        AuthSrv_SendRequestResponse(conn, msg->req_id, GM_ERROR_NETWORK_ERROR);
        AuthSrv_MarkAccountAuthDisconnected(srv, account->account_id);
        return ERR_OK;
    }

    bool always_show = Db_AlwaysShowLoginMessage(&srv->database);
    conn->show_login_message = always_show || !conn->account.eula_accepted;

    log_info(
        "Account %U logged in on %04" PRIXPTR " with %zu characters (eula accepted: %d, always show login message: %d)",
        &conn->account_id, conn->token, conn->characters.len, (int)conn->account.eula_accepted, (int)always_show);

    for (size_t idx = 0; idx < conn->characters.len; ++idx) {
        DbCharacter *ch = &conn->characters.ptr[idx];
        if (uuid_equals(&ch->char_id, &conn->account.current_char_id)) {
            conn->selected_character_idx = idx;
            break;
        }
    }

    AuthSrv_SendCharactersInfo(conn, msg->req_id);
    AuthSrv_SendAccountSettings(conn, msg->req_id);
    AuthSrv_SendFriendStreamEnd(conn, msg->req_id);
    AuthSrv_SendAccountInfo(conn, msg->req_id);
    AuthSrv_SendRequestResponse(conn, msg->req_id, 0);
    return ERR_OK;
}

int AuthSrv_HandleAskServerResponse(AuthConnection *conn, AuthCliMsg *msg)
{
    assert(msg->header == AUTH_CMSG_ASK_SERVER_RESPONSE);
    uint32_t req_id = msg->ask_server_response.req_id;

    // The client probably waits for this before it connects to a game server
    // such as the character creation map after "Next" on a new character.
    AuthSrvMsg *reply = AuthConnection_BuildMsg(conn, AUTH_SMSG_SERVER_RESPONSE);
    reply->server_response.req_id = req_id;
    reply->server_response.value = 1;
    AuthConnection_SendMessage(conn, reply, sizeof(reply->server_response));

    AuthSrv_SendRequestResponse(conn, req_id, 0);
    return ERR_OK;
}

int AuthSrv_HandleSettingUpdateSize(AuthConnection *conn, AuthSrv_SettingUpdateSize *msg)
{
    conn->setting_update_pending = true;
    conn->setting_update_req_id = msg->req_id;
    conn->setting_update_size = msg->size;
    conn->setting_update_received = 0;

    if (msg->size == 0) {
        conn->setting_update_pending = false;
        AuthSrv_SendRequestResponse(conn, msg->req_id, 0);
    }
    return ERR_OK;
}

// The settings aren't saved. ACCOUNT_SETTINGS always sends none.
int AuthSrv_HandleSettingUpdateContent(AuthConnection *conn, AuthSrv_SettingUpdateContent *msg)
{
    if (!conn->setting_update_pending || msg->req_id != conn->setting_update_req_id) {
        log_warn(
            "Client %04" PRIXPTR " sent SETTING_UPDATE_CONTENT for request %" PRIu32 " without SETTING_UPDATE_SIZE",
            conn->token,
            msg->req_id);
        AuthSrv_SendRequestResponse(conn, msg->req_id, 0);
        return ERR_OK;
    }

    conn->setting_update_received += msg->n_data;
    if (conn->setting_update_size <= conn->setting_update_received) {
        conn->setting_update_pending = false;
        AuthSrv_SendRequestResponse(conn, msg->req_id, 0);
    }
    return ERR_OK;
}

int AuthSrv_HandleSetPlayerStatus(AuthConnection *conn, AuthCliMsg *msg)
{
    assert(msg->header == AUTH_CMSG_SET_PLAYER_STATUS);
    switch (msg->set_player_status.status) {
    case PlayerStatus_Offline:
    case PlayerStatus_Online:
    case PlayerStatus_DND:
    case PlayerStatus_Away:
    case PlayerStatus_Blank:
        conn->player_status = msg->set_player_status.status;
        return ERR_OK;
        break;
    default:
        log_warn(
            "Client %04" PRIXPTR ", sent an invalid status %" PRIu32,
            conn->token,
            msg->set_player_status.status
        );
        return ERR_BAD_USER_DATA;
    }
}

int AuthSrv_HandleChangePlayCharacter(AuthSrv *srv, AuthConnection *conn, AuthSrv_ChangeCharacter *msg)
{
    int err;
    assert(msg->header == AUTH_CMSG_CHANGE_PLAY_CHARACTER);

    if (!conn->connected) {
        AuthSrv_SendRequestResponse(conn, msg->req_id, GM_ERROR_DISCONNECTED);
        return ERR_OK;
    }

    array_clear(&conn->characters);
    if ((err = Db_GetCharacters(&srv->database, conn->account_id, &conn->characters)) != 0) {
        AuthSrv_SendRequestResponse(conn, msg->req_id, GM_ERROR_NETWORK_ERROR);
        return ERR_OK;
    }

    DbCharacterArray characters = conn->characters;
    for (size_t idx = 0; idx < characters.len; ++idx) {
        DbCharacter *ch = &characters.ptr[idx];
        if (ch->charname.len == msg->n_name &&
            memcmp_u16(ch->charname.buf, msg->name, ch->charname.len) == 0)
        {
            log_debug("Updating selected charcter to index %zu", idx);
            conn->selected_character_idx = idx;

            // Same order and values as the official servers.
            AuthSrvMsg *end = AuthConnection_BuildMsg(conn, AUTH_SMSG_FRIEND_STREAM_END);
            end->friend_stream_end.unk1 = msg->req_id;
            end->friend_stream_end.unk2 = 0;
            AuthConnection_SendMessage(conn, end, sizeof(end->friend_stream_end));
            AuthSrv_SendPlayCharacterAccountInfo(conn, msg->req_id, ch->char_id);
            AuthSrv_SendRequestResponse(conn, msg->req_id, 0);
            return ERR_OK;
        }
    }

    AuthSrv_SendRequestResponse(conn, msg->req_id, GM_ERROR_NETWORK_ERROR);
    return ERR_OK;
}

int AuthSrv_HandleRequestGameInstance(AuthSrv *srv, AuthConnection *conn, AuthCliMsg *cli_msg)
{
    int err;
    assert(cli_msg->header == AUTH_CMSG_REQUEST_GAME_INSTANCE);
    AuthSrv_RequestGameInstance *msg = &cli_msg->request_game_instance;

    if (!conn->connected) {
        AuthSrv_SendRequestResponse(conn, msg->req_id, GM_ERROR_DISCONNECTED);
        return ERR_OK;
    }

    GmDistrict district = {0};
    if ((err = MapType_FromInt(&district.map_type, msg->map_type)) != 0 ||
        (err = DistrictRegion_FromInt(&district.region, msg->region)) != 0 ||
        (err = DistrictLanguage_FromInt(&district.language, msg->language)) != 0)
    {
        log_error("Receive invalid client data from %04" PRIXPTR, conn->token);
        return ERR_BAD_USER_DATA;
    }

    // @Cleanup:
    // `DistrictLanguage_Unknown` should means we use what is in DB, but
    // we currently don't save this information. Falling back to default.
    if (district.language == DistrictLanguage_Unknown) {
        district.language = DistrictLanguage_Default;
    }

    district.map_id = cast_u16(msg->map_id);
    district.district_number = msg->district;

    // @Cleanup: We don't have a good support to find the right server right now.
    district.district_number = 0;

    if (conn->characters.len != 0 && !(conn->selected_character_idx < conn->characters.len)) {
        log_error("Client tried to join a server without a selected character");
        AuthSrv_SendRequestResponse(conn, msg->req_id, GM_ERROR_NETWORK_ERROR);
        return ERR_OK;
    }

    GlobalAccountRegistry *account;
    if ((account = AuthSrv_GetAccount(srv, conn->account_id)) == NULL) {
        log_error("Account expected to be account");
        AuthSrv_SendRequestResponse(conn, msg->req_id, GM_ERROR_NETWORK_ERROR);
        return ERR_OK;
    }

    // Map 0 sends the client to its map with INSTANCE_REDIRECT. The client
    // asks for that map before it leaves map 0.
    GameSrvMetadata *current = AuthSrvCtrl_GetGameSrvMetadata(srv, account->current_server_id);
    bool redirected = current != NULL && current->district.map_id == MapId_None;
    if (account->current_server_id != 0 && !redirected) {
        // @Cleanup: kick the client from the existing server and allow login.
        log_warn("We should kick the user from the server");
        AuthSrv_SendRequestResponse(conn, msg->req_id, GM_ERROR_NETWORK_ERROR);
        return ERR_OK;
    }

    // The client connects to the character creation map without a character
    // so the game server must not expect the selected one.
    GmUuid char_id = {0};
    if (district.map_type != MapType_CharacterCreation &&
        conn->selected_character_idx < conn->characters.len)
    {
        char_id = conn->characters.ptr[conn->selected_character_idx].char_id;
    }

    account->char_id = char_id;

    size_t idx;
    if (AuthSrvCtrl_FindCompatibleGameSrv(srv, district, &idx) != 0) {
        if (AuthSrvCtrl_CreateServer(srv, district, &idx) != 0) {
            log_error("Couldn't allocate an appropriate game server");
            AuthSrv_SendRequestResponse(conn, msg->req_id, GM_ERROR_NETWORK_ERROR);
            return ERR_OK;
        }
    }

    uint32_t player_token = random_uint32(&srv->random);

    GameSrvMetadata *metadata = &srv->games[idx];
    account->current_server_id = metadata->server_id;
    account->current_player_id = player_token;
    account->transferred = false;

    if (metadata->ctrl_conn == 0) {
        AuthTransfer *transfer = array_push(&metadata->pending_transfers, 1);
        transfer->type = AuthTransferType_Auth;
        transfer->auth.auth_conn_token = conn->token;
        transfer->auth.req_id = msg->req_id;
        transfer->auth.player_token = player_token;
        return ERR_OK;
    }

    SocketAddr address = AuthSrv_GameAddressFor(srv, conn);
    AuthSrv_SendGameServerInfo(
        conn,
        msg->req_id,
        address,
        metadata->server_id,
        player_token,
        metadata->district.map_id);
    AuthSrv_SendRequestResponse(conn, msg->req_id, 0);

    return ERR_OK;
}

void AuthSrvCtrl_SendCancelPlayerTransfer(CtrlConnection *conn)
{
    int err;

    CtrlMsg msg = {CtrlMsgId_CancelPlayerTransfer};
    if ((err = CtrlConn_WriteMessage(conn, &msg, sizeof(msg.CompletePlayerTransfer))) != 0) {
        log_error("Couldn't cancel player transfer");
    }
}

void AuthSrvCtrl_SendCompletePlayerTransfer(
    CtrlConnection *conn,
    uint32_t   player_id,
    GmUuid     char_id,
    SocketAddr address,
    uint32_t   map_token,
    uint32_t   player_token,
    GmDistrict district)
{
    int err;

    CtrlMsg msg = {CtrlMsgId_CompletePlayerTransfer};
    msg.CompletePlayerTransfer.player_id = player_id;
    msg.CompletePlayerTransfer.char_id = char_id;
    msg.CompletePlayerTransfer.address = address;
    msg.CompletePlayerTransfer.map_token = map_token;
    msg.CompletePlayerTransfer.player_token = player_token;
    msg.CompletePlayerTransfer.map_id = district.map_id;
    msg.CompletePlayerTransfer.map_type = district.map_type;
    msg.CompletePlayerTransfer.region = district.region;

    if ((err = CtrlConn_WriteMessage(conn, &msg, sizeof(msg.CompletePlayerTransfer))) != 0) {
        log_error("Couldn't complete player transfer");
    }
}

int AuthSrvCtrl_HandlePlayerLeft(AuthSrv *srv, CtrlConnection *conn, CtrlMsg_PlayerLeft *msg)
{
    // A player who's sent to another map (INSTANCE_REDIRECT or
    // TRANSFER_GAME_SERVER_INFO) leaves the old server after the account was
    // moved to the new one. Only the server the account is on disconnects it.
    GlobalAccountRegistry *account = AuthSrv_GetAccount(srv, msg->account_id);
    if (account != NULL && account->current_server_id != 0 && account->current_server_id != conn->server_id) {
        log_info(
            "Account %U left server %" PRIu32 " for server %" PRIu32,
            &msg->account_id, conn->server_id, account->current_server_id);
        return ERR_OK;
    }
    AuthSrv_MarkAccountGameDisconnected(srv, msg->account_id);
    return ERR_OK;
}

// An explorable instance closes once its last player left. Nobody else can
// join it (AuthSrvCtrl_FindCompatibleGameSrv) so it would only use memory and
// a thread. The game server quits when its control connection closes.
void AuthSrvCtrl_CloseInstanceIfEmpty(AuthSrv *srv, CtrlConnection *conn)
{
    GameSrvMetadata *metadata = AuthSrvCtrl_GetGameSrvMetadata(srv, conn->server_id);
    if (metadata == NULL || !MapType_IsExplorable(metadata->district.map_type) ||
        metadata->pending_transfers.len != 0)
    {
        return;
    }
    size_t n_accounts = stbds_hmlenu(srv->accounts);
    for (size_t idx = 0; idx < n_accounts; ++idx) {
        if (srv->accounts[idx].current_server_id == metadata->server_id) {
            return;
        }
    }

    log_info("Closing the empty instance of map %" PRIu16 " (server %" PRIu32 ")", metadata->district.map_id, metadata->server_id);
    array_free(&metadata->pending_transfers);
    stbds_hmdel(srv->games, metadata->server_id);
    AuthSrv_CloseCtrlConnection(srv, conn);
}

int AuthSrvCtrl_HandlerStartPlayerTransfer(AuthSrv *srv, CtrlConnection *conn, CtrlMsg_StartPlayerTransfer *msg)
{
    GlobalAccountRegistry *connected;
    if ((connected = AuthSrv_GetAccount(srv, msg->account_id)) == NULL) {
        log_error("Account expected to be connected");
        AuthSrvCtrl_SendCancelPlayerTransfer(conn);
        return ERR_OK;
    }

    size_t idx;
    if (AuthSrvCtrl_FindCompatibleGameSrv(srv, msg->district, &idx) != 0) {
        if (AuthSrvCtrl_CreateServer(srv, msg->district, &idx) != 0) {
            log_error("Couldn't allocate an appropriate game server");
            AuthSrvCtrl_SendCancelPlayerTransfer(conn);
            return ERR_OK;
        }
    }

    uint32_t player_token = random_uint32(&srv->random);

    GameSrvMetadata *metadata = &srv->games[idx];
    // The client connects to the new server with these tokens.
    connected->current_server_id = metadata->server_id;
    connected->current_player_id = player_token;
    connected->transferred = true;

    if (metadata->ctrl_conn == 0) {
        AuthTransfer *transfer = array_push(&metadata->pending_transfers, 1);
        transfer->type = AuthTransferType_Game;
        transfer->game.ctrl_conn_token = conn->token;
        transfer->game.player_id = msg->player_id;
        transfer->game.player_token = player_token;
        transfer->game.char_id = msg->char_id;
        transfer->game.account_id = msg->account_id;
        return ERR_OK;
    }

    SocketAddr address = AuthSrv_GameAddressFor(srv, AuthSrv_GetAccountAuthConnection(srv, msg->account_id));
    AuthSrvCtrl_SendCompletePlayerTransfer(
        conn,
        msg->player_id,
        msg->char_id,
        address,
        metadata->server_id,
        player_token,
        metadata->district);

    return ERR_OK;
}

void AuthSrv_CompleteGameTransfer(AuthSrv *srv, AuthTransfer transfer, uint32_t server_id, GmDistrict district)
{
    if (transfer.type == AuthTransferType_None) {
        log_warn("Unexpected transfer type 'AuthTransferType_None'");
    } else if (transfer.type == AuthTransferType_Auth) {
        AuthConnection *player_conn = AuthSrv_GetAuthConnection(srv, transfer.auth.auth_conn_token);
        if (player_conn == NULL) {
            log_warn("Connection %04" PRIXPTR " disconnected pending a transfer", transfer.auth.auth_conn_token);
            return;
        }

        SocketAddr address = AuthSrv_GameAddressFor(srv, player_conn);
        AuthSrv_SendGameServerInfo(
            player_conn,
            transfer.auth.req_id,
            address,
            server_id,
            transfer.auth.player_token,
            district.map_id);
        AuthSrv_SendRequestResponse(player_conn, transfer.auth.req_id, 0);
    } else if (transfer.type == AuthTransferType_Game) {
        CtrlConnection *ctrl_conn = AuthSrv_GetCtrlConnection(srv, transfer.game.ctrl_conn_token);
        if (ctrl_conn == NULL) {
            log_warn("Connection %04" PRIXPTR " disconnected pending a transfer", transfer.game.ctrl_conn_token);
            return;
        }

        SocketAddr address = AuthSrv_GameAddressFor(srv, AuthSrv_GetAccountAuthConnection(srv, transfer.game.account_id));
        AuthSrvCtrl_SendCompletePlayerTransfer(
            ctrl_conn,
            transfer.game.player_id,
            transfer.game.char_id,
            address,
            server_id,
            transfer.game.player_token,
            district);
    }
}

int AuthSrv_HandleClientHeartbeat(AuthConnection *conn, AuthCliMsg *cli_msg)
{
    assert(cli_msg->header == AUTH_CMSG_HEARTBEAT);
    AuthSrv_SendHeartbeat(conn);
    return ERR_OK;
}

int AuthSrv_HandleAcceptEula(AuthSrv *srv, AuthConnection *conn, AuthCliMsg *cli_msg)
{
    int err;
    assert(cli_msg->header == AUTH_CMSG_ACCEPT_EULA);

    // The client sends no request id and expects no response.
    log_info("Account %U accepted the EULA (value: %u)", &conn->account_id, (unsigned)cli_msg->accept_eula.value);
    if ((err = Db_UpdateEulaAccepted(&srv->database, conn->account_id, true)) != 0) {
        log_error("Failed to save the EULA acceptance of account %U", &conn->account_id);
        return ERR_OK;
    }

    conn->account.eula_accepted = true;
    return ERR_OK;
}

int AuthSrv_HandleAddAccessKey(AuthConnection *conn, AuthCliMsg *cli_msg)
{
    assert(cli_msg->header == AUTH_CMSG_ADD_ACCESS_KEY);
    AuthSrv_AddAccessKey *msg = &cli_msg->add_access_key;

    char buffer[sizeof(msg->key) + 1];
    if (!s16_to_ascii(buffer, sizeof(buffer), msg->key, msg->n_key)) {
        buffer[0] = 0;
    }

    log_info("Adding access key: '%s'", buffer);
    AuthSrv_SendRequestResponse(conn, msg->req_id, 0);
    return ERR_OK;
}

int AuthSrv_HandleDeleteCharacter(AuthSrv *srv, AuthConnection *conn, AuthSrv_DeleteCharacter *msg)
{
    int err;

    size_t idx;
    for (idx = 0; idx < conn->characters.len; ++idx) {
        DbCharacter *ch = &conn->characters.ptr[idx];
        if (msg->n_charname != ch->charname.len) {
            continue;
        }

        if (memeq_u16(msg->charname, ch->charname.buf, ch->charname.len)) {
            break;
        }
    }

    if (idx == conn->characters.len) {
        AuthSrv_SendRequestResponse(conn, msg->req_id, GM_ERROR_INVALID_CHARNAME);
        return ERR_OK;
    }

    DbCharacter *ch = &conn->characters.ptr[idx];
    if ((err = Db_DeleteCharacter(&srv->database, conn->account_id, ch->char_id)) != 0) {
        AuthSrv_SendRequestResponse(conn, msg->req_id, GM_ERROR_NETWORK_ERROR);
        return ERR_OK;
    }

    // Forget the character so a later request doesn't use its id. The
    // selection keeps pointing at the same character or falls back to the
    // first one when it was the deleted one.
    array_remove_ordered(&conn->characters, idx);
    if (idx < conn->selected_character_idx) {
        conn->selected_character_idx -= 1;
    } else if (idx == conn->selected_character_idx) {
        conn->selected_character_idx = 0;
    }

    AuthSrv_SendRequestResponse(conn, msg->req_id, 0);
    return ERR_OK;
}

int AuthSrv_HandleUpdateCharacterSettings(AuthSrv *srv, AuthConnection *conn, AuthSrv_UpdateCharacterSettings *msg)
{
    UNREFERENCED_PARAMETER(srv);
    AuthSrv_SendRequestResponse(conn, msg->req_id, 0);
    return ERR_OK;
}

int AuthSrv_Bind(AuthSrv *srv, const char *addr, size_t addr_len)
{
    int err;

    SocketAddr bind_addr;
    if (!parse_addr(&bind_addr, addr, addr_len)) {
        return ERR_UNSUCCESSFUL;
    }

    struct sockaddr sa;
    SocketAddr_WriteSocketAddrStorage(&sa, &bind_addr);

    uintptr_t fd;
    if (!create_nonblocking_socket(&fd, sa.sa_family)) {
        return ERR_UNSUCCESSFUL;
    }

#if !PLATFORM_WINDOWS
    if ((err = sys_set_reuseaddr(fd, true)) != 0) {
        sys_closesocket(fd);
        return err;
    }
#endif

    if ((err = sys_bind(fd, &sa, sizeof(sa))) != 0) {
        log_error("Failed to bind to '%.*s', err: %d", (int) addr_len, addr, err);
        sys_closesocket(fd);
        return ERR_UNSUCCESSFUL;
    }

    if ((err = sys_listen(fd, 256)) != 0) {
        log_error("Failed to listen to '%.*s', err: %d", (int) addr_len, addr, err);
        sys_closesocket(fd);
        return ERR_UNSUCCESSFUL;
    }

    uintptr_t token;
    if (!AuthSrv_IssueNextToken(srv, &token)) {
        log_error("Can't issue a new token");
        sys_closesocket(fd);
        return ERR_UNSUCCESSFUL;
    }


    IoObject obj = {IoObjectType_Listener};
    IoSource *source = &obj.listener;
    IoSource_setup(source, fd);

    if ((err = iocp_register(&srv->iocp, source, token, IOCPF_READ)) != 0) {
        sys_closesocket(fd);
        return ERR_UNSUCCESSFUL;
    }

    log_info("AuthSrv listen to '%.*s'", (int) addr_len, addr);
    stbds_hmput(srv->objects, token, obj);
    return ERR_OK;
}

void AuthSrv_ProcessListenerEvent(AuthSrv *srv, IoSource *listener)
{
    int err;

    for (;;) {
        uintptr_t conn_socket;
        struct sockaddr_storage addr;
        int addrlen = sizeof(addr);
        if ((err = sys_accept(&conn_socket, listener->socket, (struct sockaddr *)&addr, &addrlen)) != 0) {
            if (!sys_would_block(err)) {
                log_error("sys_accept failed, err: %d", err);
            }
            break;
        }

        uintptr_t conn_token;
        if (!AuthSrv_IssueNextToken(srv, &conn_token)) {
            sys_closesocket(conn_socket);
            break;
        }

        IoObject obj = {IoObjectType_Connection};
        Connection *conn = &obj.connection;
        SocketAddr_FromSocketAddrStorage(&conn->peer_addr, &addr);
        struct sockaddr_storage local;
        if (sys_getsockname(conn_socket, &local) == 0 && (local.ss_family == AF_INET || local.ss_family == AF_INET6)) {
            SocketAddr_FromSocketAddrStorage(&conn->local_addr, &local);
        }
        conn->token = conn_token;

        char buffer[128];
        if (snprint_sockaddr(buffer, sizeof(buffer), (struct sockaddr *) &addr, (size_t)addrlen)) {
            log_info("New connection %04" PRIXPTR " accepted with address '%s'", conn_token, buffer);
        } else {
            log_info("New connection %04" PRIXPTR " accepted, but can't stringify the address", conn_token);
        }

        IoSource_setup(&conn->source, conn_socket);
        if ((err = iocp_register(&srv->iocp, &conn->source, conn_token, IOCPF_READ | IOCPF_WRITE)) != 0) {
            log_error("Failed to register connection with token %04" PRIXPTR, conn_token);
        }

        stbds_hmput(srv->objects, conn_token, obj);
    }
}

void AuthSrv_DoPostHandshake(AuthSrv *srv, Connection *conn)
{
    int err;
    if (conn->type == ConnType_Auth) {
        IoObject obj = { .type = IoObjectType_AuthConnection };
        AuthConnection *dst = &obj.auth_connection;

        dst->token = conn->token;
        dst->source = conn->source;
        uint8_t derived_key[20];
        arc4_hash(conn->master_secret, derived_key);
        arc4_init(&dst->cipher_enc);
        arc4_setup(&dst->cipher_enc, derived_key, sizeof(derived_key));
        dst->cipher_dec = dst->cipher_enc;
        dst->peer_addr = conn->peer_addr;
        dst->local_addr = conn->local_addr;

        if (conn->n_incoming != 0) {
            // Unlike the Ctrl branch below these bytes aren't moved to the
            // new connection. If the client sent its first message right
            // after the seed it is lost here.
            log_warn(
                "Auth connection %04" PRIXPTR " has %zu bytes left after the handshake, they are dropped",
                conn->token, conn->n_incoming);
        }

        log_info("Accepted Auth connection %04" PRIXPTR " (client version %" PRIu32 ")", dst->token, conn->auth_version.version);
        stbds_hmput(srv->objects, dst->token, obj);
    } else if (conn->type == ConnType_Game) {
        GmUuid account_id;
        uuid_dec_le(&account_id, conn->game_version.account_uuid);
        GmUuid char_id;
        uuid_dec_le(&char_id, conn->game_version.character_uuid);

        GlobalAccountRegistry *connected = AuthSrv_GetAccount(srv, account_id);
        if (connected == NULL) {
            log_warn("User connected to game server with an unknown account %U", &account_id);
            Connection_Free(conn);
            stbds_hmdel(srv->objects, conn->token);
            return;
        }

        // The client sends the character from the last ACCOUNT_INFO when it
        // goes to the character creation map or a null one if there was none.
        // The game server gets the null character registered by
        // REQUEST_GAME_INSTANCE either way.
        GameSrvMetadata *expected = AuthSrvCtrl_GetGameSrvMetadata(srv, connected->current_server_id);
        bool creating_character = expected != NULL &&
            expected->district.map_type == MapType_CharacterCreation &&
            uuid_is_null(&connected->char_id);

        if ((!creating_character && !uuid_equals(&connected->char_id, &char_id)) ||
            connected->current_server_id != conn->game_version.map_token ||
            connected->current_player_id != conn->game_version.player_token)
        {
            log_warn(
                "User connected to game server with unexpected values (char %U expected %U, map token %" PRIu32 " expected %" PRIu32 ", player token %" PRIu32 " expected %" PRIu32 ")",
                &char_id, &connected->char_id,
                conn->game_version.map_token, connected->current_server_id,
                conn->game_version.player_token, connected->current_player_id);
            Connection_Free(conn);
            stbds_hmdel(srv->objects, conn->token);
            return;
        }

        GameSrvMetadata* metadata;
        if ((metadata = AuthSrvCtrl_GetGameSrvMetadata(srv, connected->current_server_id)) == NULL) {
            log_warn("Can't find the game metadata for the server %" PRIu32, connected->current_server_id);
            Connection_Free(conn);
            stbds_hmdel(srv->objects, conn->token);
            return;
        }

        CtrlConnection *ctrl_conn;
        if ((ctrl_conn = AuthSrv_GetCtrlConnection(srv, metadata->ctrl_conn)) == NULL) {
            log_warn("Can't find the ctrl conn for the server %" PRIu32, connected->current_server_id);
            Connection_Free(conn);
            stbds_hmdel(srv->objects, conn->token);
            return;
        }

        if ((err = iocp_deregister(&srv->iocp, &conn->source)) != 0) {
            log_error("Failed to de-register socket when transferring connection to a game server");
            Connection_Free(conn);
            stbds_hmdel(srv->objects, conn->token);
            return;
        }

        CtrlMsg msg = {CtrlMsgId_TransferConnection};
        msg.TransferConnection.peer_addr = conn->peer_addr;
        msg.TransferConnection.source = IoSource_take(&conn->source);
        msg.TransferConnection.token = conn->token;
        arc4_hash(conn->master_secret, msg.TransferConnection.cipher_init_key);
        msg.TransferConnection.account_id = connected->account_id;
        msg.TransferConnection.char_id = connected->char_id;
        msg.TransferConnection.transferred = connected->transferred;
        CtrlConn_WriteMessage(ctrl_conn, &msg, sizeof(msg.TransferConnection));

        stbds_hmdel(srv->objects, conn->token);
    } else if (conn->type == ConnType_Ctrl) {
        IoObject obj = { .type = IoObjectType_CtrlConnection };
        CtrlConnection *dst = &obj.ctrl_connection;

        dst->token = conn->token;
        dst->source = conn->source;
        dst->peer_addr = conn->peer_addr;

        if (conn->n_incoming != 0) {
            uint8_t *buffer;
            if ((buffer = array_push(&dst->incoming, conn->n_incoming)) == NULL) {
                log_error("out of memory");
                abort();
            }

            memcpy(buffer, conn->incoming, conn->n_incoming);
            if ((err = CtrlConn_GetMessages(dst)) != 0) {
                log_error("CtrlConn_GetMessages failed, err: %d", err);
                abort();
            }
        }

        log_info("Accepted Ctrl connection %04" PRIXPTR, dst->token);
        stbds_hmput(srv->objects, dst->token, obj);
    } else {
        abort();
    }
}

void AuthSrv_DoHandshake(AuthSrv *srv, Connection *conn)
{
    int err;
    do {
        switch (conn->state) {
        case ConnState_AwaitHello:
            err = Connection_ReadVersion(conn);
            break;
        case ConnState_AwaitKeyExchange:
            err = Connection_DoKeyExchange(conn);
            break;
        case ConnState_AwaitDone:
            AuthSrv_DoPostHandshake(srv, conn);
            err = ERR_WOULDBLOCK;
            break;
        default:
            abort();
        }
    } while (err == ERR_OK);

    if (err != ERR_WOULDBLOCK) {
        log_warn(
            "Handshake of connection %04" PRIXPTR " failed in state %s, err: %d, closing",
            conn->token, AuthSrv_ConnStateName(conn->state), err);
        Connection_Free(conn);
        stbds_hmdel(srv->objects, conn->token);
    }
}

void AuthSrv_ProcessConnectionEvent(AuthSrv *srv, Connection *conn, Event event)
{
    int err;

    if ((event.flags & IOCPF_WRITE) != 0) {
        conn->writable = true;
    }

    if ((event.flags & IOCPF_READ) != 0) {
        uint8_t *buffer = &conn->incoming[conn->n_incoming];
        size_t   avail  = sizeof(conn->incoming) - conn->n_incoming;

        size_t bytes;
        if ((err = sys_recv(conn->source.socket, buffer, avail, &bytes)) != 0) {
            if (!sys_would_block(err)) {
                log_error(
                    "Error while reading %04" PRIXPTR ", err: %d",
                    conn->source.socket,
                    err
                );

                // Deleting the objects from the map invalidate the pointer.
                Connection_Free(conn);
                stbds_hmdel(srv->objects, conn->token);
                return;
            }
        } else if (bytes == 0) {
            log_info(
                "Connection %04" PRIXPTR " closed during the handshake in state %s (%zu bytes buffered)",
                conn->token, AuthSrv_ConnStateName(conn->state), conn->n_incoming);
            Connection_Free(conn);
            stbds_hmdel(srv->objects, conn->token);
        } else {
            log_trace("Connection %04" PRIXPTR " received %zu handshake bytes", conn->token, bytes);
            conn->n_incoming += bytes;
            AuthSrv_DoHandshake(srv, conn);
        }
    }
}

void AuthSrv_ProcessAuthConnectionEvent(AuthSrv *srv, AuthConnection *conn, Event event)
{
    int err;

    if ((event.flags & IOCPF_WRITE) != 0) {
        conn->writable = true;
    }

    if ((event.flags & IOCPF_READ) != 0) {
        for (;;) {
            uint8_t *buffer;

            const size_t size_at_starts = conn->incoming.len;
            if ((buffer = array_push(&conn->incoming, AUTH_READ_CHUNK_SIZE)) == NULL) {
                log_error("Out of memory will reading from socket");
                break;
            }

            size_t bytes;
            if ((err = sys_recv(conn->source.socket, buffer, AUTH_READ_CHUNK_SIZE, &bytes)) != 0) {
                array_shrink(&conn->incoming, size_at_starts);
                if (!sys_would_block(err)) {
                    log_error(
                        "Error while reading %04" PRIXPTR ", err: %d",
                        conn->source.socket,
                        err
                    );

                    AuthSrv_PeerDisconnected(srv, conn);
                }

                break;
            }

            log_trace("Received %zu bytes from %04" PRIXPTR, bytes, conn->token);
            uint8_t *ptr = &array_at(&conn->incoming, size_at_starts);
            arc4_crypt_inplace(&conn->cipher_dec, ptr, bytes);
            array_shrink(&conn->incoming, size_at_starts + bytes);

            if (bytes == 0) {
                AuthSrv_PeerDisconnected(srv, conn);
                break;
            }
        }

        AuthSrv_GetMessages(srv, conn);
    }

    for (size_t idx = 0; idx < conn->messages.len; ++idx) {
        AuthCliMsg *msg = conn->messages.ptr[idx];

        if (msg == NULL) {
            break;
        }

        if (msg->header == AUTH_CMSG_HEARTBEAT) {
            log_trace("Received HEARTBEAT from %04" PRIXPTR, conn->token);
        } else {
            log_debug(
                "Received %s (%" PRIu16 ") from %04" PRIXPTR,
                AuthSrv_CmsgName(msg->header), (uint16_t)(msg->header & ~AUTH_CMSG_MASK), conn->token);
        }

        err = ERR_OK;
        switch (msg->header) {
        case AUTH_CMSG_SEND_COMPUTER_INFO:
            conn->n_username = msg->computer_info.n_username;
            memcpy_u16(conn->username, msg->computer_info.username, conn->n_username);
            conn->n_pcname = msg->computer_info.n_pcname;
            memcpy_u16(conn->pcname, msg->computer_info.pcname, conn->n_pcname);
            break;
        case AUTH_CMSG_SEND_COMPUTER_HASH:
            uuid_dec_le(&conn->computer_hash, msg->computer_hash.hash);
            AuthSrv_SendSessionInfo(srv, conn);
            break;
        case AUTH_CMSG_PORTAL_ACCOUNT_LOGIN:
            err = AuthSrv_HandlePortalAccountLogin(srv, conn, msg);
            break;
        case AUTH_CMSG_ASK_SERVER_RESPONSE:
            log_info("AUTH_CMSG_ASK_SERVER_RESPONSE");
            err = AuthSrv_HandleAskServerResponse(conn, msg);
            break;
        case AUTH_CMSG_SET_PLAYER_STATUS:
            err = AuthSrv_HandleSetPlayerStatus(conn, msg);
            break;
        case AUTH_CMSG_CHANGE_PLAY_CHARACTER:
            err = AuthSrv_HandleChangePlayCharacter(srv, conn, &msg->change_character);
            break;
        case AUTH_CMSG_REQUEST_GAME_INSTANCE:
            err = AuthSrv_HandleRequestGameInstance(srv,conn, msg);
            break;
        case AUTH_CMSG_HEARTBEAT:
            err = AuthSrv_HandleClientHeartbeat(conn, msg);
            break;
        case AUTH_CMSG_DISCONNECT:
            log_info("Received disconnect from %04" PRIXPTR, conn->token);
            err = ERR_UNSUCCESSFUL;
            break;
        case AUTH_CMSG_ACCEPT_EULA:
            err = AuthSrv_HandleAcceptEula(srv, conn, msg);
            break;
        case AUTH_CMSG_ADD_ACCESS_KEY:
            err = AuthSrv_HandleAddAccessKey(conn, msg);
            break;
        case AUTH_CMSG_DELETE_CHARACTER:
            err = AuthSrv_HandleDeleteCharacter(srv, conn, &msg->delete_character);
            break;
        case AUTH_CMSG_UPDATE_CHARACTER_SETTINGS:
            err = AuthSrv_HandleUpdateCharacterSettings(srv, conn, &msg->update_character_settings);
            break;
        case AUTH_CMSG_SETTING_UPDATE_SIZE:
            err = AuthSrv_HandleSettingUpdateSize(conn, &msg->setting_update_size);
            break;
        case AUTH_CMSG_SETTING_UPDATE_CONTENT:
            err = AuthSrv_HandleSettingUpdateContent(conn, &msg->setting_update_content);
            break;
        default:
            log_warn(
                "Unhandled AuthSrv packet with header %" PRIu16 " (0x%" PRIX16 ")",
                msg->header & ~AUTH_CMSG_MASK,
                msg->header & ~AUTH_CMSG_MASK
            );
        }

        // DISCONNECT returns an error on purpose and was logged above.
        if (err != ERR_OK && msg->header != AUTH_CMSG_DISCONNECT) {
            log_warn(
                "Handling %s (%" PRIu16 ") from %04" PRIXPTR " failed, err: %d",
                AuthSrv_CmsgName(msg->header), (uint16_t)(msg->header & ~AUTH_CMSG_MASK), conn->token, err);
        }
        if (err != ERR_OK) {
            AuthSrv_CloseAuthConnection(srv, conn);
            break;
        }
    }

    for (size_t idx = 0; idx < conn->messages.len; ++idx) {
        AuthCliMsg *msg = conn->messages.ptr[idx];
        free(msg);
    }

    array_clear(&conn->messages);
}

void AuthSrv_ProcessCtrlConnectionEvent(AuthSrv *srv, CtrlConnection *conn, Event event)
{
    int err;

    if ((err = CtrlConn_ProcessEvent(conn, event)) != 0) {
        log_error("CtrlConn_ProcessEvent failed, err: %d", err);
    }

    bool peer_disconnected = false;
    bool player_left = false;
    for (size_t idx = 0; idx < conn->messages.len; ++idx) {
        CtrlMsg *msg = conn->messages.ptr[idx];

        if (msg == NULL) {
            array_add(&srv->objects_to_remove, conn->token);
            peer_disconnected = true;
            break;
        }

        err = ERR_OK;
        switch (msg->msg_id) {
        case CtrlMsgId_ServerReady:
            err = AuthSrvCtrl_HandleServerReady(srv, conn, &msg->ServerReady);
            break;
        case CtrlMsgId_PlayerLeft:
            err = AuthSrvCtrl_HandlePlayerLeft(srv, conn, &msg->PlayerLeft);
            player_left = true;
            break;
        case CtrlMsgId_StartPlayerTransfer:
            err = AuthSrvCtrl_HandlerStartPlayerTransfer(srv, conn, &msg->StartPlayerTransfer);
            break;
        default:
            err = ERR_UNSUCCESSFUL;
            log_error(
                "Unhandled Ctrl packet with header %" PRIu16 " (0x%" PRIX16 ")",
                msg->msg_id,
                msg->msg_id
            );
        }
    }

    // Every message is handled once. Kept messages were handled again at the
    // next event: a PlayerLeft after a StartPlayerTransfer started the
    // transfer a second time with a new player token so the client's
    // connection to the new server was refused. The NULL that marks a closed
    // connection stays for CtrlConn_CtrlPeerDisconnected.
    for (size_t idx = 0; idx < conn->messages.len; ++idx) {
        free(conn->messages.ptr[idx]);
    }
    array_clear(&conn->messages);
    if (peer_disconnected) {
        array_add(&conn->messages, NULL);
    } else if (player_left) {
        AuthSrvCtrl_CloseInstanceIfEmpty(srv, conn);
    }
}

void AuthSrv_ProcessEvent(AuthSrv *srv, Event event)
{
    IoObject *obj;

    if ((obj = AuthSrv_GetObject(srv, event.token)) == NULL) {
        return;
    }

    switch (obj->type) {
    case IoObjectType_Listener:
        AuthSrv_ProcessListenerEvent(srv, &obj->listener);
        break;
    case IoObjectType_Connection:
        AuthSrv_ProcessConnectionEvent(srv, &obj->connection, event);
        break;
    case IoObjectType_AuthConnection:
        AuthSrv_ProcessAuthConnectionEvent(srv, &obj->auth_connection, event);
        break;
    case IoObjectType_CtrlConnection:
        AuthSrv_ProcessCtrlConnectionEvent(srv, &obj->ctrl_connection, event);
        break;
    default:
        abort();
    }
}

void AuthSrv_Poll(AuthSrv *srv)
{
    int err;

    array_clear(&srv->events);
    while ((err = iocp_poll(&srv->iocp, &srv->events, 16)) != 0) {
        if (err == ERR_TIMEOUT) {
            break;
        }
        log_error("Failed to run 'iocp_poll', err: %d", err);
        abort();
    }
}

void AuthSrv_Update(AuthSrv *srv)
{
    int err;

    AuthSrv_Poll(srv);

    for (size_t idx = 0; idx < srv->events.len; ++idx) {
        Event event = array_at(&srv->events, idx);
        AuthSrv_ProcessEvent(srv, event);
        array_add(&srv->objects_with_event, event.token);
    }

    size_t n_objects = stbds_hmlen(srv->objects);
    for (size_t idx = 0; idx < n_objects; ++idx) {
        IoObject *obj = &srv->objects[idx].value;
        switch (obj->type) {
        case IoObjectType_AuthConnection:
            if (array_empty(&obj->auth_connection.outgoing)) {
                break;
            }
            if ((err = AuthConnection_FlushOutgoingBuffer(&obj->auth_connection)) != 0) {
                AuthSrv_CloseAuthConnection(srv, &obj->auth_connection);
            }
            break;
        case IoObjectType_CtrlConnection:
            if (array_empty(&obj->ctrl_connection.outgoing)) {
                break;
            }
            if ((err = CtrlConn_FlushOutgoingBuffer(&obj->ctrl_connection)) != 0) {
                // CtrlConn_CloseConnection(srv, &obj->ctrl_connection);
            }
            break;
        default:
            break;
        }
    }

    for (size_t idx = 0; idx < srv->objects_to_remove.len; ++idx) {
        uintptr_t token = array_at(&srv->objects_to_remove, idx);
        IoObject *obj;
        if ((obj = AuthSrv_GetObject(srv, token)) != NULL) {
            memset(obj, 0, sizeof(*obj));
        }
        stbds_hmdel(srv->objects, token);
    }

    array_clear(&srv->objects_to_remove);

    srv->player_count = (uint32_t)stbds_hmlen(srv->accounts);

    for (size_t idx = 0; idx < srv->objects_with_event.len; ++idx) {
        IoObject *obj;
        uintptr_t token = array_at(&srv->objects_with_event, idx);
        if ((obj = AuthSrv_GetObject(srv, token)) == NULL) {
            continue;
        }

        int flags = IOCPF_READ;
        switch (obj->type) {
        case IoObjectType_Listener:
            if ((err = iocp_reregister(&srv->iocp, &obj->listener, IOCPF_READ)) != 0) {
                log_error("Failed to re-register listener %04" PRIXPTR ", err: %d", token, err);
            }
            break;
        case IoObjectType_Connection:
            if (!obj->connection.writable) {
                flags |= IOCPF_WRITE;
            }
            if ((err = iocp_reregister(&srv->iocp, &obj->connection.source, flags)) != 0) {
                log_error("Couldn't re-register connection %04" PRIXPTR ", err: %d", token, err);
            }
            break;
        case IoObjectType_AuthConnection:
            if (!obj->auth_connection.writable) {
                flags |= IOCPF_WRITE;
            }
            if ((err = iocp_reregister(&srv->iocp, &obj->auth_connection.source, flags)) != 0) {
                log_error("Couldn't re-register connection %04" PRIXPTR ", err: %d", token, err);
            }
            break;
        case IoObjectType_CtrlConnection:
            if (!obj->ctrl_connection.writable) {
                flags |= IOCPF_WRITE;
            }
            if ((err = iocp_reregister(&srv->iocp, &obj->ctrl_connection.source, flags)) != 0) {
                log_error("Couldn't re-register connection %04" PRIXPTR ", err: %d", token, err);
            }
            break;
        default:
            abort();
        }
    }

    array_clear(&srv->objects_with_event);
}
