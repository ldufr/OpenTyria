#pragma once

#define AUTH_CMSG_VERSION_HEADER 0xC0400
#define GAME_CMSG_VERSION_HEADER 0xC0500
#define CTRL_CMSG_VERSION_HEADER 0xC0FFF

#define CMSG_CLIENT_SEED_HEADER  0x4200
#define SMSG_SERVER_SEED_HEADER  0x1601

extern mbedtls_mpi prime_modulus;
extern mbedtls_mpi server_private;

typedef enum ConnState {
    ConnState_AwaitHello,
    ConnState_AwaitKeyExchange,
    ConnState_AwaitDone,
} ConnState;

typedef enum ConnType {
    ConnType_None,
    ConnType_Auth,
    ConnType_Game,
    ConnType_Ctrl,
} ConnType;

typedef struct Connection {
    uintptr_t  token;
    IoSource   source;
    SocketAddr peer_addr;
    // The address the peer reached this server on.
    SocketAddr local_addr;
    uint8_t    incoming[256];
    size_t     n_incoming;
    bool       writable;
    uint8_t    master_secret[20];
    ConnState  state;
    ConnType   type;
    union
    {
        AUTH_CMSG_VERSION auth_version;
        GAME_CMSG_VERSION game_version;
        CTRL_CMSG_VERSION ctrl_version;
    };
} Connection;

typedef struct AuthConnection {
    uintptr_t        token;
    IoSource         source;
    SocketAddr       peer_addr;
    SocketAddr       local_addr;
    array_uint8_t    incoming;
    array_uint8_t    outgoing;
    bool             writable;
    arc4_context     cipher_enc;
    arc4_context     cipher_dec;
    AuthCliMsgArray  messages;
    AuthSrvMsg       srv_msg;
    GmUuid           user_id;
    GmUuid           session_id;
    GmUuid           account_id;
    size_t           n_username;
    uint16_t         username[32];
    size_t           n_pcname;
    uint16_t         pcname[32];
    GmUuid           computer_hash;
    uint32_t         server_salt;
    PlayerStatus     player_status;
    bool             connected;
    DbAccount        account;
    // Clears AUTH_ACCOUNT_FLAG_EULA_ACCEPTED so the client shows the EULA
    // screen (the login message on patched clients).
    bool             show_login_message;
    DbCharacterArray characters;
    size_t           selected_character_idx;
    // The account settings update in progress (SETTING_UPDATE_SIZE).
    bool             setting_update_pending;
    uint32_t         setting_update_req_id;
    uint32_t         setting_update_size;
    uint32_t         setting_update_received;
} AuthConnection;

void AuthConnection_Free(AuthConnection *conn);
int  AuthConnection_FlushOutgoingBuffer(AuthConnection *conn);
int  AuthConnection_SendMessage(AuthConnection *conn, AuthSrvMsg *msg, size_t size);

typedef enum IoObjectType {
    IoObjectType_None,
    IoObjectType_Listener,
    IoObjectType_Connection,
    IoObjectType_AuthConnection,
    IoObjectType_CtrlConnection,
} IoObjectType;

typedef struct IoObject {
    IoObjectType type;
    union
    {
        IoSource       listener;
        Connection     connection;
        AuthConnection auth_connection;
        CtrlConnection ctrl_connection;
    };
} IoObject;

typedef struct IoObjectMap {
    uintptr_t key;
    IoObject  value;
} IoObjectMap;

typedef struct GlobalAccountRegistry {
    union
    {
        GmUuid key;
        GmUuid account_id; 
    };
    GmUuid    char_id;
    uint32_t  current_server_id;
    uint32_t  current_player_id;
    uintptr_t auth_conn_token;
    // The current server comes from a transfer between game servers and not
    // from REQUEST_GAME_INSTANCE.
    bool      transferred;
} GlobalAccountRegistry;

typedef enum AuthTransferType {
    AuthTransferType_None,
    AuthTransferType_Auth,
    AuthTransferType_Game,
} AuthTransferType;

typedef struct AuthTransfer {
    AuthTransferType type;
    union {
        struct {
            uintptr_t auth_conn_token;
            uint32_t  req_id;
            uint32_t  player_token;
        } auth;
        struct {
            uintptr_t ctrl_conn_token;
            uint32_t  player_id;
            uint32_t  player_token;
            GmUuid    char_id;
            GmUuid    account_id;
        } game;
    };
} AuthTransfer;
typedef array(AuthTransfer) AuthTransferArray;

typedef struct GameSrvMetadata {
    union
    {
        uint32_t key;
        uint32_t server_id;
    };
    uintptr_t         ctrl_conn;
    GmDistrict        district;
    bool              ready;
    AuthTransferArray pending_transfers;
} GameSrvMetadata;

typedef struct AuthSrv {
    Iocp                     iocp;
    uintptr_t                last_token_issued;
    IoObjectMap             *objects;
    array_uintptr_t          objects_with_event;
    array_uintptr_t          objects_to_remove;
    ArrayEvent               events;
    mbedtls_chacha20_context random;
    Database                 database;
    GlobalAccountRegistry   *accounts;
    SocketAddr               internal_address;
    GameSrvMetadata         *games;
    // Sent to players outside the local network as the game server address.
    // Players on this computer or the local network get the address they
    // reached the server on.
    SocketAddr               public_address;
    bool                     has_public_address;
    // The accounts logged in. Written by the server thread and read by the
    // webgate thread.
    uint32_t volatile        player_count;
} AuthSrv;

int  AuthSrv_Setup(AuthSrv *srv);
void AuthSrv_Free(AuthSrv *srv);
int  AuthSrv_Bind(AuthSrv *srv, const char *addr, size_t addr_len);
void AuthSrv_Update(AuthSrv *srv);

void AuthSrv_CompleteGameTransfer(AuthSrv *srv, AuthTransfer transfer, uint32_t server_id, GmDistrict district);
