# Product plan

Where we are going. This is the canonical product plan.

Live status is `PROJECT_STATUS.md`. How work is done is `ENGINEERING_PLAYBOOK.md`. What the firmware does today is `CURRENT_ARCHITECTURE.md`. This file does not claim that future subsystems exist.

## Product vision

The finished robot should feel like the user's Muse as a companion on the desk, not a gadget bolted to a robot body.

### A. Expressive character

A high-resolution avatar, close in spirit to that Muse character. States: idle, listening, thinking, working, speaking, happy, error, sleep/off. Petting and other touch change the expression. Tilt, shake, and pick-up change the expression and, once motion exists, the body. Avatar and body express the same moment.

### B. Natural conversation

Wake word or a manual start. After activation, a continuous multi-turn session: the user does not wake or press for every turn. Low latency, natural Chinese and English, fast time-to-first-text, fast time-to-first-audio, eventual interruption, and an automatic return to listening while the session is active. Readable mixed Chinese and English on the display, wrapping and paging long replies, shown as early as the text exists, with the avatar still present.

### C. Spatial interaction

When a person speaks, estimate their direction and turn the head toward them. This capability is already demonstrated on a StackChan + Muse setup, so it is a confirmed product goal. Also react to proximity, movement, and orientation. Camera use is on demand: one bounded capture when Muse asks, not a continuous vision loop.

### D. Voice-controlled embodiment

Natural language moves the head and body: look left or right, look at me, look up or down, nod, shake the head, turn by an angle, face forward. Commands go through a safe motion layer. Muse tool output does not write raw servo positions.

### E. Electronic pet behavior

Head petting, shake, tilt, and pick-up each get a reaction. The same gesture can differ with conversation state, motion intensity, and orientation. Personality shows up in those responses.

### F. Performance / personality

Choreographed dances synchronized with music, plus other expressive scripted behaviors. Dance is a timed routine, not a new character state.

## Product experience targets

