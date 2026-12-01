# Chat commands

Type a command in the chat box starting with `/`. The client handles some
commands itself (the emotes for example) and sends the others to the game
server. The server answers a command it doesn't know or whose arguments it
doesn't understand with "Unknown command" in the chat.

| Command | What it does |
| --- | --- |
| `/stuck` | Stops your character where the server has it and sends that position to every client on the map. Use it when your character is stuck or the client and the server disagree on where it is. |
| `/quest <quest id> <stage>` | Puts a quest of your quest log at a stage of the map's story and sends what that stage sends (its name, marker, description and chat line). The quest has to be active. The NPC quest markers are updated. |
| `/quest <quest id> done` | Completes a quest of your quest log: QUEST_REMOVE and the quest is kept as completed. The NPC quest markers are updated. |

## `/quest`

The quests and their stages are in the `story` of the map manifests (see
[maps](maps.md) and `code/OpenTyria/GmStory.h`). The stage and the completion
are saved in the database like those a dialog gives.

The story's scripts and death hooks move a quest on in the game. `/quest`
skips ahead while testing. For example on Island of Shehkah (490) after
accepting Rally the Recruits (quest 675):

```
/quest 675 4
```

puts 675 at its last stage and opens the doors of every stage up to it so the
reward dialog of Kormir (NPC 4916) opens. Stage 0 is the quest as it's added so
it can't be set again. The reward (the experience and the level up) comes from
the dialog like in the game.

Any player can use these commands. The server doesn't check permissions.
