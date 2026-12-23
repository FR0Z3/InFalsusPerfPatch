# Video playback experiments: title, reveals, Dive Records and BGA intros

All four are independent, **off by default** and read at startup. Keep the master
switch and `OptimizeVideoPlayer` (`optimize_video_player`) on. Set the desired
BepInEx keys to `true` or standalone INI keys to `1`, then restart.

| `[VideoAndVfx]` | `[General]` (standalone) | Target |
|---|---|---|
| `DisableTitleFrameSkipping` | `disable_title_frame_skipping` | TitleSceneV2: `Main-Title-Bg-V3-Loop` only |
| `DisableRevealFrameSkipping` | `disable_reveal_frame_skipping` | Looping `Song Reveal` or `Song Reveal Normal` |
| `DisableBgaIntroFrameSkipping` | `disable_bga_intro_frame_skipping` | Non-looping `*-BGAIntro` clips (Zetta, Tactom, ...) |
| `DisableDiveRecordsFrameSkipping` | `disable_dive_records_frame_skipping` | DiveRecordsScene: looping `Dive Records` only |

Use the matching loader and native core (external API v6, based on v1.6.0).
The new core accepts v5 (v1.6.0) hosts without the playback/logging options and
v1–v4 hosts without experiments; v5 fields remain at their original 144-byte
offset and our additions are appended after the 160-byte v5 prefix. Do not mix
the v6 loader with an older core. The plugin version alone does not distinguish
ABI revisions.

The intro option now matches any clip ending in `-BGAIntro` with a non-empty boss
prefix (including Zetta and Tactom); it still requires the owning scene,
VideoClip source and non-looping state checks below.

High-frequency diagnostics are opt-in: `[Diagnostics] NoisyLogging` (standalone
INI: `noisy_logging=1`, default off). `LogEnabled` still governs startup/error
logs; `NoisyLogging` gates frame HITCH/FOCUS/LOCK and periodic STATS logs. When
enabled, log messages are written asynchronously through a bounded queue, so
managed logging/file I/O cannot block the game frame; when the queue is full,
new noisy messages are dropped and a summary line is emitted.

`[Diagnostics] ExcludeLoggingFromTiming` (INI: `exclude_logging_from_timing=1`,
default off) remains as an accounting switch: diagnostic log writing triggered
by the frame profiler is deferred after frame timings, and its own enqueue time
is excluded from the next frame's frame/outside report. With async logging, the
expensive callback/file I/O is off the main thread in both modes.

Reveals and BGA intros require a VideoClip source in StorySongTransitionScene or
DiveRecordsScene. The 15-second `Dive Records` menu clip is **not** a Song Reveal:
it requires its own option, a VideoClip source and a looping player in DiveRecordsScene.
Match the owning scene (including its v1.5.0b Addressables ID), not whichever scene
is active. A targeted BGA with an unknown or mismatched source/loop state is left
alone. Other clips keep the prior policy.

The existing Prepare/Play hooks request `skipOnDrop=false` if supported and on.
No seeking, speed or clock overrides, audio changes or new RT limits. This is not
a decoder fix: smoother motion may mean slower playback. In particular, an intro
may drift from external audio, cut off or delay the transition into gameplay.

For comparison keep both master switches on, the same render target settings,
plugins and window focus. A combined run tests coexistence, not individual effects.
To isolate one option alternate it off/on in fresh processes, holding the others fixed. Check
actual `skipOnDrop` on **both** players (a request is not confirmation), long
same-frame holds, elapsed loop duration, transitions and exit to the Hub. Do not
count startup overlap, focus changes or scene-exit stalls as steady playback.
For reveals compare multiple loops on both normal and boss selections. For the intro,
compare elapsed time to the last frame, audio cues and entry into gameplay. Stop on
drift, stalls or a late transition, turn the affected option off and restart.
Runtime config updates do not undo a property already set on a player.

For a menu-only comparison, keep the intro experiment off in **both** runs. Check
the same difficulty menu in the foreground for at least 35 seconds, then switch
away for 10 seconds and return for 35 seconds. Compare in-focus holds, loop duration
and post-focus recovery separately from scene exit. Confirm the actual clip and
`skipOnDrop` value: a startup request alone does not prove that either hook ran.
An intro opt-out restores the previous skipping policy; it does not fix decoding.
