#pragma once

// Writes the fields of a decoded message as JSON for the message traces (see
// msgtrace.h and retools/rt_trace_packets.c).

typedef enum MsgChannel {
    MsgChannel_Auth,
    MsgChannel_Game,
} MsgChannel;

// Where the decoded message comes from. The fields are the same but they are
// laid out differently in memory.
typedef enum MsgLayout {
    // The buffer `unpack_msg` fills and `pack_msg` reads (msgpack.c). There is
    // no padding. The header is 2 bytes. A string or an array is a 4 bytes
    // count followed by room for `length` elements.
    MsgLayout_Unpacked,
    // The struct the client holds in memory as `trace-packets` reads it. The
    // header and every number (bytes and words too) take 4 bytes. A blob is
    // `length` bytes. A string is `length` UTF-16 characters ending with a
    // null character and has no count. An array is a 4 bytes count followed
    // by room for `length` elements. Checked against client traces.
    MsgLayout_Client,
} MsgLayout;

// The name in opcodes.h such as "AUTH_SMSG_REQUEST_RESPONSE" or NULL if it
// has none. `header` must not have the CMSG mask.
const char* MsgNames_Get(MsgChannel channel, bool from_client, uint32_t header);

// The format of the message in msgdefs.c or NULL if `header` is out of range.
// `header` must not have the CMSG mask.
const MsgFormat* MsgFormats_Get(MsgChannel channel, bool from_client, uint32_t header);

// Appends the fields after the header as a JSON array. Each field is an
// object with its type `t` and its value `v`:
//
//   byte, word, dword, agent   number
//   float                      number (or "nan", "inf", "-inf")
//   vec2, vec3                 array of numbers
//   blob                       hex string
//   string                     string up to the first null character
//   array8                     hex string of the `n` bytes in use
//   array16, array32           array of the `n` numbers in use
//   nested                     array of `n` arrays of fields
//
// Returns false if `size` ends before the last field. The fields that fit are
// still written and the JSON is still valid.
bool MsgDump_Fields(array_char_t *out, const MsgFormat *format, const uint8_t *data, size_t size, MsgLayout layout);

// The size of the message in MsgLayout_Client when every string and array is
// full: an upper bound of what the client holds.
size_t MsgDump_ClientSize(const MsgFormat *format);

// Appends `data` as an uppercase hex string without quotes.
void MsgDump_Hex(array_char_t *out, const uint8_t *data, size_t size);
// Appends `str` as a JSON string with quotes.
void MsgDump_JsonString(array_char_t *out, const char *str);
