#pragma once

#define BITS_PER_UINT32 (sizeof(uint32_t) * 8)
#define Bitmap(nr) \
    struct { uint32_t bitmap[((nr + BITS_PER_UINT32 - 1) / BITS_PER_UINT32)]; }

typedef Bitmap(256)  Bitmap256;
typedef Bitmap(1024) Bitmap1024;
// The skill ids go past 3000. UPDATE_UNLOCKED_SKILLS carries 128 words.
typedef Bitmap(4096) Bitmap4096;

// `length` is the number of uint32_t in the bitmap.
#define bitmap_words(bm)         (sizeof((bm).bitmap) / sizeof((bm).bitmap[0]))
#define bitmap_set_bit(bm, bp)   _bitmap_set_bit((bm).bitmap, bitmap_words(bm), (bp))
#define bitmap_clear_bit(bm, bp) _bitmap_clear_bit((bm).bitmap, bitmap_words(bm), (bp))
#define bitmap_test_bit(bm, bp)  _bitmap_test_bit((bm).bitmap, bitmap_words(bm), (bp))
#define bitmap_clear(bm)         _bitmap_clear((bm).bitmap, bitmap_words(bm))
// The number of uint32_t up to the last one with a bit set. The messages that
// carry a bitmap send this many.
#define bitmap_length(bm)        _bitmap_length((bm).bitmap, bitmap_words(bm))

void _bitmap_set_bit(uint32_t *bitmap, size_t length, int pos)
{
    size_t idx = pos / BITS_PER_UINT32;
    pos = pos & (BITS_PER_UINT32 - 1);
    assert(idx < length);
    bitmap[idx] |= UINT32_C(1) << pos;
}

void _bitmap_clear_bit(uint32_t *bitmap, size_t length, int pos)
{
    size_t idx = pos / BITS_PER_UINT32;
    pos = pos & (BITS_PER_UINT32 - 1);
    if (idx < length) {
        bitmap[idx] &= ~(UINT32_C(1) << pos);
    }
}

bool _bitmap_test_bit(const uint32_t *bitmap, size_t length, int pos)
{
    size_t idx = pos / BITS_PER_UINT32;
    pos = pos & (BITS_PER_UINT32 - 1);
    if (idx < length) {
        return (bitmap[idx] & (UINT32_C(1) << pos)) != 0;
    } else {
        return false;
    }
}

void _bitmap_clear(uint32_t *bitmap, size_t length)
{
    memset(bitmap, 0, length * sizeof(*bitmap));
}

size_t _bitmap_length(const uint32_t *bitmap, size_t length)
{
    for (size_t idx = length; idx != 0; --idx) {
        if (bitmap[idx - 1] != 0) {
            return idx;
        }
    }
    return 0;
}
