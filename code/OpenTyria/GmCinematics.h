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
    // The map the client is told it's on during the cinematic (the
    // MAP_UPDATE_CURRENT sent before CINEMATIC_DATA) or 0 for the map itself.
    // The Nightfall intro is an instance of 514 that shows 490.
    uint32_t               shown_map_id;
    // How long after INSTANCE_LOAD_FINISH the server sends it. 0 sends the
    // script with the load and starts it right after INSTANCE_LOAD_FINISH.
    uint32_t               start_ms;
    // The map the player is transferred to when it ends or is skipped or 0 to
    // stay. 514 sends the player to 490 and 556 to 544.
    uint32_t               then_transfer_to;
    // The agent the client controls while it plays or 0 to keep the player's
    // character. The official servers give it an id no agent has (85 on 514
    // and 96 on 556). They also set the energy regeneration of the character
    // to 0 and send the character again when it starts and give the
    // regeneration and the speed back when it ends.
    uint32_t               camera_agent_id;
} GmCinematic;
