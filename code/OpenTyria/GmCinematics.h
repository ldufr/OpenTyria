#pragma once

typedef struct GmCinematicText {
    uint32_t        line;   // 1 for the first line, 2 for the second
    // The model of the NPC that says the line. The message holds the agent id
    // which is only known once the map is populated. The client indexes its
    // agent array with it and crashes when the id is past the end.
    uint32_t        speaker_model_id;
    uint32_t        n_text;
    const uint16_t *text;
} GmCinematicText;

typedef struct GmCinematic {
    const uint8_t         *script;
    size_t                 script_size;
    const GmCinematicText *texts;
    size_t                 n_texts;
    // How long after CINEMATIC_START the server ends it when nobody skips.
    // 0 waits for SKIP_CINEMATIC.
    uint32_t               duration_ms;
    // Where the player's character is when it ends without a skip. A skip
    // leaves the character at its spawn point.
    bool                   has_end_position;
    GmPos                  end_position;
    Vec2f                  end_direction;
} GmCinematic;