| Target | Concrete goal |
|---|---|
| Fast response | Time the path from end of speech to first audible audio. See the T0–T7 marks in [Validation](#validation-strategy). |
| Natural TTS | A voice that is pleasant in Chinese and English. The current on-device voice is not this. |
| Chinese + English | Both languages spoken and shown. English must not be caption-only. |
| Readable display | Mixed Chinese and English, sensible wrapping, paging or scrolling, text on screen as soon as it exists. |
| Expressive avatar | The states in the vision, readable at a glance, coordinated with speech and with pet reactions. |
| Continuous session | After wake or a manual start, listening returns automatically until timeout, stop, sleep, or power policy. One press per turn is not the finished interaction. |
| Hands-free wake | A wake phrase, ideally "Hi Muse", can start that session. Manual start may ship first. Touch hold-to-talk can remain as a fallback. |
| Speaker orientation | Speech direction becomes a safe yaw target, and the head turns toward the active speaker. |
| Voice-controlled motion | Semantic gestures and angle commands share one safe motion API. |
| Electronic pet | Pet, shake, tilt, and pick-up produce expression and, later, body motion. Reactions can depend on state and intensity. |
| Performance | Music and motion follow one choreography timeline. Servos do not dance from audio amplitude. |
| Embodied behavior | Servo, IMU, proximity, and camera reactions tied to the same interaction state, after conversation quality is acceptable. |

## Current baseline

Board: M5Stack CoreS3 / StackChan, ESP32-S3, 16 MB flash. Toolchain: ESP-IDF v6.0.1 at `C:\esp\esp-idf-v6`.

This classification is the product bar. Whether a milestone is in progress is `PROJECT_STATUS.md`.

### Working and acceptable

- Boot, BLE pairing, and Wi-Fi. Switching Muse account is a phone re-pair, not a firmware change.
- Display comes up. The custom plush avatar is on the device and animates.
- Touch hold-to-talk, and a short tap still pets. A one-pixel slide no longer cancels the hold.
- App-only flashing leaves NVS in place, so pairing and Wi-Fi survive an app update.
- Factory recovery image: `archive/factory/stackchan-factory-backup-16MB.bin`, written at `0x0`. Flash offsets are in `DEVELOPMENT_HISTORY.md`. The partition table is at `0x10000`, not the ESP-IDF default `0x8000`.

### Working but prototype quality

- **On-device Chinese speech (esp-tts / xiaole).** It speaks, and it is wired into the Muse chat turn. It is not a finished feature. The voice is mechanical, English is not spoken on this path, and a reply can take more than 10 seconds. A later design may replace it. Detail: `VOICE_RESEARCH.md`.
- **Avatar.** The plush renderer works. It is not yet the high-resolution, state-synced face in the vision.
- **Captions.** Text can appear, including during the speech prototype. Readable Chinese conversation layout is not finished. A CJK font file exists and is not in the build. Detail: `DISPLAY_AND_CJK.md`.

### Not implemented yet

- Hands-free wake. Research: `WAKE_WORD_RESEARCH.md`.
- Continuous multi-turn conversation. Wake and the session loop are separate. Today's talk path is still one press per turn.
- High-quality Chinese and English TTS, early text, and interruption.
- Electronic-pet reactions beyond the existing short-tap happy face: shake, tilt, pick-up, and body motion with those reactions.
- Servo motion, voice-controlled gestures, IMU reactions, proximity/light behavior, camera as a Muse tool, SD, and LED behavior tied to conversation. Research: `BODY_HARDWARE_RESEARCH.md`.
- Head turn toward the active speaker. The product capability is confirmed by a StackChan + Muse demo. The port is not started, and the reference source is not yet identified in this tree.
- Choreographed, music-synchronized dance.

What the code does today: `CURRENT_ARCHITECTURE.md`.

## Target system direction

These pieces are not in the firmware today. The principle is: state semantics early; shared state infrastructure late. Phases 1, 3, 4, and 5 may locally know that a turn is listening, thinking, working, or speaking. They do not create `robot_behavior`, a behavior manager, a central event bus, or a `character_state` framework to do that. Add a shared subsystem only when more than one implemented output needs it.

Future inputs: touch, IMU, microphones, sound direction, proximity, camera, Muse tool or action requests, and continuous-conversation session state.

Future outputs: avatar, text, TTS and other audio, servo motion, LEDs, and music playback.

```
Muse interaction / tool state
            |
            v
      character / interaction state
       /      |      |      |      \
   avatar    text    TTS   motion   LEDs
                        \
                         music / performance
```

Four later subsystems are likely:

1. A shared character / interaction state. Phase 6 is when avatar, text, TTS, motion, and LEDs consume one state. Phase 6 does not invent the meanings. `working` may appear locally as soon as an action is executing.
2. A safe motion subsystem. Voice commands and speaker direction both end as a yaw or pitch target. Neither writes a raw servo position.
3. A conversation-session controller. Manual start and wake word only make the session active. The controller owns continuity. It does not own wake-word detection, speech recognition, Muse reasoning, TTS synthesis, tool logic, or servos.
4. A perception-input layer for touch, IMU, direction, proximity, and on-demand camera capture.

Character state and behavior are orthogonal. The state list is the interaction phase. An activity is what the robot is doing: orient toward the speaker, nod, shake the head, pet reaction, look left or right, return to neutral, dance, or a scripted gesture. Those activities are not extra character states. Valid pairs include happy while dancing, listening while orienting, speaking while nodding, and working while capturing a frame. A behavior layer may be useful later. It is not implemented, and it is not created until implemented features need it.

Music and performance stay a Phase 7 timeline. Dance is an activity, not a character state.

### Architecture implications

**A future Conversation Session Controller owns continuity.** Manual start and wake word only activate it. While the session is active, one bounded utterance becomes one Muse turn, then thinking, working, or speaking, then an automatic return to listening for a follow-up. Timeout, explicit stop, sleep, or power policy makes the session inactive. The controller also owns the follow-up window, interruption policy, and barge-in coordination. It does not own wake detection, recognition, reasoning, TTS synthesis, individual tools, or servos.

Session state and character state are orthogonal. An active session can be listening, thinking, working, or speaking. `working` does not by itself block the session. The target is that the session can stay receptive during working. No second enum or framework is added for this.

The first continuous-conversation implementation may keep using bounded voice-note turns. The current Hatch client already streams PCM chunks while the user holds, then sends the final chunk after release. A session can play the reply and listen again on that same turn shape. That is valid continuous conversation. Permanent realtime audio to the Muse cloud is not required. Current implementation fact: local capture stops at release or 15 seconds (`MAX_SECS` in `muse_voice.c`). An 8-second constant in the session (`IN_BYTES`) is mic-backlog capacity, not the utterance length. The client will accept 20 seconds of PCM and the recorder never reaches that. A comment says the server stops at 15 seconds; that server limit is unknown. Neither 8 nor 15 seconds is a future product requirement. Source notes: `VOICE_RESEARCH.md`.

**Speaking barge-in is a required target.** If the answer is wrong, irrelevant, or too long, the user speaks, local detection treats that as real user speech, current TTS stops, the new utterance is recorded, and a new Muse turn starts. This is local interruption awareness during playback, not a requirement for a permanent cloud audio stream. The current conversation loop writes the speaker and does not read the microphone while playback runs. There is no AEC or VAD on the product path. A press during playback only partly cancels audio: the software queue drains, and DMA may still play a short tail. Voice barge-in still needs capture during playback, a way to tell the user from the speaker, and a stronger playback cancel. A reference AEC/VAD exists in `references/xiaozhi-esp32` and is not integrated. Details: `VOICE_RESEARCH.md`.

**Working should ideally stay interruptible.** During "Write an email to John and send it," the user should be able to say stop, wait, don't send it, change that, or do this instead, and the current action can be modified or cancelled. An early session implementation may still suspend listening while working if concurrent listening is not yet safe. Target UX and that early limit are both accepted.

**Hearing an interruption and cancelling an action are different.** The session controller may emit a cancel request. Each action owns whether it can honor it. TTS playback is usually cancelable. Servo motion is usually stoppable through the safe motion API. `camera.capture` may cancel or its result may be ignored. A network or tool request depends on that tool. Sending email or another irreversible action may become non-cancelable after commit. Future actions need a way to be interruptible, cancelable, committed, or completed. That is not a framework, and no module is created for it now.

**Sound direction does not drive servos.** Direction estimate, then a filtered target, then the safe motion API, then the servo. Still to find by reading a reference, not by guessing: which implementation produces the estimate, whether it is ESP-SR AFE / DOA or something else, microphone geometry, where the direction is exposed, update rate, confidence, smoothing, how often the head may move, how direction maps to StackChan yaw, jitter, low-confidence behavior, and how this interacts with the session, wake word, and playback. Head motion may need to freeze in some states. That list is porting work. The capability itself is confirmed.

**Voice control uses the same motion API.** "Look left" and "speaker at +30 degrees" both become a safe yaw target. The layer enforces angle limits, speed limits, interpolation, smoothness where needed, a home pose, mechanical limits, stop / cancel, and no abrupt large reversal.

**Pet behavior and conversation must not fight.** If the robot is speaking and the user tilts it, a later design chooses whether that reaction interrupts, overlays, waits, or changes expression only. The rule is not fixed now.

**Dance uses one clock.** Music playback, servo targets, avatar expression, and optional LEDs share a choreography timeline. Servos do not move from audio amplitude. The file format is not chosen yet.

## Reference strategy

| Reference | Use |
|---|---|
| Muse upstream (`facebookincubator/muse-gadget-sdk`) | Protocol, chat, display, board bring-up. Remote `upstream`. |
| `references/Muse-charm-mosaico` | Voice-companion ideas: TTS submit/cancel, UI state, speech sync. Not a drop-in. |
| `references/StackChan-BSP` | First source for StackChan body hardware. |
| `references/StackChan` | Official StackChan application and motion examples. |
| `references/M5Unified` | CoreS3 pin tables when a new bus is needed. The current display and audio path stays on the Espressif CoreS3 BSP that Muse already uses. |
| `references/xiaozhi-esp32` | Secondary only: WakeNet, factory wake partition, and speech prior art. |

Which source wins, and how to attribute a copy, is in the workspace `WORKSPACE_STRUCTURE.md`.

## Product roadmap

Phases follow product dependency. Conversation quality comes before the body. Do not start servo bring-up, speaker-direction porting, dance, or IMU reactions until Conversation UX Foundation is acceptable.

M1–M7 define the current Conversation UX Foundation sprint only. They are not the full-project milestone list. Later phases stay at skeleton level until that phase becomes active. Each later phase is refined before implementation begins. Later milestones use phase-scoped IDs: `P2-M1`, `P3-M1`, and so on. Do not renumber M1–M7.

`PROJECT_STATUS.md` tracks the active sprint, the active milestone, the next action, and blockers. It does not hold the future-phase list. When a later phase becomes active: review that phase's skeleton, refine the milestones, write exact measurable pass criteria, then copy only the active milestone into `PROJECT_STATUS.md`.

### Phase 0 — Stable baseline

**Goal.** Keep the working Muse/CoreS3 system reproducible.

**Preserve.** Boot, pairing, Wi-Fi, display, custom avatar, touch hold-to-talk, the current speech prototype, and app-only flashing that does not wipe NVS.

**Status.** Mostly complete.

**Pass.** Existing behavior still reproduces after later changes.

### Phase 1 — Conversation UX

Highest priority. Do not assume xiaole stays. This phase is one turn done well: latency, natural TTS, time-to-first-text, time-to-first-audio, and text/audio sync. M1–M7 are the detailed milestones for the currently active Conversation UX Foundation sprint. Barge-in belongs with the session loop in Phase 3.

**References.** This tree, `references/Muse-charm-mosaico`, Muse upstream, and `VOICE_RESEARCH.md`.

#### Current sprint — Conversation UX Foundation

**Conversation UX Foundation.** Live status is `PROJECT_STATUS.md`. M1–M5 and M7 have passed. M6 is accepted with its limit: the wait was not shortened. M8 is deferred until the later phases are stable.

M1–M8 below are this sprint only. They are not the milestones for Phases 2–7. Those phases use `P2-M1`, `P3-M1`, and the rest, and they stay skeletons until the phase is active.

| ID | Milestone | Depends on |
|---|---|---|
| M1 | Latency instrumentation | Phase 0 baseline |
| M2 | Baseline measurements on the current path | M1 |
| M3 | TTS architecture evaluation | M1, plus `VOICE_RESEARCH.md`. Can overlap M2. |
| M4 | Chinese/English display foundation | Font/layout work is independent. Final playback-synchronized captions require M5. |
| M5 | High-quality TTS prototype | M3. Do not start by extending xiaole unless M3 selects it. |
| M6 | Shorter time-to-first-audio | M5, measured with M1 |
| M7 | Text and voice state together | M4 and M5 |
| M8 | Encrypt the Azure key in NVS | M5. Deferred on 2026-11-03 until the later phases are stable. |

M4 is in this sprint because readable text is part of conversation UX. Font
and wrapping do not wait on TTS. The accepted caption follows played audio,
not a separate wall clock. Word-boundary timing was not required.

##### M1 — latency instrumentation

- **Goal.** Log T0–T7 on one chat turn.
- **User-visible behavior.** None, beyond unchanged talk and speech.
- **References.** `muse_chat_session.cpp`, `muse_speak.c`, `VOICE_RESEARCH.md`.
- **Files.** Existing chat and speak files. No new subsystem.
- **Steps.** Timestamp the existing hooks. Print the eight marks on the serial log.
- **Test.** One Chinese hold-to-talk turn. Confirm all eight marks appear in order.
- **Pass.** A single turn produces T0–T7 with millisecond deltas.
- **Regression.** Current-sprint checklist in [Validation strategy](#validation-strategy).
- **Git.** Checkpoint only when asked, after the milestone passes.

##### M2 — baseline measurements

- **Goal.** Record the current xiaole path, including turns over 10 seconds.
- **User-visible behavior.** Same as today.
- **References.** M1 log, `VOICE_RESEARCH.md`.
- **Files.** None beyond the M1 logs.
- **Steps.** Several Chinese turns and at least one English turn. Note which gap dominates.
- **Test.** Save the serial timestamps. English must show whether T4–T7 are skipped because this path does not speak English.
- **Pass.** A written baseline with per-gap times, not a single latency number.
- **Result.** Latency investigation found that the dominant remaining first-text delay is server-side from the client perspective. Client-side post-submit overhead is only tens of milliseconds. Further client latency optimization is deferred.
- **Regression.** Current-sprint checklist in [Validation strategy](#validation-strategy).

##### M3 — TTS architecture evaluation

- **Goal.** Choose the next speech architecture, or reject the current one with reasons.
- **User-visible behavior.** None until M5.
- **References.** `VOICE_RESEARCH.md`, Muse-charm-mosaico, upstream Muse, Espressif esp-tts.
- **Files.** A decision in `DECISIONS.md` when accepted. No firmware until the choice is made.
- **Pass.** One selected direction, with the rejected options named and the T0–T7 gaps it is meant to cut.

##### M4 — Chinese/English display foundation

- **Goal.** A reply with mixed Chinese and English is readable, and the avatar remains visible.
- **User-visible behavior.** Larger text, correct wrapping, and a long reply that scrolls left as speech advances.
- **M5 interface.** M5 supplies the actual playback cursor (and provider word timing when available). Network stalls, buffering, pause, or cancellation must stop or move the caption with the audio; a fixed subtitle timer is only an M4 visual experiment.
- **References.** `DISPLAY_AND_CJK.md`, upstream CJK research, the current caption path.
- **Files.** Font asset, caption text path, and the UI file that draws captions. The full U+4E00–U+9FFF 20 px font is about 14 MB of generated C source and 2.1 MB of uncompressed bitmap data. The measured signed firmware is `0x531000`, leaving 13% of each 6 MB app slot.
- **Pass.** Text is readable, Chinese breaks on character boundaries, and the avatar stays on screen. Final pass is joint with M5: the scrolling window follows measured playback position and does not run ahead when playback stops.
- **Result.** PASSED 2026-11-03, jointly with M5. CoreS3 uses the uncompressed 20 px basic-CJK font. A one-line caption reveals reached text from the right and clips at the screen edge by glyph pixels, including a partly visible first glyph. A following sentence continues the same line. After playback, leftover glyphs keep moving off the left edge. A newline no longer replaces the whole line.
- **Regression.** Current-sprint checklist in [Validation strategy](#validation-strategy). Avatar pixels unchanged when the reply is short.

##### M5 — high-quality TTS prototype

- **Goal.** One new speech path that speaks Chinese and English.
- **User-visible behavior.** A reply is heard in the language Muse used, and it does not sound like the xiaole prototype.
- **References.** The M3 decision, `VOICE_RESEARCH.md`.
- **Files.** Whatever M3 names. Leave a source/build rollback to xiaole until the new path is proven; this is not an automatic runtime fallback or a requirement to ship both engines.
- **Initial format.** Azure streaming 16 kHz, 32 kbps mono MP3, reusing the existing MP3 decoder and playback shape. This minimizes the first prototype's integration scope; it is not a latency conclusion.
- **Caption interface.** Expose actual playback progress to M4. Use Azure word-boundary timing if the selected API path provides it; otherwise map decoded/played audio progress to the reply without using a separate wall-clock caption timer.
- **Runtime validation.** For Chinese and English, record T4, the first provider audio byte, T5, T6, and T7 proxy. Report request-to-first-byte separately from first-byte-to-first-PCM so provider/network time is not confused with buffering and decode time.
- **Format fallback.** If MP3 latency is unacceptable, or the first-byte-to-first-PCM segment is material, compare Azure streaming raw 16 kHz mono PCM before changing provider. Keep text, voice, region, and network conditions comparable.
- **Pass.** Both languages produce audible speech. Quality is acceptable for a prototype of the product voice, which xiaole is not. The latency segments are recorded; M5 does not require MP3 to beat the local xiaole T4-to-T5 baseline.
- **Result.** PASSED 2026-11-03 as a home prototype. The device requests Azure raw 16 kHz mono PCM and plays it on the existing onboard path. Chinese uses `zh-CN-XiaoxiaoNeural`; English uses `en-US-JennyNeural`. The key and region live in NVS namespace `muse`, provisioned from a local secret file, and are not logged. Captions advance by played samples over the utterance length, not by word boundaries. The user accepted that mapping and the voice. A formal T4–T7 table was not recorded; that measurement is M6. NVS encryption is not on. Xiaole, esp-tts, and `voice_data` are already out of the product build. If Azure is not ready, the reply stays text.
- **After proof.** In a separate small cleanup, remove xiaole, the esp-tts link, and the `voice_data` partition from the product build. Cloud-TTS failure keeps the reply text instead of falling back to xiaole. This cleanup is done.
- **Regression.** Pairing, hold-to-talk, avatar. If the new path fails, the device still shows text.

##### M6 — shorter time-to-first-audio

- **Goal.** Cut the dominant T0–T7 gap found in M2, on the M5 path.
- **User-visible behavior.** Speech starts earlier on a comparable sentence.
- **Pass.** A before/after table of T0–T7. The chosen gap is smaller, and the other gaps are still measured.
- **Result.** Accepted 2026-11-03 with the limit that speech does not start earlier. One measured turn showed the long gap is Muse text, then about 1–2 s of Azure. Sentence-by-sentence synthesis was tried and rejected because it pauses mid-reply. The device plays one local 16 kHz PCM phrase about 2.5 s after release and stops it when reply PCM arrives. No before/after table shows a smaller T0–T7 gap.

##### M7 — text and voice state together

- **Goal.** Text appears as early as T3 allows, and the avatar shows listening, thinking, and speaking with the turn.
- **User-visible behavior.** Captions do not wait for full playback. The face matches the phase of the turn.
- **Pass.** On one conversational turn, text is visible before T7, and the avatar state changes for listening, thinking, and speaking. A shared `working` presentation across outputs is Phase 6. It is not part of this sprint's pass bar.
- **Result.** PASSED 2026-11-03 by watching one turn. Captions stay with playback and are on screen before speech. The face already changed for hold and release. Speaking used the same round mouth as listening; the talk mouth is now wider, a slit when quiet, and taller than that circle when loud. No new T0–T7 log was taken.

##### M8 — encrypt the Azure key in NVS

- **Goal.** The Azure key and region already stored for M5 are no longer readable as plaintext NVS.
- **User-visible behavior.** Speech continues after the key is provisioned again. A person with the flash dump cannot read the key.
- **Depends on.** M5. Deferred on 2026-11-03 until the later phases are stable. Enabling it writes a one-way eFuse HMAC key and makes the whole NVS partition unreadable, so Wi-Fi, pairing, and the Azure key must be provisioned again.
- **Risk accepted 2026-11-03.** The Azure key, region, Wi-Fi credentials, and pairing data sit in plaintext NVS on this ESP32. A person who has this board, or a dump of its flash, can read them. A person who does not have the board does not get that copy. `git push` does not upload it: the key is not compiled into the firmware, NVS is not a file in the product repository, and the provisioning file lives outside that repository. A check of tracked files on this date found no Azure key, region, or Wi-Fi secret.
- **Files.** ESP-IDF NVS encryption configuration and the existing `muse` settings. No new credential store.
- **Steps.** Enable NVS encryption with the eFuse HMAC key. Re-provision the key and region from the local secret file, because the current plaintext NVS will not decrypt. Confirm boot still reports only whether Azure is configured.
- **Pass.** After reboot and a normal app flash, one Chinese reply still speaks, and the status still omits the key. `erase-flash` clears it and speech stays text until provisioned again.
- **Limit.** The eFuse key write is one-way. This does not replace the key with a short-lived token.

### Phase 2 — Display, avatar, and electronic pet reactions

**Display.** Readable Chinese and English at a usable size, with the avatar still on screen. On CoreS3 a mixed reply is one scrolling line: newlines stay in that line, and a glyph may be partly visible at the left edge.

**Avatar.** Higher-resolution reactions across the character states. The shared state layer is still Phase 6.

**Electronic pet, on the face first.** Extend today's short-tap happy reaction into a real pet. Design the avatar response for shake, tilt, and pick-up, including how intensity and orientation change it. Optional body motion waits until Phase 4 has a safe move. IMU capture itself is Phase 5. Notes: `DISPLAY_AND_CJK.md`.

`P2-M1`, `P2-M2`, and `P2-M3` passed on 2026-11-04. `P2-M4` passed on 2026-11-05. `P2-M1` is the scrolling mixed-language layout, not a second numbering of M4. `P2-M2` is the distinct idle, listening, thinking, and speaking face. `P2-M3` is the short pet and hold-to-talk on the whole face. `P2-M4` is the accepted idle motion faces. Phase 2 is complete. Phase 3 was refined on 2026-11-06, and `P3-M1` is in progress.

#### P2-M1 — Mixed Chinese/English display foundation

- **Goal.** Readable mixed-language conversation text while the avatar stays visible.
- **User-visible behavior.** A reply that mixes Chinese and English can be read, including a long reply, without covering the face.
- **Dependencies.** Sprint M4 if it has already landed. Font and caption notes in `DISPLAY_AND_CJK.md`.
- **Scope.** The 20 px CJK font in the build, and the one-line ticker for a mixed reply. No return to paging. No IMU. No shared character-state object.
- **Automated (L0).** The font asset builds. The linked asset is present. Layout code accepts a mixed CJK/ASCII string and keeps a newline inside the same line.
- **Runtime (L1).** Render or log one fixed mixed Chinese-English test string, including a newline. The ticker path runs. No crash and no allocation failure.
- **Human (L2).** Only whether the size is comfortably readable, and whether the avatar is still visually usable. Run this after L0 and L1 pass.
- **Pass.** Mixed Chinese and English scroll as one line. A newline does not start a second line. The ticker copies whole UTF-8 characters; the left edge may show part of a glyph. Long text remains reachable by scrolling off the left edge. The avatar stays visible.
- **Result.** PASSED 2026-11-04 from the accepted M4 behavior on the device. The 20 px font is linked. Mixed text scrolls as one line, a new sentence stays on that line, leftover glyphs leave at the left, and the face stays visible. The host ticker test was not re-run.
- **Regression.** Boot, hold-to-talk, and the current avatar still work on a short reply.
- **Evidence.** Build result, the test-string log, and the L2 note if one was required.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P2-M2 — Avatar interaction-state reactions

- **Goal.** The avatar distinguishes idle, listening, thinking, and speaking, and later working where that phase is already local.
- **User-visible behavior.** Each of those phases looks different.
- **Dependencies.** `P2-M1` is not required for the renderer. A shared state object is Phase 6 and is not a dependency.
- **Scope.** Distinct reactions on the current avatar path. No new state framework.
- **Automated (L0) / runtime (L1).** A test or debug path forces each state, logs the transition, and shows the renderer received that state.
- **Human (L2).** Only whether the states are visually distinguishable.
- **Pass.** Each required state produces a distinct visible reaction. No transition breaks the current avatar.
- **Result.** PASSED 2026-11-04 from one watched turn. Idle is the resting smile. Hold, release, and speech are visually different, and the speaking mouth opens with the sound instead of staying the listening circle. A forced `face=` log was not captured. Working is not part of this pass.
- **Regression.** Idle and the existing pet tap still draw.
- **Evidence.** State log plus the L2 note.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P2-M3 — Touch / pet reaction

- **Goal.** Head petting produces intentional electronic-pet feedback.
- **User-visible behavior.** A short pet changes the face on purpose. It does not start a Muse turn.
- **Dependencies.** Existing short-tap happy path. `P2-M2` if the reaction should be distinct from speaking.
- **Scope.** Touch gesture to avatar reaction. No body motion.
- **Runtime (L1).** The gesture emits the expected event, and that event reaches the avatar reaction.
- **Human (L2).** Only whether the reaction feels pleasant and intentional.
- **Pass.** A short pet reliably produces the reaction and does not start hold-to-talk.
- **Regression.** A still hold still starts talk. A drag still opens settings.
- **Result.** PASSED 2026-11-04 from watched behavior. A short pet changes the face and does not start a turn. A still hold on the character and on the empty face starts talk. A drag still opens settings. A gesture log was not captured.
- **Evidence.** Gesture log and the L2 note. The log was not captured; the pass is the watched behavior above.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P2-M4 — IMU-reaction UX specification

- **Goal.** Write the expected avatar responses for tilt, shake, and pick-up, including how intensity and orientation change them.
- **User-visible behavior.** None. This milestone does not capture the IMU.
- **Dependencies.** None in firmware. Phase 5 `P5-M3` is what later produces the events. Phase 4 is what later moves the body.
- **Scope.** Documentation only.
- **Validation.** Documentation review only. No device test.
- **Pass.** The spec names the three gestures, the expression for each, and what is deferred to motion.
- **Regression.** A conversation face and a pet still win over these reactions.
- **Evidence.** The accepted spec below. The host films are `tilt_film.png`, `dizzy_film.png`, `scared_film.png`, and `lift_film.png` in the workspace `lab/assets/avatar-preview` folder. That folder is not in this repository.
- **Result.** PASSED 2026-11-05 from review of those films. No IMU read and no device test. The renderer can draw the faces. `muse_ui` leaves the four fields at 0, so the device idle face does not show them until Phase 5 drives them.
- **Git.** Checkpoint only when asked, after the spec is accepted.

Accepted expressions, idle only. If the mode is not idle, or `happy` is at least 0.2, the four fields are ignored. Speech keeps playing. The look follows the StackChan-Muse motion comments (lean downhill, spiral eyes and stars, a surprise mark). The pixels were drawn for this avatar. The reference renderer source was not in that checkout.

- **Tilt.** `tilt` is -1 to 1. Positive is screen right and looks downhill. The body rotates about the feet, and the pupils move toward the low side. A larger magnitude is a deeper lean. No servo.
- **Shake.** `dizzy` is 0 to 1. Spiral eyes, a small round mouth, two sparkles above the hood, and a slow bob. Past about 0.65 a third sparkle appears and the spiral is larger.
- **Pick-up.** `surprise` is 0 to 1. Wide eyes, a small round mouth, a small hop, and a thin white "!" in the empty space above the right of the hood. It is not a badge on the head.
- **Upside down.** `scared` is 0 to 1 and stays until the body is righted. Wide eyes, worried brows, a round mouth, and one blue sweat drop.

Deferred: classifying the IMU events is `P5-M3`. Moving the body is Phase 4. Motion sounds are not part of this spec.

### Phase 3 — Wake and continuous conversation

Wake method and session behavior are separate. This is a major feature. Phase 1 stays one turn done well. The session loop, automatic re-listen, wake word, and barge-in belong here.

**Session first.** Manual start activates a future Conversation Session Controller. That controller owns active versus inactive, the return to listening, the follow-up window, inactivity timeout, explicit stop, sleep or end, interruption policy, and barge-in coordination. The first implementation is half duplex: after playback drains, local endpoint detection finds the start and end of one bounded utterance, the client streams that voice note, and the session listens again after the reply. It does not require a permanent cloud microphone stream. The firmware today stops a hold at about 15 seconds. That is a current implementation fact, not the product's duration requirement.

While speaking, barge-in is required target UX: the user talks, local detection accepts it as user speech, TTS stops, and the new utterance becomes the next turn. That still requires local capture during playback and a way to discriminate user speech. AEC and playback-aware detection are not in the product today. A button press during playback is only a partial cancel. While working, the target is that the user can still say stop or change the task. An early build may suspend listening during working if concurrent listening is not yet safe. The controller requests cancellation. Each tool decides whether the action is still interruptible or already committed.

**Wake second.** Voice wake, starting from a proven WakeNet model if needed, later aiming at "Hi Muse", activates that same session. It does not own the loop. Budget always-on mic, memory, and power. Keep pairing and Wi-Fi.

**Use.** ESP-SR / WakeNet, xiaozhi and StackChan prior art, and `WAKE_WORD_RESEARCH.md`. The old "append the model at `0x822000`" example is stale: that address is the xiaole `voice_data` partition.

Refined 2026-11-06 from the local reference study. `references/StackChan-Muse` demonstrates a half-duplex energy-VAD follow-up loop but no wake word, AEC, or voice barge-in. `references/xiaozhi-esp32` demonstrates separate application state, listening modes, playback-drain coordination, and an ESP-SR AFE path whose AEC depends on an input reference channel. `references/Muse-charm-mosaico` remains push-to-talk and is useful mainly for manual cancellation and playback-drain behavior. These are references, not product capabilities. Bounded streamed turns stay acceptable. Voice barge-in does not require a permanent cloud microphone.

**Future endpointing reference, not current scope.** Amazon describes Alexa endpointing as a dynamic decision that combines acoustic cues, partial-transcript or lexical information, and ASR decoder state, rather than one fixed silence timer ([2018 architecture](https://www.amazon.science/blog/alexa-scientists-address-challenges-of-end-pointing), [new two-stage architecture](https://www.amazon.science/blog/alexa-unveils-new-speech-recognition-text-to-speech-technologies)). This is a useful upgrade direction after the local session loop is measured. Amazon does not publish a fixed Alexa silence duration in these sources, so Alexa does not validate the provisional 800 ms threshold in `P3-M1`.

#### P3-M1 — Manual-start continuous session

- **Goal.** One manual start opens a session that supports more than one conversational turn.
- **User-visible behavior.** Press the CoreS3 side key once, complete up to three speak-and-reply turns without another press, then stop automatically.
- **Dependencies.** A conversation turn that already completes (sprint path). A local half-duplex endpoint detector for speech start and end. Session controller does not exist yet.
- **Scope.** Session active/inactive, a three-turn limit, auto return to listening after playback drains, and local endpointing for each bounded utterance. The endpoint detector may begin with the reference energy-VAD approach, but its thresholds must be measured on this CoreS3. Touch hold-to-talk remains a separate one-shot fallback. Reliable inactivity end belongs to `P3-M2`; wake activation belongs to `P3-M3`. Avatar-tap stop is a non-blocking convenience, not an acceptance requirement.
- **Automated (L0).** Endpoint tests cover speech start, trailing silence, short noise, a pause inside one utterance, and slowly changing background noise.
- **Runtime (L1).** Logs show side-key session start, each completed turn, auto-return to listening after turns 1 and 2, and automatic stop after turn 3.
- **Human (L2).** Not required unless the heard sequence disagrees with the log.
- **Pass.** Three endpointed turns complete from one side-key activation and the session then stops automatically.
- **Regression.** One-shot hold-to-talk still works when no session is active.
- **Evidence.** The serial sequence above.
- **Result.** PASSED 2026-11-08. Two accepted CoreS3 runs completed three endpointed turns from one side-key activation and stopped at the original three-turn limit. Touch hold-to-talk remained a separate one-shot path. P3-M2 later replaced the turn limit with inactivity timeout.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P3-M2 — Follow-up window and timeout

- **Goal.** The session ends after inactivity, and stays open if the user speaks in time.
- **User-visible behavior.** After each reply drains, Muse listens for 10 seconds. Speech beginning in that window continues the session; otherwise the session ends. Stop or sleep immediately closes the session, but does not yet cancel reply audio already playing (`P3-M4`).
- **Dependencies.** `P3-M1`.
- **Scope.** A 10-second follow-up window, timestamps, and the timeout and stop paths. The timer starts after reply playback drains and the 400 ms playback-tail guard; recording, Muse processing, and reply playback do not consume the window. The former three-turn cap is removed.
- **Automated (L0) / runtime (L1).** Activity timestamps, the timeout path, and the explicit stop path.
- **Human (L2).** Not required.
- **Pass.** An active session ends after the configured inactivity window. New speech before timeout extends it. Stop or sleep ends it immediately.
- **Regression.** A turn that is still speaking does not time out as if the user were idle.
- **Evidence.** Timestamp log for timeout, extension, and stop.
- **Result.** PASSED 2026-11-26 on CoreS3. A reply opens a 10-second follow-up window after the unchanged 400 ms playback-tail guard; speech in time continues the session, and silence shows `SESSION ENDED`. Face tap stopped the session, and a serial sleep test logged `session: stop (sleep)` about 11 ms after the sleep event. Touch hold-to-talk still completed one turn without opening a session. The endpoint tail was refined from 0.8 to 1.2 seconds after user testing showed slow speech could be cut off. Spoken waiting phrases are disabled during continuous sessions; one-shot PTT retains them after 5 seconds. Reply-audio cancellation remains P3-M4. The firmware build, app flash, write verification, boot, Wi-Fi, UI, audio, and VM connection passed. The 6 MiB app slot has `0x4f000` bytes (5%) free, below the preferred 10% margin. The host VAD suite was skipped because this machine has no native C compiler; the ESP32-S3 firmware compile passed.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P3-M3 — Wake word starts the same session

- **Goal.** Wake detection triggers the same session-start path as manual activation.
- **User-visible behavior.** The wake phrase opens a session and the first turn proceeds. The phrase target remains "Hi Muse" unless research selects another model first.
- **Dependencies.** `P3-M1`. Wake research in `WAKE_WORD_RESEARCH.md`. Before implementation, that research selects the model, a fixed positive/negative phrase set, and memory, idle-power, miss, and false-trigger acceptance limits.
- **Scope.** Wake event into the existing session-start entry. Wake does not own the follow-up loop. Model memory and always-on power are measured, not assumed.
- **Runtime (L1).** Wake event logged, the same session-start entry used, first turn succeeds.
- **Human (L2).** Run the fixed phrase set selected by the research, not an open-ended trial.
- **Pass.** A wake event and a manual start call the same session-start entry, and the first turn completes. The selected phrase test and resource measurements meet the limits approved before implementation.
- **Regression.** Manual start still works. Pairing and Wi-Fi still connect.
- **Evidence.** Log showing one entry point for both starts.
- **Result.** PASSED 2026-11-29 on CoreS3. The official Hey Muse ExecuTorch model runs locally and hands a qualified wake to the same Conversation Session Controller used by manual start; wake does not own the follow-up loop. User testing confirmed wake from the naturally blanked screen, the first listening turn, bilingual reply captions and audio, and continued conversation. Manual start, Wi-Fi, pairing, Azure playback, and sleep/wake behavior remained working. The session endpoint tail is now 2.0 seconds for slower speech, while the 5-second follow-up inactivity window remains unchanged. Pressing the CoreS3 PWR key during an active session now requests immediate session stop and shows `SESSION ENDED`; its physical-button path is built and flashed but still needs one direct human press check. The signed app is `0x5d1000` bytes in the `0x600000` slot, leaving `0x2f000` bytes (3%); the 30-second post-flash observation found CoreS3, 8 MB PSRAM, audio, Hey Muse listening, Wi-Fi, the Muse VM session, and continuing heartbeats with no panic or reboot loop.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P3-M4 — Manual barge-in

- **Goal.** A manual action during playback interrupts current speech and starts a new turn.
- **User-visible behavior.** A press during the reply stops that reply and takes a new utterance.
- **Dependencies.** `P3-M1`. Today's press-during-reply path is only a partial cancel. See `VOICE_RESEARCH.md`.
- **Scope.** Request upstream turn cancellation, stop accepting and writing reply PCM, clear the software playback queue, measure the codec/DMA tail, and start a new recording. Add a codec/DMA flush only if the board path supports it. Not voice detection.
- **Runtime (L1).** Current-turn cancel, last accepted PCM, last PCM write, and new-recording start are timestamped. The audible tail is measured separately when logs cannot establish speaker silence.
- **Human (L2).** Only a short check of the audible tail, if the log cannot show speaker silence.
- **Pass.** The previous reply does not have to finish before the new turn starts. The cancel-to-last-write interval and audible tail are recorded against limits chosen from the baseline measurement.
- **Regression.** A reply with no interrupt still plays through.
- **Evidence.** Cancel log, last PCM-write timestamp, and record-start timestamp.
- **Git.** Checkpoint only when asked, after the milestone passes.
- **Progress 2026-11-29.** The reply loop now has one asynchronous cancel-and-immediate-record path: it cancels the Hatch reply and Azure synthesis, drains the software PCM queue, then reuses the established 200 ms playback-tail guard before recording. The path is compiled and source-contract tested, but manual PWR interruption has not been runtime-verified and codec/DMA audible tail is unmeasured. P3-M4 remains IN PROGRESS.

#### P3-M5 — Voice barge-in

- **Goal.** User speech during playback interrupts the reply.
- **User-visible behavior.** Talking over the robot stops the reply and starts a new turn. The robot's own speaker does not do that by itself.
- **Dependencies.** `P3-M4` for the cancel path. Simultaneous CoreS3 capture and playback is proven. The CoreS3 routes the AW88298 speaker output back into ES7210 MIC3; M5Stack's current StackChan configuration exposes it as the hardware AEC reference in TDM slot 1, beside MIC1 in slot 0. The product firmware does not configure or consume that path yet.
- **Selected architecture (2026-11-30).** Reconfigure the CoreS3 audio input as four-slot TDM, take one microphone from slot 0 and the hardware speaker reference from slot 1, and feed them to Espressif ESP-SR AEC. Start with `SR_LOW_COST` because this milestone only needs clean enough speech for the local Hey Muse detector; evaluate `FD_LOW_COST` only if measured cancellation is insufficient. Feed the cleaned 16 kHz mono stream into the existing wake runner, then reuse the P3-M4 asynchronous cancel-and-immediate-record path. Do not build a software-reference delay ring unless the hardware reference fails validation.
- **Scope.** Four gates: capture and identify the MIC1/reference slots; measure raw reference correlation and delay; run playback-only and near-end speech through AEC; then integrate the cleaned stream into the P3-M4 cancel path. No permanent cloud audio stream in this milestone.
- **Runtime (L1).** A user-speech event during playback, no false trigger from self-playback alone, a cancel event, and a new recording.
- **Human (L2).** After L1 passes: speak during playback and report only whether the interruption was usable.
- **Pass.** Before integration, approve a fixed playback-only/user-speech test set and false-trigger/detection limits. Record app-image growth, minimum free internal RAM, largest internal block, free PSRAM, AEC processing time, echo suppression, detection latency, cancel latency, and audible tail. The measured run meets the limits: user speech cancels playback, playback alone does not, and a long reply does not destabilize audio, UI, Wi-Fi, or the Muse session.
- **Regression.** Manual barge-in still works. A quiet room during playback does not start a new turn.
- **Evidence.** TDM slot capture, raw/clean level measurements, memory and timing logs, and event logs for true interrupt and self-playback control. Hardware basis: [M5Stack StackChan voice configuration](https://github.com/m5stack/esphome-yaml/blob/main/common/stackchan-voice-assistant-base.yaml). AEC API and resource basis: [Espressif ESP-SR AEC](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/acoustic_echo_cancellation/README.html).
- **Git.** Checkpoint only when asked, after the milestone passes.
- **Progress 2026-11-29.** PROTOTYPE, not passed. During an active session reply only, CoreS3 alternates the existing duplex speaker write and microphone read and feeds those mic frames to the official Hey Muse runner. A detected Hey Muse requests the P3-M4 cancel path and starts the next recording; wake remains disabled during thinking and follow-up listening. Four source-contract tests and the signed CoreS3 build pass. On hardware, a 771-character reply enabled WakeNet during playback and three seconds of playback alone did not self-trigger. Two Windows synthetic voices did not produce a positive reply-time detection, so true voice interruption, cancel latency, audible tail, and natural-room false-trigger limits remain unverified. The final race-fixed image was app-only flashed at `0x20000`, its written-data hash verified, and a 30-second boot observation passed CoreS3, audio, Hey Muse, Wi-Fi, VM connection, heartbeat, and no-panic checks.

#### P3-M6 — Wake-to-realtime conversation

- **Goal.** Deliver the target conversation experience: say Hey Muse once, enter a low-latency realtime voice call, interrupt naturally while Muse speaks, and end the call with an explicit phrase or physical control.
- **User-visible behavior.** In idle, Hey Muse starts one realtime call. During that call the user speaks normally without repeating the wake phrase, can talk over Muse to interrupt it, and can say an approved phrase such as “结束对话” or “goodbye” to return to local wake-word standby. A button remains the deterministic fallback.
- **Existing implementations (research 2026-11-30).** This is integration, not a new protocol. The official Muse Linux client already implements `voice-call --wake-word`: local Hey Muse detection admits `/voice/realtime`, the detector pauses during the call, a five-second no-speech guard closes false wakes, cleanup ends the call, and local wake listening resumes. The official ESP32 client already implements the same realtime route, 16-to-24 kHz audio conversion, 40 ms uploads, streamed reply audio and captions, server VAD interruption, playback flushing, bounded queues, explicit `/voice/end-call`, idle and maximum timers, and host tests. Its current ESP32 UX intentionally keeps wake-started turns as voice notes, so routing a qualified wake to the existing call start is the missing product connection. Official software AEC is also available, but P3-M5's CoreS3 hardware-reference path is preferred. `references/xiaozhi-esp32` independently demonstrates the same state shape: wake opens a persistent audio channel, AEC selects realtime listening, server VAD interrupts speaking, and explicit stop/close returns to idle. `references/StackChan-Muse` supplies a useful but non-realtime precedent for matching completed transcripts against a small goodbye set.
- **Dependencies.** `P3-M3` for qualified idle wake, `P3-M5` for stable AEC and speaking-time microphone input, and the current official realtime-call implementation. The Muse VM must admit this gadget to `/voice/realtime` and `/voice/end-call`; that is an external capability gate, not something firmware can bypass.
- **State owner.** Extend the Conversation Session Controller; do not let the wake detector or AEC own the call. The state map is `IDLE_WAKE → CALL_CONNECTING → CALL_LIVE{LISTENING, SPEAKING, WORKING} → CALL_ENDING → IDLE_WAKE`, with `ERROR → IDLE_WAKE` only after bounded cleanup. WakeNet runs only in `IDLE_WAKE`; during a live call, server VAD and AEC-cleaned audio own turn detection.
- **Reuse map.** Port or merge the official ESP32 call path rather than reimplement it: `muse_voice_call_core.c/.h` for the bounded protocol and lifecycle, `muse_voice_call.cpp/.h` for the session-task bridge, `muse_chat_session.cpp` for Noise streams, and the `run_call()` path in `muse_voice.c` for duplex codec pacing and UI state. Preserve the official `POST /voice/realtime?call_id=…`, 24 kHz/960-sample/40 ms wire format, `hatch.voice.capability.offer` with `end_call_stop`, and explicit `POST /voice/end-call` on every exit. Reuse its host tests before adapting board audio.
- **Wake route.** A qualified Hey Muse event calls the same call-start entry as manual start and carries bounded pre-roll so the user's first words are not lost. Copy the official Linux guard: if no locally voiced speech follows the wake pre-roll within five seconds, end as a false wake, clean up, and re-arm local detection. Never run a second wake detector inside the live call.
- **Duplex and interruption route.** P3-M5 supplies AEC-cleaned 16 kHz mono input continuously. The official call uplink resamples it to 24 kHz and sends one bounded append every 40 ms. Muse's realtime server performs endpointing; a detected near-end utterance flushes queued reply PCM and cancels or supersedes the current response while the call remains open. Playback-only, double-interruption, multiple-volume, speaker-muted, reconnect, and long-call controls must pass before hands-free mode becomes default.
- **End route.** Primary semantic exit is the official `end_call_stop` capability: Muse may return `session_control/stop` when the caller says goodbye. Because VM support is not guaranteed, add a deterministic local fallback over the completed user transcript event: normalize and exact-match an approved bilingual phrase set, request hang-up once, drain only a bounded final tail, then send `/voice/end-call`. Do not use substring matching for short words such as “stop”. The physical button, server EOF, network failure, idle timer, and maximum timer use the same idempotent end path. An unacknowledged end-call remains bounded cleanup and must not silently start a new call.
- **Implementation ladder.** M6.1 imports and host-tests the current official call core with manual start and half-duplex fallback. M6.2 routes Hey Muse to call start and validates false-wake recovery. M6.3 connects P3-M5 hardware-reference AEC and validates natural interruption. M6.4 adds exact transcript exit phrases and the button fallback. M6.5 runs long-duration, reconnect, resource, and UX acceptance before making realtime the default wake behavior.
- **Risk register.** (1) The Muse VM may reject realtime admission, omit `end_call_stop`, or change its wire contract; prove account capability first and keep protocol handling bounded. (2) CoreS3's documented ES7210 hardware-reference slot may not match the product's active codec/TDM configuration; capture and identify every slot before integrating AEC. (3) AEC, resampling, duplex queues, captions, UI, and networking may exceed the remaining internal RAM, PSRAM, CPU, or app partition; measure each increment and retain half-duplex fallback. (4) Weak echo cancellation may let Muse interrupt itself, while aggressive cancellation may suppress nearby user speech; test playback-only and near-end speech separately across volume and distance. (5) Network jitter or slow server responses may grow uplink/downlink queues, increase latency, or leave stale audio after interruption; queues and drain times must stay bounded. (6) Exit phrases may false-trigger or be missed because of transcription, language, or partial text; match only completed normalized transcripts against a small exact set and retain the button fallback. (7) USB loss, Wi-Fi loss, server EOF, or reset during teardown may leave an orphaned remote call or a local controller that never re-arms wake; all exits use one idempotent cleanup path with a maximum deadline. (8) Merging upstream call code may regress the product's large scrolling captions, Azure TTS/voice-note path, screen sleep/wake, or P3-M3 wake behavior; preserve these as explicit regression gates. (9) Sustained duplex audio may expose heat, power, fragmentation, or codec instability not visible in short tests; do not promote realtime to default from a brief successful call.
- **Stepwise validation gates.** Stop at each failed gate, save the stated evidence, and do not start the next gate until the failure is understood or an explicit fallback is selected. Gate 1: use an official desktop/Linux client with this Muse account to prove `/voice/realtime` admission, duplex conversation, interruption, and `/voice/end-call`; save admission and end-reason logs. Gate 2: port the official call core unchanged enough to run its host protocol/lifecycle tests, then add product contract tests for bounded queues and idempotent cleanup; save test output and the reviewed upstream commit. Gate 3: start and end a CoreS3 call manually in half duplex, verifying wire pacing, captions, audio, button exit, server denial, and return to idle wake; save timestamps, end reason, and resource minima. Gate 4: route one qualified Hey Muse event to the same call-start entry, verify first-word pre-roll and five-second false-wake recovery, and prove a second wake cannot create a parallel call; save state-transition logs. Gate 5: capture the CoreS3 four-slot TDM input during known speaker playback and near-end speech, identify microphone/reference slots, polarity, correlation, and delay, and reject the hardware-reference assumption if the evidence disagrees; save raw captures and measurements. Gate 6: validate AEC before cloud integration with playback-only, near-end-only, simultaneous speech, several speaker volumes, speaker muted, and two distances; save echo suppression, near-end attenuation, processing time, and memory headroom. Gate 7: connect cleaned audio to the live call and pass one interruption, repeated interruptions, slow speech, and quiet playback controls; save server speech-start, local flush, audible-tail, and false-interruption results. Gate 8: validate each approved bilingual exit phrase using completed transcripts, plus near-miss phrases, normal sentences containing similar words, button exit, idle timeout, and maximum timeout; save normalized classification and the single cleanup sequence. Gate 9: inject Wi-Fi loss, USB loss where safe, server denial, server EOF, and reconnect during listening and speaking; prove bounded cleanup, no orphaned local session, and successful wake re-arm. Gate 10: run the approved sustained-call duration while recording minimum internal RAM, largest free block, PSRAM, queue high-water marks, CPU timing, temperature/power observations, reconnect behavior, and the full caption/TTS/wake/screen regression suite; only this gate can qualify M6 as the default wake experience.
- **Runtime (L1).** Log wake qualification, call admission and readiness, first uploaded speech, first reply audio, speech-start interruption, playback flush, completed user transcript, end reason, end-call acknowledgment, cleanup completion, and wake re-arm. Logs never include credentials or transcript content.
- **Human (L2).** After automated and controlled-audio gates pass: wake once, complete at least three turns, interrupt two replies at different volumes, end once by phrase and once by button, and verify Hey Muse can start a fresh call afterward.
- **Pass.** Approve limits before implementation for wake-to-ready latency, end-of-user-speech to first audible reply, interruption latency and audible tail, exit-phrase misses and false exits, self-interruption, minimum internal/PSRAM headroom, reconnect recovery, idle power, and a sustained-call duration. All must pass on the final CoreS3 image; a working desktop or Linux call is precedent, not CoreS3 evidence.
- **Regression.** Voice notes remain available until intentionally retired. Manual start and end work without wake. Pairing, Wi-Fi, captions, speaker mute, screen sleep/wake, P3-M3 idle wake, and P3-M4/P3-M5 cancellation tests remain valid. If AEC initialization fails, the call visibly falls back to half duplex rather than streaming echo.
- **Sources.** [Muse ESP32 realtime voice](https://github.com/facebookincubator/muse-gadget-sdk/blob/main/esp32/README.md), [Muse ESP32 software AEC](https://github.com/facebookincubator/muse-gadget-sdk/blob/main/esp32/docs/software-aec.md), [Muse Linux wake-to-call](https://github.com/facebookincubator/muse-gadget-sdk/blob/main/linux/README.md), current official source reviewed at commit `11995aabfb415dd3818a0ab62234b8e0b6da4c46`, and `references/xiaozhi-esp32/main/application.cc`, `main/audio/README.md`, and `main/protocols/protocol.cc`.
- **Status.** RESEARCHED 2026-11-30. Architecture selected; no M6 product code, build, flash, or CoreS3 runtime validation yet.
- **Git.** Checkpoint only when asked, after the milestone passes.

### Phase 4 — Embodied motion and voice control

**Bring-up.** Yaw and pitch, a neutral home pose, limits, smooth interpolation. First test: neutral, a small move inside the published range, back to neutral.

**Safe motion API.** Every later move uses it. Tool output and model text never write a raw servo position.

**Voice control.** Natural-language intent becomes a Muse tool action, then a safe motion command. Semantic gestures and parameterized angles share that API. Speaker-direction turns in Phase 5 use it too.

Do not add a `robot_behavior` layer for this phase. Notes: `BODY_HARDWARE_RESEARCH.md`.

Skeleton only. Refine limits and the API shape before this phase starts. Published servo ranges are design constraints until re-measured.

#### P4-M1 — Safe servo bring-up

- **Goal.** Move yaw and pitch inside a small safe range, then return home.
- **User-visible behavior.** The head moves a little and comes back. It does not slam.
- **Dependencies.** `BODY_HARDWARE_RESEARCH.md`. No conversation feature.
- **Scope.** Neutral, one small positive move, one small negative move, return to neutral. Limits defined before the first move.
- **Automated (L0).** The configuration builds. Commanded limits exist in the config that the move uses.
- **Runtime (L1).** Log requested target and clamped target for neutral, positive, negative, and return.
- **Human (L2).** Required for the first low-range test: watch the mechanism. Later repeats of the same pattern do not need a person if the log shows the same clamps.
- **Pass.** Motion stays inside the configured limits, there is no violent jump, and the head returns to neutral.
- **Regression.** Display, pairing, and hold-to-talk still work with the bus initialized.
- **Evidence.** The four logged targets and the first physical observation.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P4-M2 — Safe motion API

- **Goal.** Every later move goes through one safe interface.
- **User-visible behavior.** None beyond motion that stays inside the same limits.
- **Dependencies.** `P4-M1`.
- **Scope.** Clamp or reject an invalid target, apply a speed limit, and keep Muse tool output off the raw servo write.
- **Automated (L0).** An invalid target is clamped or rejected. The speed limit applies. The tool path has no direct raw servo write.
- **Runtime (L1).** A trajectory log of requested and commanded points.
- **Human (L2).** Not required after `P4-M1` safety validation, unless a new mechanical risk appears.
- **Pass.** Out-of-range and too-fast commands do not reach the servo unchanged. A tool-shaped caller cannot bypass the API.
- **Regression.** The `P4-M1` neutral cycle still passes through the API.
- **Evidence.** Clamp test and the trajectory log.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P4-M3 — Semantic gestures

- **Goal.** Nod, shake head, and face forward are bounded sequences on the safe API.
- **User-visible behavior.** Those three gestures are recognizable.
- **Dependencies.** `P4-M2`.
- **Scope.** Gesture name to a short motion sequence, with completion and cancel events. No language parser yet.
- **Runtime (L1).** Each gesture resolves to a bounded sequence. Completion and cancel events are logged.
- **Human (L2).** Only whether the gesture is recognizable.
- **Pass.** Each named gesture finishes inside the safe limits, or cancel stops it before the next point.
- **Regression.** Face-forward returns to the neutral pose from `P4-M1`.
- **Evidence.** Sequence log and the L2 note.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P4-M4 — Parameterized voice motion

- **Goal.** A spoken or text command such as turn left 20 degrees, look up, or face forward becomes a safe target.
- **User-visible behavior.** The head follows that command and stays inside the limits.
- **Dependencies.** `P4-M2`. A Muse tool or intent path. `P4-M3` for the named poses those commands reuse.
- **Scope.** Intent to a clamped target. The model does not write a raw position.
- **Runtime (L1).** The intent, the safe target, the clamp, and motion completion are logged.
- **Human (L2).** Only whether the motion feels natural and safe, after the log shows the clamp.
- **Pass.** The commanded angle is the safe target or a documented clamp of it, and the move completes or cancels.
- **Regression.** A target outside the limit does not move to the raw number.
- **Evidence.** Intent, target, and completion log.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P4-M5 — Working-action interruption

- **Goal.** Stop or modify a real working action when that action supports it.
- **User-visible behavior.** During a voice-started motion, a follow-up can stop or change it if the action is still interruptible. An action that can no longer change reports that boundary.
- **Dependencies.** `P3-M1` for the active session, `P4-M3` for a cancelable bounded motion, and `P4-M4` for the Muse tool or intent path.
- **Scope.** The session requests cancel or modification. The motion action reports interruptible, canceled, cannot-cancel, committed, or completed as appropriate. No general action framework and no shared character-state layer.
- **Runtime (L1).** Log the active action, interruption request, action response, last commanded trajectory point, and resolved session/action state.
- **Human (L2).** Required only to confirm that the first physical cancellation stops safely.
- **Pass.** A cancelable motion stops before its next unsafe or unwanted trajectory point and reports canceled. A non-cancelable or completed action reports its real boundary, and the session remains coherent.
- **Regression.** A plain question with no tool still follows listening, thinking, speaking. Uninterrupted motions still complete through the safe API.
- **Evidence.** Request, action result, trajectory log, and the first physical safety observation.
- **Git.** Checkpoint only when asked, after the milestone passes.

### Phase 5 — Spatial and sensor perception

**Speaker orientation.** Confirmed product capability: a StackChan + Muse demo already turns toward the person who is speaking. Remaining work is a port, not a feasibility study. Microphone input becomes a direction estimate, then a safe yaw target, then a smooth head turn, while listening continues. Do not invent the estimator, geometry, confidence metric, or yaw mapping until the reference source is identified and read.

**Camera.** On-demand `camera.capture` or another bounded inspection only. Muse decides a picture is needed, one image or a bounded capture is taken, the tool or model uses it, and the conversation continues. That execution is `working`. Continuous camera streaming, always-on scene understanding, always-running detection, and vision-driven autonomous behavior are out of scope. Reconsidering them requires a new product decision.

**Other sensing.** IMU, proximity and light, and sensor-driven reactions. Shake, tilt, and pick-up expressions designed in Phase 2 connect to real IMU events here, and to body motion only through the Phase 4 API.

Skeleton only. Do not invent an accuracy threshold for direction until the reference implementation is read. Continuous autonomous vision stays out of scope.

#### P5-M1 — Speaker-direction reference port

- **Goal.** A usable speaker-direction estimate from the confirmed reference approach, once that source is identified.
- **User-visible behavior.** None required. The estimate is logged.
- **Dependencies.** The reference read that names the estimator. Not a feasibility study. The product capability is already DEMO-CONFIRMED.
- **Scope.** Direction estimate only. No servo write.
- **Runtime (L1).** Logged estimates for known left, center, and right cases.
- **Human (L2).** A person or a controlled speaker may have to stand in those three places. The person reports placement, not whether the feature "works."
- **Pass.** The estimate changes consistently with source direction. No accuracy percentage in this skeleton.
- **Regression.** Microphone capture for a normal voice note still works.
- **Evidence.** The three-case log and the reference file used.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P5-M2 — Turn toward active speaker

- **Goal.** The direction estimate becomes a safe yaw motion.
- **User-visible behavior.** The head turns toward the person who is speaking.
- **Dependencies.** `P5-M1` and `P4-M2`.
- **Scope.** Estimate, filtered target, safe yaw command, final head target. Listening continues.
- **Runtime (L1).** Log the estimate, the filtered target, the safe yaw command, and the final head target.
- **Human (L2).** Confirm the robot visibly turns toward the speaker, after the log shows a legal target.
- **Pass.** The yaw command is inside the safe limits and matches the filtered direction. The head target is that command.
- **Regression.** A low-confidence or missing estimate does not command a raw extreme. Exact low-confidence policy is set when the reference is read.
- **Evidence.** The four-step log.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P5-M3 — IMU events

- **Goal.** Detect tilt, shake, and pick-up as distinct events.
- **User-visible behavior.** None in this milestone except what a later reaction chooses to show. The pass is the event, not the face.
- **Dependencies.** `P2-M4` for the intended meaning of each gesture. This milestone does not implement that spec's drawings by itself.
- **Scope.** Classification from IMU samples. Body motion stays on the Phase 4 API and is not required here.
- **Runtime (L1).** Raw or filtered samples and the classified event.
- **Human (L2).** The person performs the three gestures as the stimulus. Judgment of the result is the log: each gesture produces a stable distinct event.
- **Pass.** Each intended gesture produces a stable distinct event. Stationary noise does not trigger continuously.
- **Regression.** A voice note is not classified as a pick-up.
- **Evidence.** Event log for the three gestures and a stationary interval.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P5-M4 — Proximity / light reaction

- **Goal.** Expose proximity and light events that a later reaction can use.
- **User-visible behavior.** Optional. The pass is the event.
- **Dependencies.** Pin and sensor facts from `BODY_HARDWARE_RESEARCH.md` or the board source. Do not guess the part.
- **Scope.** Sensor value, threshold transition, reaction event.
- **Runtime (L1).** Values, threshold crossings, and the reaction event.
- **Human (L2).** Only to move a hand or object through the test range. Report the placement, not a quality score.
- **Pass.** A crossing of the configured threshold emits one reaction event, and the resting value does not repeat it.
- **Regression.** Display brightness, if shared with the light path, still comes up.
- **Evidence.** Value and event log.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P5-M5 — On-demand camera.capture

- **Goal.** Muse can request one bounded visual capture.
- **User-visible behavior.** A capture happens when asked. The camera does not stay on.
- **Dependencies.** A tool path. `working` may be local for the duration of the capture. No shared state object.
- **Scope.** One tool invocation, one image or bounded capture, result back to the tool path. Continuous streaming, always-on detection, and autonomous vision are out of scope.
- **Automated (L0) / runtime (L1).** Tool invocation, capture success, a valid image returned, the result on the Muse or tool path, and state entering and leaving working.
- **Human (L2).** Optional look at the captured frame. Not required to prove the tool returned.
- **Pass.** One request returns one valid image and the capture does not keep running.
- **Regression.** A turn with no capture does not open the camera.
- **Evidence.** Tool result and the working enter/leave log.
- **Git.** Checkpoint only when asked, after the milestone passes.

### Phase 6 — Integrated character

Only after voice, display, the session loop, motion, and perception have each been validated on their own. This phase does not invent the state meanings. It is where those meanings become one shared state that avatar, text, TTS, motion, and LEDs all read. Do not add `robot_behavior`, a behavior manager, a central event bus, or a `character_state` framework before then.

**Character states.** idle, listening, thinking, working, speaking, happy, error, sleep/off. Activities such as dance, nod, and orient-to-speaker are not in this list.

- **thinking** — Muse is interpreting the request, reasoning, planning, forming an answer, or deciding which action or tool to use.
- **working** — Muse has already decided, and a task is executing. This is a general agent execution state, not a motion state. It includes a phone call, composing or editing, sending a message or email, an external tool, a network request, a file operation, a research workflow, `camera.capture`, a sensor read, robot motion, a longer tool, or any later agent workflow that has left reasoning and entered execution.
- **speaking** — Muse is presenting the result to the user.

During an active session, a plain question such as "Why is the sky blue?" is listening, thinking, speaking, listening. A task such as "Call John" or "Write me a short email and send it" inserts working after thinking. The session ends to idle or sleep/off on timeout, stop, sleep, power policy, or the user leaving.

```
listening -> thinking -> speaking -> listening
```

```
listening -> thinking -> working -> speaking -> listening
```

Avatar, text, TTS, servo motion, and LEDs read that same shared state. Touch, IMU, direction, proximity, an on-demand capture, and the session can feed it. Pet reactions and speaker turns become state-aware here. Earlier phases may already treat an executing task as `working` locally. Phase 6 is what makes that visible to every output.

For `working` specifically:

- **Avatar.** An active or busy animation, distinct from thinking.
- **Text.** A short status or progress line when that helps.
- **Motion.** Calm purposeful movement, not the speaking motion.
- **TTS.** Normally silent, unless an intermediate status is intentionally announced.
- **LEDs.** An active or busy indication, distinct from thinking and speaking.

Skeleton only. Do not start this phase until more than one implemented output needs the same state. Do not add a behavior manager in `P6-M1`.

#### P6-M1 — Shared character-state interface

- **Goal.** Promote the local phase names into one shared state that more than one output reads.
- **User-visible behavior.** None beyond outputs that already follow the phase. Correctness is the transition log.
- **Dependencies.** At least two implemented consumers. Until then this milestone stays a skeleton.
- **Scope.** The shared state and its transitions. Not dance, nod, or orient-to-speaker as states.
- **Automated (L0).** Transition tests. Invalid transitions are rejected or logged if the interface defines them.
- **Runtime (L1).** One plain turn logs listening, thinking, speaking. One action turn logs listening, thinking, working, speaking.
- **Human (L2).** Not required for state correctness.
- **Pass.** Those two sequences appear in order. A second output reads the same values.
- **Regression.** A board that does not use the new outputs still completes a voice note.
- **Evidence.** Transition test and the two turn logs.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P6-M2 — Shared presentation

- **Goal.** Avatar, text, and TTS consume the same state semantics.
- **User-visible behavior.** Face, caption, and speech belong to the same phase of the turn.
- **Dependencies.** `P6-M1`. Sprint M7 may already pair face and text locally. This milestone is the shared source.
- **Scope.** Those three outputs. Motion and LEDs are `P6-M3`.
- **Runtime (L1).** Timestamps show state changes and the output each one drove.
- **Human (L2).** Only whether the presentation feels coherent, after the timestamps line up.
- **Pass.** On one turn, avatar, text, and speech events are tied to the same state sequence.
- **Regression.** Text still appears without waiting for playback to finish.
- **Evidence.** The aligned timestamp log.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P6-M3 — State-aware motion / LEDs

- **Goal.** Motion and LEDs follow the shared state and do not fight the conversation.
- **User-visible behavior.** Movement and lights match the phase and stay safe.
- **Dependencies.** `P6-M1` and `P4-M2`. LEDs only if that output exists.
- **Scope.** State plus the active behavior, and a record of which output won if both want the head.
- **Runtime (L1).** State, active behavior, and the arbitration result are logged.
- **Human (L2).** Whether the physical result feels distracting or unsafe.
- **Pass.** A logged conflict has one winner. The servo command stays inside the safe limits.
- **Regression.** Face-forward and a voice note can run without a raw servo write.
- **Evidence.** Arbitration log.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P6-M4 — Behavior/activity arbitration

- **Goal.** When pet, speaker orientation, a gesture, speaking, working, and a dance request overlap, one outcome is defined.
- **User-visible behavior.** The robot does not stack contradictory motions.
- **Dependencies.** The activities that actually overlap. Do not design the full matrix before those conflicts exist.
- **Scope.** Only the conflicts that implemented features already produce.
- **Validation.** Define L0, L1, and any L2 when the first real conflict is known. This skeleton does not invent the policy.
- **Pass.** Written when that conflict is specified.
- **Regression.** Written with the pass criteria.
- **Evidence.** The conflict case and the chosen outcome.
- **Git.** Checkpoint only when asked, after the milestone passes.

### Phase 7 — Choreography and performance

After reliable audio playback, safe smooth servos, and Phase 6 coordination. Kept separate from Phase 6: a dance needs its own timeline shared by music, yaw and pitch targets, avatar expression, and optional LEDs. That clock is not the character-state layer.

Events on that timeline may later include a timestamp, yaw target, pitch target, avatar expression, an LED action, or a sound cue. The file format is not chosen yet. Motion still goes through the safe motion API. Servos do not follow audio amplitude.

Skeleton only. The timeline is not the character-state layer. Refine the file format when this phase becomes active.

#### P7-M1 — Shared performance clock

- **Goal.** One timeline schedules music and choreography events.
- **User-visible behavior.** None until a routine plays.
- **Dependencies.** Reliable audio playback. Servos are not required for the scheduler itself.
- **Scope.** Deterministic event times. No amplitude-driven servos.
- **Automated (L0).** The same event list schedules the same timestamps.
- **Runtime (L1).** Measured drift between the audio clock and choreography event times.
- **Human (L2).** Not required.
- **Pass.** A fixed script produces the same schedule, and drift is reported as a number. The acceptable drift is set when the clock is chosen.
- **Regression.** Ordinary TTS playback does not use the dance clock.
- **Evidence.** Schedule dump and the drift measurement.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P7-M2 — Basic choreography sequence

- **Goal.** A short scripted yaw and pitch routine runs on the safe motion API.
- **User-visible behavior.** The head follows that short routine.
- **Dependencies.** `P7-M1` and `P4-M2`.
- **Scope.** One short sequence. No music requirement yet.
- **Runtime (L1).** Event order and timestamps.
- **Human (L2).** Whether the motion resembles the intended choreography.
- **Pass.** Logged events match the script order, and every target stays inside the safe limits.
- **Regression.** Cancel stops the routine without a raw jump to an extreme.
- **Evidence.** Timestamped event log.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P7-M3 — Music + servo synchronization

- **Goal.** Motion follows choreography time while music plays.
- **User-visible behavior.** The routine lines up with the music.
- **Dependencies.** `P7-M1` and `P7-M2`.
- **Scope.** Scheduled time versus actual motion time. Servos still do not follow amplitude.
- **Runtime (L1).** Scheduled versus actual motion timestamps.
- **Human (L2).** Whether the synchronization feels convincing, after the timestamp error is known.
- **Pass.** The timestamp error is measured for each motion event. The allowed error is set when the routine exists, not in this skeleton.
- **Regression.** Stopping the music stops or cancels the motion schedule.
- **Evidence.** Scheduled-versus-actual table.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P7-M4 — Avatar / LED synchronization

- **Goal.** Avatar and LED events use the same performance timeline.
- **User-visible behavior.** Face and lights change on the routine's beats.
- **Dependencies.** `P7-M1`. LEDs only if that output exists. Avatar can land first.
- **Scope.** Multi-output events on one clock. Not a new character state.
- **Runtime (L1).** One timestamped log of avatar, LED, and clock events.
- **Human (L2).** Whether the picture looks coherent.
- **Pass.** Each scripted avatar or LED event appears in the log at its scheduled time, within the tolerance set with `P7-M3`.
- **Regression.** A non-dance turn does not fire dance expressions.
- **Evidence.** The multi-output log.
- **Git.** Checkpoint only when asked, after the milestone passes.

#### P7-M5 — Reusable dance routine

- **Goal.** One complete dance can be triggered and runs through its timeline.
- **User-visible behavior.** One named dance plays and finishes.
- **Dependencies.** `P7-M2`, `P7-M3`, and `P7-M4` for the outputs that routine uses.
- **Scope.** One routine, triggered on purpose, through the safe motion API.
- **Runtime (L1).** The full timeline completes, no scripted event is missing, and motion stays inside the safe limits.
- **Human (L2).** Final acceptance only after L1: the dance feels intentional, and music, motion, and avatar are acceptably synchronized.
- **Pass.** L1 shows a complete timeline inside the limits. L2 is the subjective acceptance, recorded separately from the log.
- **Regression.** Triggering the dance twice does not leave the head outside neutral at the end, unless the script says so.
- **Evidence.** Full timeline log and the short L2 acceptance.
- **Git.** Checkpoint only when asked, after the milestone passes.

## Validation strategy

Human involvement should be minimized. Prefer a log, a timestamp, or a check over asking a person to decide whether something "works."

| Level | Use when | Examples |
|---|---|---|
| L0 — Automated | The condition can be built, compiled, or checked without the robot in the loop. | Build, static checks, assertions, known-output checks, state-transition tests, timing in a harness. |
| L1 — Runtime observable | The condition needs the device, and the device can report it. | Serial logs, measured latency, sensor values, tool responses, state transitions, motion targets, audio start and stop. |
| L2 — Human | The property is inherently subjective or physical, and a log cannot judge it. | Voice sounds natural. Text is comfortably readable. An avatar reaction feels right. A servo move feels safe or smooth. A dance feels synchronized. A wake phrase is acceptable in the room. |

Default order: L0 first, then L1 when hardware or runtime evidence is required, then L2 only when automation cannot meaningfully judge the requirement. L0 and L1 must pass before any L2 procedure. Human verification is a short script, not an open trial.

Do not ask a person to verify a fact that logs, timing, source, or an automated check can establish. The playbook states the same rule.

A person is appropriate for subjective TTS quality, visual readability, avatar personality, wake-word usability in the room, the first servo safety watch, supplying a physical gesture or object as a stimulus, perceived motion smoothness, and dance synchronization quality. Even then the automated and runtime checks pass first. The ask names the actions and the only answers wanted. It does not say "try it and tell me if it works."

Every milestone, once refined, records:

- Goal
- User-visible behavior
- Dependencies
- Expected implementation scope
- Automated validation (L0)
- Runtime or hardware validation (L1)
- Human validation (L2), only if needed
- Pass criteria
- Regression criteria
- Evidence to record
- Git checkpoint

Pass criteria stay measurable. "Works," "better," "feels faster," and "looks okay" are not pass criteria. Prefer: the expected transitions appear in order, a latency log contains T0–T7, a servo target stays inside configured limits, a capture returns a valid image, a wake event reaches session start, the session returns to listening, or cancel stops new PCM writes within a measured interval. Subjective L2 notes are recorded beside those criteria, not instead of them.

Phase 2–7 entries above are skeletons. Exact numbers that are still unknown stay unset until that phase is refined.

The lifecycle is `ENGINEERING_PLAYBOOK.md`.

Latency work uses these marks. "Faster" is not a result.

| Mark | Meaning |
|---|---|
| T0 | End of user speech, or touch release |
| T1 | Muse request sent |
| T2 | First response data |
| T3 | Full reply text available |
| T4 | TTS requested |
| T5 | First PCM or audio available |
| T6 | First PCM or audio submitted to playback |
| T7 | First audible audio |

Report each mark in milliseconds from T0, and the gap that dominates.

T7 in this table is true audible onset. Firmware may record a clearly identified playback proxy until external audio measurement is available.

**Regression checklist for firmware changes in the current sprint**

- Boot reaches the avatar.
- The existing pairing and Wi-Fi still connect. Prefer an app-only flash.
- Hold-to-talk still starts a Muse turn. A short tap still pets.
- The custom avatar still draws.
- The xiaole prototype still speaks Chinese until a replacement is intentionally swapped in.
- `sdkconfig.token` and `muse_font_cjk_20.c` stay untracked.

## Source update review ledger

Dated reviews of official Muse upstream and the read-only reference repositories
live in [SOURCE_UPDATE_REVIEWS.md](SOURCE_UPDATE_REVIEWS.md). New source evidence and candidates are
recorded there every two calendar months; the next planned review is
2027-01-25. A candidate does not enter this plan or change phase priority until
it is reviewed and explicitly accepted.
