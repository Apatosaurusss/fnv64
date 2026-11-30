# Quests and dialogue

## Quests

`TESQuest` is `0x6c`: form base, `QuestData` at +0x24, stage list +0x44, objective list +0x4c,
`PerkEntryConditionSet` +0x54, script locals +0x5c, **current stage mask** +0x60, editor ID +0x64.

There is **no per-frame `Update()` and no story manager**: FNV has no Skyrim-style `BGSStoryManager`, story nodes or
quest aliases (the strings do not appear in the tree). A quest changes stage only when a script says so, and per-frame
work is the script sweep: `TES::RunScripts` (`0x00455490`) runs every enabled quest's `RunScript`.

| Function | Address | Role |
| --- | ---: | --- |
| `TESQuest::SetStageDone` | `0x0060d510` | set stage, update mask, mark modified |
| `QuestStage::MarkDone` | `0x0060fb60` | date, complete/fail, complete objective, run stage result script |
| `TESQuest::SetEnabled` / `SetStartsEnabled` | `0x0060c9c0` / `0x0060cd00` | entry-type bits 1 and 0x10 |
| `TESQuest::SetCompleted` / `SetFailed` | `0x0060ca30` / `0x0060caf0` | bits 2 and 0x40, HUD update |
| `TESQuest::HasStage` | `0x0060d600` | stage scan |

Stage payloads: `QuestStage` `0xc`, `PlayerQuestData` `0x74` (conditions, result script, date, log entry),
`BGSQuestObjective` `0x24`, `RegionObjectEntry` `0x48`.

Script entry points are the usual command table: `SetStage` `0x005c7140`, `GetStage` `0x005c7070`,
`GetStageDone` `0x005c70d0`, `SetObjectiveDisplayed` `0x005d7d30`, `SetObjectiveCompleted` `0x005d7c20`.

**Missing bodies**: `TESQuest::MarkCompleted` and `TESQuest::SetQuestCompleted` are declared and called but not
reconstructed.

## Dialogue

| Class | Size | Key fields |
| --- | ---: | --- |
| `TESTopic` | 0x48 | topic data +0x24, priority, quest-info list +0x2c, journal index |
| `TESTopicInfo` | 0x50 | conditions +0x18, index +0x20, said-once +0x22, prompt +0x28, conversation data +0x38, speaker +0x3c, owner quest +0x48 |
| `TESResponse` | 0x2c | response data, text, speaker/listener idles, next |
| `DialogueItem` | 0x1c | response list, current response, info, topic, quest, speaker |
| `Conversation` | 0xc | item list, current item |
| `DialoguePackage` | 0xd0 | package-driven NPC dialogue |

Topic selection (`TESTopic::FindMatchingTopicInfo`, `0x0061a7d0`) filters by quest condition
(`ContainsTrait`), then per-info validity (`TESTopicInfo::IsInfoValidForDialogue`, `0x0061e600`) against quest and info
conditions, then link-from, history and random flags.

Line playback builds a `DialogueItem` → `DialogueResponse` per `TESResponse`, and the speaker plays it through
`Actor::SpeakSoundFunction` (`0x008a20d0`), which also starts lip sync.

**Voice path** is constructed, not stored: `questEditorID + "_" + topic` (truncated to 10 and 15 characters when the
combined name exceeds 25), then `_<infoID>_<responseID>`, under
`Data\Sound\Voice\<plugin>\<voiceType>\`, with the extension from a game setting. There is no `TESVoice` class; the
voice type is `BGSVoiceType` (0x24).

## Conditions

Both systems lean on the condition system: quest-level conditions at `+0x54`, info conditions at `+0x18`, and objective
target conditions. Each is a `PerkEntryConditionSet` — a list of `TESConditionItem` (`0x1c`) — evaluated through the
script command table's condition slot (`CONDITIONS.md`).

## Blockers

- **The script VM.** Stage changes, objective updates and dialogue result scripts are all script commands; without the
  VM they are inert. The command tables are now in source, but the per-command bodies are not.
- **Absolute globals**: `g_dataHandler`, `g_TES`, `g_thePlayer`, the save manager, `DialogMenu` (`0x011d9510`) and the
  topic controller (`0x011ddde4`).
- **32-bit lists and strings**: `BSSimpleList<T>` and `BSStringT<char>` are 8 bytes on x86 and double on x64, which
  breaks every hard-coded offset in these classes.
- **Vtable slots**: `MobileObject::SayResponse` exists only as slot `+0x264`; the speaker variants
  (`Actor::SpeakSoundFunction` vs `MobileObject::SpeakSoundFunction`) must become typed calls.
- **Save format**: quest and conversation blocks write 4-byte FormIDs, 2-byte counts and x86 doubles
  (`TESQuest::SaveGame` `0x0060dd50`, `Conversation::SaveConversation` `0x0083bc80`).
- **Missing bodies**: `MarkCompleted`, `SetQuestCompleted`, `MobileObject::SayResponse`,
  `TESTopic::GetAudioBackendData`.

## Consequence

Quests and dialogue are thin code over three dependencies: the script VM, conditions, and the audio path. They belong
after those, and they are not needed for the first playable slice beyond a quest stage check.
