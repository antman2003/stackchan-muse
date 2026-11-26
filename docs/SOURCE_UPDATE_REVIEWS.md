# Source update reviews

This file owns dated reviews of official Muse upstream and the read-only
reference repositories. It records source evidence, candidate value,
applicability, limits, resource and license concerns, and the next review date.

This is an evidence and candidate ledger, not the product roadmap. Accepted
product direction and phase placement belong in
[PRODUCT_PLAN.md](PRODUCT_PLAN.md). Merge and conflict analysis belongs in
[UPSTREAM_DIFF_MAP.md](UPSTREAM_DIFF_MAP.md).

## Upstream candidate review — 2026-11-25

This is a review backlog, not a roadmap decision. It records useful work added
to official Muse upstream after this product's previously recorded upstream
tip. Do not move an item into a phase, change its priority, or assume it is a
product capability until it is reviewed with the rest of this plan.

### Review boundary and evidence status

- **Range reviewed:** official `upstream/main`, `693cde9` through `e8d2c98`:
  377 commits from 2026-10-03 through 2026-11-25.
- **Source-confirmed:** the features and limits below come from upstream code,
  Kconfig, documentation, tests, and commit descriptions at `e8d2c98`.
- **Not measured here:** no upstream build was merged, compiled, flashed, or
  tested on this CoreS3 during this review.
- **CoreS3 candidate** means the upstream Kconfig and hardware prerequisites
  appear compatible. It does not mean the feature has passed on this board.
- **Integration constraint:** the current product has about 319 KB free in its
  6 MB application slot and already carries local conversation, TTS, avatar,
  display, and uncommitted VAD/session work. Feature sizes are cumulative and
  must be measured from a product build, not inferred from upstream boards.
- **Toolchain constraint:** upstream moved to ESP-IDF v6.0.3 in `5923fcd`; the
  product environment currently uses v6.0.1. Any code adoption first needs an
  explicit toolchain compatibility decision.

### Conversation and audio candidates

#### Experimental realtime voice calls

- **Upstream:** `4c10588`, with later memory, state, and caption work in
  `90fc339`, `1394440`, `2820607`, and `d2e3b61`.
- **Behavior:** a short talk-button press opens a persistent Muse voice call;
  another press ends it. Audio is streamed in both directions and the server
  performs turn detection. Holding the button can retain the voice-note path.
- **Why useful:** it is an official alternative to the product's bounded
  voice-note session and may reduce client-side session machinery and turn
  latency.
- **CoreS3 status:** candidate, not verified. CoreS3 satisfies the ESP32-S3 and
  PSRAM shape, but `CONFIG_MUSE_REALTIME_VOICE` is off by default and the Muse
  VM must accept calls for the gadget's credentials.
- **Architecture warning:** this is not a small extension to the current
  three-turn loop. It introduces a separate live-call transport and overlaps
  the locally modified `muse_voice.c`, `muse_input.c`, `muse_ui.c`, audio
  playback, and chat-session ownership. Review it as an architectural option,
  not as an automatic replacement.

#### Software AEC and speech barge-in

- **Upstream:** `d5ce21e`; static live-voice buffers later moved to PSRAM in
  `1394440`.
- **Behavior:** Espressif ESP-SR AEC pairs each 20 ms microphone chunk with a
  delayed speaker-reference chunk at 16 kHz. A cleaned near-end voice can stay
  open while Muse speaks, allowing server-side interruption. If AEC cannot
  initialize, the call falls back to half duplex.
- **Why useful:** it directly addresses the hardest part of `P3-M5`: telling
  user speech from the robot's own speaker during playback.
- **CoreS3 status:** candidate, not verified. Upstream measured a Waveshare
  2.06 watch, not CoreS3. CoreS3 needs its own speaker-reference delay,
  self-interruption, heap, largest-block, volume, reconnect, and long-call
  measurements before this can be enabled.
- **Limit:** upstream AEC is wired to realtime calls. Reusing it with local TTS
  and bounded voice-note turns would require an explicit adapter and a locally
  owned interruption/cancel path.

#### Official Hey Muse wake word

- **Upstream:** `ea93659`, with RAM/DMA follow-up `580e9a4` and enablement
  documentation `6a51310`.
- **Behavior:** an on-device int8 ExecuTorch/ESP-NN model detects "Hey Muse",
  then the existing voice-note path captures up to one second of pre-roll and
  energy-VAD endpointed speech. Detection without following speech sends
  nothing. Compile-time and device settings are both opt-in.
- **Measured upstream cost:** about 8–9% of one core, 14 KB internal RAM,
  29 KB runner PSRAM, roughly 133 KB audio buffers, a 23 KB model, and about
  148 KB additional application image on upstream Watcher/BOX-3/StopWatch
  builds. Keeping the microphone and codec powered reduces battery life.
- **Why useful:** it is a tested official candidate for `P3-M3` and supplies a
  model contract, sensitivity choices, false-wake measurements, host tests,
  pre-roll, endpointing, and device-side privacy behavior.
- **CoreS3 status:** candidate, not verified. Upstream reports device runs on
  SenseCAP Watcher and ESP32-S3-BOX-3, not this CoreS3. Real-user detection,
  false wakes, local acoustics, product image size, and interaction with the
  current VAD/session controller remain open.

#### Voice-turn lifecycle and delivery hardening

- **Upstream:** keep turns open while Muse works (`0957983`), show WORKING for
  live calls (`2820607`), report late replies instead of silently dropping
  them (`b4bee64`), retain and resend an unacknowledged voice note (`47abe62`),
  accept transcript-only replies (`21c283b`), and clear stale failure captions
  after recovery (`090b01e`).
- **Why useful:** these changes match the product's separation of listening,
  thinking, working, and speaking, and improve recovery when replies or
  acknowledgements arrive out of order.
- **Product status:** selective-port candidate. The current local session and
  TTS paths have different ownership, so each invariant should first become a
  host or state-transition test rather than be copied as a block.

#### Voice input and playback polish

- **Upstream:** reject accidental short notes (`d0a65ab`), optional
  press-to-toggle recording (`db6093c`), capture/playback resampling
  (`2032bac`, `a0f850b`), reply progress (`6424ae0`), audio-gap-aware speaking
  animation (`0c8cdb9`), and playback-paced live-call captions (`d2e3b61`).
- **Why useful:** these provide reference behavior and regression cases for
  turn admission, non-native audio rates, and text/audio/avatar timing.
- **Product status:** review individually. The CoreS3 already has its own
  hold-to-talk and local-TTS timing decisions; toggle recording is not assumed
  to be a better interaction.

### Display, avatar, and interaction candidates

#### Official multilingual caption stack

- **Upstream:** CJK caption fallback (`eba7df3`), readable CJK on 320x240
  screens (`322ee61`), Korean glyph coverage (`3ba8553`), Emoji captions
  (`cd0aef4`), CJK label text with ASCII fallback (`f9b593c`), Markdown-to-plain
  display (`878d89b`), and expanded reply text sizes (`084c58c`).
- **Why useful:** this may replace or inform parts of the local generated CJK
  font path and covers mixed text, UI labels, Emoji, wrapping, and display-safe
  Markdown more broadly than the current prototype.
- **CoreS3 status:** strong candidate, not measured. Compare glyph coverage,
  flash/PSRAM cost, line height, wrapping, first-text latency, and visual
  quality against the local 16/20 px font work before choosing one stack.

#### On-device answer options

- **Upstream:** `ae42eb9` displays Muse text-option prompts as a touch picker
  and submits one correlated choice without duplicate retries.
- **Why useful:** this offers a clear UI for confirmations, bounded choices,
  and later safe-action approval without requiring speech or the phone.
- **CoreS3 status:** strong candidate because CoreS3 has a touchscreen, mic,
  speaker, and PSRAM. Server event compatibility and fit with the custom avatar
  layout still need simulator and device review.

#### Paired Muse avatar sync, themes, and phone clips

- **Upstream:** optional paired-avatar WebP sync and experimental local H.264
  clip packs (`e2c5525`), plus optional light/dark/automatic appearance
  (`f267f95`).
- **Why useful:** the bounded fetch/cache/decode design, pairing-bound cache,
  background-color hint, and interruption-safe foreground scheduling are
  useful references for downloadable character assets and presentation themes.
- **CoreS3 status:** technically plausible but not automatically desirable.
  The product has a deliberate StackChan identity and custom animated
  renderer. My Muse avatar sync could conflict with that identity, and phone
  clips do not provide a mouth or expression rig. Treat the transport, cache,
  and theme mechanisms separately from the upstream visual product choice.

#### Reply notification and presentation refinements

- **Upstream:** screen flash/ping for a newly arrived reply (`8ca8cf9`), muted
  reply caption layout (`eb58a15`), streamed Markdown cleanup (`878d89b`), and
  option-marker removal from ordinary captions (`f8de1af`).
- **Why useful:** these are candidate presentation rules when replies arrive
  late, audio is muted, or structured content is reduced to a small display.
- **Product status:** selective UX references; none is accepted until checked
  against avatar personality and current caption timing.

### Product architecture and engineering candidates

#### Product control extension hooks

- **Upstream:** `04d67eb` lets an enclosing ESP-IDF product register its own
  control commands and dispatch invocations before the SDK's built-ins without
  copying the SDK control session. It also introduces an optional minimal SDK
  profile and smaller control buffers when daemon requests are disabled.
- **Why useful:** this is a high-value architecture candidate for StackChan
  motion, sensors, camera, and later cancelable actions. Product commands could
  live in a product-owned component while upstream retains transport,
  registration, request correlation, and stale-session result rejection.
- **CoreS3 status:** source-level candidate. Before adoption, review command
  authentication, asynchronous ownership, generation/request-ID lifetime,
  the 8 KiB registration bound, and how irreversible actions expose their
  commit boundary.

#### USB desktop mirror and capture tooling

- **Upstream:** `1ec568f` adds an opt-in cable mirror for changed screen
  rectangles, mouse/touch/key input, audio input/output, screenshots, and
  recordings, with host tests and a documented protocol.
- **Why useful:** it could make display, touch, audio, caption, and interaction
  regression work observable without filming the physical screen, and could
  improve reproducible evidence for Phase 1–3 UI/audio changes.
- **CoreS3 status:** engineering-tool candidate, not a shipping feature. Check
  USB/UART throughput, console coexistence, firmware size, and whether its
  audio path perturbs the latency being measured.

#### Avatar update safety and simulator workflow

- **Upstream:** validate a new avatar before replacement (`9538de6`), restore
  previous/default avatars and inspect status with interruption-safe slot swaps
  (`be78fb3`), and render the custom avatar in the UI simulator (`654cc21`).
- **Why useful:** these are directly reusable workflow ideas for protecting the
  current custom avatar and reviewing visual changes before flashing.
- **Product status:** tooling candidate. Preserve the product's existing avatar
  source and ignored-file policy when evaluating upstream scripts.

#### Connection and delivery reliability

- **Upstream:** faster known-network rejoin and recovery from a failed boot
  join (`b127950`, `9e28d02`), TLS session resume for VM WebSockets and across
  network failures (`935bdf0`, `a05373b`), multi-chunk control-message handling
  (`c1b309e`), and bounds for WebSocket control frames and allocation failures
  (`92418ab`).
- **Why useful:** these reduce reconnection latency and make long-lived
  conversation, tool, and body-control sessions more robust.
- **CoreS3 status:** high-value baseline candidates. Measure reconnect time,
  heap, largest free block, and recovery behavior; do not infer benefit from
  commit descriptions alone.

#### Security and pairing hardening

- **Upstream:** restrict accepted server hosts (`18dcce3`), remove token
  characters from logs and harden pairing decryption cleanup (`249248b`),
  require a fresh physical press for pairing confirmation (`e924c05`), narrow
  trusted root CAs (`c7f706b`), and add the HACL* Curve25519 path with PSA
  fallback (`7072f51`).
- **Why useful:** these should be treated as baseline maintenance, especially
  before exposing motion, camera, or other physical actions.
- **CoreS3 status:** adoption candidates requiring protocol, memory, pairing,
  reconnect, and existing-device migration tests. They are not independent UI
  features.

#### Crash reporting and recovery diagnostics

- **Upstream:** report a crash on the next registration (`a4f4ea9`), retain an
  unsent report across restart while ignoring pre-initialization faults
  (`a443d43`), and clear a waiting report on factory reset (`e8d2c98`).
- **Why useful:** this could distinguish watchdogs, panics, and power cycles in
  long-running physical tests without replacing serial logs.
- **CoreS3 status:** candidate. Review privacy, payload content, flash wear,
  offline persistence, and how a product build identifies its own version.

#### Resource placement and migration work

- **Upstream:** voice-call buffers and other large static allocations moved to
  PSRAM (`90fc339`, `1394440`), with later internal/DMA reserve work such as
  `e17081a`.
- **Why useful:** the product already has low application-slot margin and will
  combine display, networking, local TTS, VAD, AEC, wake word, and future body
  tasks. Explicit internal RAM, DMA RAM, PSRAM, stack, and image-size budgets
  are prerequisites for any adoption above.
- **Product status:** required evaluation method, not a feature. Record before
  and after image size, free heap, largest internal block, DMA-capable memory,
  task stacks, and failure fallback for every selected candidate.

### Future-reference candidates, not current CoreS3 capabilities

- Phone-to-gadget H.264/VP8 video (`e6fe517`), file-backed display images
  (`3880ca5`), and ESP-Mosaico camera capture (`6d5d5ef`) are useful protocol,
  decoder, and command-lifecycle references for the future camera phase. None
  adds a CoreS3 camera or satisfies `P5-M5` by itself.
- StopWatch motion/vibration capability exposure (`010dbd5`) and the documented
  board motion hooks (`7207ce6`) are useful command-shape references. They do
  not provide StackChan servo safety, calibration, limits, or motion control.
- Optional WebAssembly gadget apps (`f2c702b`) and the foreground Timer app
  (`85dc30e`) demonstrate an app lifecycle, but no current product requirement
  justifies their runtime and integration cost.
- New board overlays, e-paper-specific behavior, third-party appliance skills,
  and Linux-only features were reviewed but are not product candidates unless
  a future requirement names them.

### Review questions for later phase placement

When this candidate pool is reviewed with the roadmap, decide one item at a
time:

1. Does official realtime voice replace the bounded voice-note session, remain
   an experiment beside it, or provide only protocols/tests to reuse?
2. Is software AEC first evaluated inside official live calls or adapted to
   local TTS and the existing session controller?
3. Does the official Hey Muse stack replace the planned wake implementation,
   and can its measured resource and false-wake costs fit this CoreS3 product?
4. Which multilingual display stack wins a measured comparison against the
   local CJK work?
5. Should product control extension hooks become the ownership boundary for
   motion, sensors, camera, and cancellation?
6. Which reliability and security commits must land as prerequisites before a
   user-visible feature is adopted?

Only after those questions are answered should selected items be mapped into
existing phases with measurable L0, L1, and, where necessary, L2 criteria.

## Reference repository candidate review — 2026-11-25

This review follows the same boundary as the upstream review above. A useful
reference is evidence or an implementation candidate, not a product capability
and not an automatic roadmap change. The reference worktrees were not merged or
modified; only their remote refs were fetched for comparison.

### Reference update snapshot

| Reference | Range reviewed | New commits | Review result |
|---|---:|---:|---|
| `references/M5Unified` | `fd40d58` → `96576a1` | 156 | Useful CoreS3 power, audio, microphone, and IMU reliability references. |
| `references/Muse-charm-mosaico` | `8d94c42` → `0742ba4` | 7 | Useful transactional character-package and validated voice/UI evidence. |
| `references/StackChan` | `1b57655` → `28b9f0c` | 18 | Useful network diagnostics, LAN transport, power-state, audio, and camera references. |
| `references/StackChan-BSP` | `8d4d6fc` → `e2f3b02` | 5 | Packaging-name/version and workflow maintenance only; no product runtime candidate. |
| `references/StackChan-Muse` | `d6e850b` → `d6e850b` | 0 | No update. Existing reference role is unchanged. |
| `references/xiaozhi-esp32` | `0d576d3d` → `a3134949` | 211 | High-value StackChan neck implementation plus secondary camera, tool, and power references. |

The commit counts include merges, board additions, workflows, documentation,
and features for unrelated hardware. Only candidates relevant to this product
are recorded below.

### High-value embodiment candidate: xiaozhi StackChan neck

- **Reference source:** `references/xiaozhi-esp32`, commit `03a7c65a`, especially
  `main/boards/m5stack/stackchan/{stackchan.cc,config.h,feetech_scs.cc,
  feetech_scs.h,README.md}`.
- **Source-confirmed hardware path:** CoreS3 plus two Feetech SCS0009 servos on
  a 1 Mbaud half-duplex UART. Servo power is gated by pin 0 of the base PY32
  I/O expander, is off after reset, and needs about 200 ms after enable before
  the servos answer reliably. Acknowledged UART traffic or plausible position
  data alone does not prove that servo power is on.
- **Source-confirmed control surface:** `self.neck.get_angles`,
  `self.neck.set_angles`, and `self.neck.set_torque` expose position, bounded
  movement duration, and torque control as device tools.
- **Useful safety patterns:** read and hold the physical startup position before
  commanding a new pose; serialize half-duplex reads and writes; wait for TX to
  leave the wire before reading; check packet length, ID, and checksum; clamp
  inputs both at tool admission and again at the servo-write boundary; cancel
  stale interpolation with a monotonically increasing request token; invalidate
  in-flight motion before torque-off; and use wall-clock eased interpolation so
  bus latency does not stretch a move indefinitely.
- **Measured/reference limits:** pitch is clamped to 5–85 degrees in two places,
  while yaw has no product-specific mechanical-angle limit beyond conversion
  into the servo's raw 0–1000 range. Those numbers belong to that implementation
  and are not accepted limits for this robot until measured against its actual
  body, cable routing, neutral pose, and end stops.
- **Evidence limit:** the contributor reports that the underlying code had run
  across repeated flashes on a real unit, but explicitly says the reduced
  upstream board configuration itself had not been flashed. This is therefore
  a high-value adaptation candidate, not the product's safe motion baseline.
- **Likely roadmap value:** strongest new source for `P4-M1` through `P4-M4`.
  It also supplies concrete cancellation/concurrency cases for `P4-M5`, but it
  does not implement this product's shared character-state or motion/audio
  arbitration.
- **Reuse status:** conceptual only at this review. `xiaozhi-esp32` is MIT
  licensed; its vendored clean-room Feetech driver carries a separate MIT
  notice. If code is later copied or adapted, retain the applicable copyright
  and license notices and record the exact source revision.

### M5Unified CoreS3 and low-level reliability candidates

- **Reference source:** `references/M5Unified`, `fd40d58..96576a1`, release
  series 0.2.26 through 0.3.0.
- **CoreS3 power:** precharge the CoreS3 BUS output before enabling it
  (`a98dc51`), configure the AXP2101 TS pin as external input so charging is not
  blocked (`5eb09b2`), and initialize the CoreS3-family charge voltage to 4.2 V
  (`705ef59`). These are board-driver references, not instructions to change
  the product PMIC configuration without checking its present driver.
- **Microphone safety:** bound `record()` writes and reject empty requests
  (`63fabaa`); coordinate recording requested from a release callback with the
  request lock (`bf4ee5b`). These are useful concurrency and buffer regression
  cases for future simultaneous capture/playback work.
- **Speaker reliability:** serialize speaker request publication against
  shutdown (`bb7c9b6`), keep DMA fed at the hold level while waiting for new
  data (`c039679`), and enlarge the speaker task's fixed stack
  (`23a1591`). These are candidates to compare with observed CoreS3 underruns,
  tails, or task-stack pressure rather than changes to import blindly.
- **Sensor reliability:** the BMI270 reset-delay fix (`f632a84`) is relevant
  before Phase 5 treats IMU readings as product events.
- **Reuse status:** reference concepts only. The product currently reaches its
  hardware through the Muse/ESP-IDF board path, not by linking this repository,
  so any reuse first needs a call-path comparison and license/attribution check.

### Muse Charm 2.0 character and presentation candidates

- **Reference source:** `references/Muse-charm-mosaico`, `8d94c42..0742ba4`,
  published as Muse Charm 2.0 on Vibe Mode 0.2 / Recovery ABI 2.
- **Source-confirmed transaction shape:** a character task downloads into NAND,
  checks package integrity and compatibility, stages the candidate, preserves
  an initial-character backup plus a previous-character backup, records job
  state, and routes installation/recovery through the recovery runtime. A mount
  failure does not automatically format storage.
- **Why useful:** staging, last-known-good retention, interruption-safe job
  records, compatibility contracts, and explicit recovery are strong reference
  patterns for any future downloadable StackChan character or animation pack.
  The pack-building and runtime-validation tools also separate generated source,
  host preview, packaged assets, and device installation evidence.
- **Validated upstream-reference result:** the original character, held-button
  conversation, text reply, Qwen reading, gesture navigation, and expanded
  scrolling dialogue were reported as hardware-tested after the ABI 2
  migration.
- **Unverified limit:** installation and recovery of a new ABI 2 character pack
  were still awaiting device integration. Do not describe the transactional
  design as a proven end-to-end recovery feature.
- **Product fit:** adopt the transaction and evidence model independently from
  the Mosaico-specific ABI, NAND layout, GSP player, UI assets, and Qwen
  credentials. The current product's compiled custom avatar remains the
  baseline until a separate downloadable-asset requirement is accepted.
- **Reuse status:** conceptual only. The application is Apache-2.0 and includes
  third-party fonts/assets with their own notices; any later asset or code reuse
  needs file-level license review.

### Official StackChan firmware reference candidates

- **Reference source:** `references/StackChan`, `1b57655..28b9f0c`, mainly
  firmware releases 1.6.0 (`94856a7`) and 1.6.2 (`0808a47`).
- **Network diagnosis:** a bounded background diagnostic distinguishes Wi-Fi,
  service reachability, HTTP status, latency, and failure detail, while
  preventing closed pages from accumulating diagnostic tasks. This is a useful
  model for separating local Wi-Fi, Muse reachability, TTS reachability, and
  server failures in product logs or settings.
- **LAN-first transport:** video and remote control prefer LAN, use bounded
  sends, and fall back to cloud. The ownership and fallback pattern may inform
  future camera/control work; it is not required for the current Muse session.
- **CoreS3 power state:** PMIC reads validate status and battery values, cache
  the last good state under a mutex, rate-limit repeated error logs, announce
  recovery, and change power-save behavior only after a valid status read. This
  is a useful fail-safe pattern for later battery and sleep work.
- **Driver migration:** firmware 1.6.2 moved toward upstream audio and camera
  drivers and reduced photo-upload memory pressure. The same release moved to
  ESP-IDF 6.1 and Xiaozhi 2.5.2, so its driver choices cannot be transplanted
  into the current ESP-IDF v6.0.1 Muse product without dependency analysis.
- **Evidence limit:** the release reports public-source builds, motion host
  tests, and hardware verification of main functions and OTA, while the public
  authentication placeholder was build-tested only. Preserve that distinction
  when using it as evidence.
- **Reuse status:** conceptual/reference implementation only. Identify the
  exact file and license before any later copy or adaptation.

### Secondary xiaozhi candidates beyond the neck

- **Camera upload:** fixed JPEG size estimation and bounded/fixed-length upload
  work (`9f49a7fb`, `59efe48e`) provides failure cases for `P5-M5`: oversized
  writes, servers that reject chunked request bodies, UTF-8-safe truncation of
  metadata, and the RAM tradeoff of buffering a complete JPEG request.
- **Tool protocol:** MCP 2026-07-28 support (`69f22bf2`) adds bounded tool
  frames, per-request vision metadata, camera-upload reuse, and protocol tests.
  Official Muse product-control hooks remain the preferred first source for
  this product; use xiaozhi only when the official path lacks the needed
  lifecycle behavior.
- **Power settings:** configurable sleep timers and safe live application of
  power-saving settings (`f7773825`, `8d7ef6d0`) are useful later for Phase 5
  and battery policy, not for the active conversation milestone.
- **AEC/wake-word note:** this update range mostly refactors wake-word listing
  and board selection; it does not add a new general AFE/AEC architecture that
  supersedes the existing xiaozhi reference already recorded in this plan.

### Reviewed updates with no current product candidate

- `StackChan-BSP` 1.1.1 restores its Arduino package name to `M5StackChan` and
  updates metadata/workflows. The runtime API relevant to this product did not
  change in the reviewed range.
- `StackChan-Muse` has no new commit after `d6e850b`; its existing role as a
  read-only source preview for Muse tools, sensors, and bounded half-duplex
  conversation is unchanged.
- Unrelated board ports, appliance integrations, web-search credentials,
  release automation, and mobile-app artwork were reviewed but are not added
  to the product candidate pool.

### Two-month reference review cadence

- **Cadence:** manually review official Muse upstream and all repositories under
  `references/` every two calendar months.
- **Current review:** 2026-11-25.
- **Next planned review:** 2027-01-25. If that date is missed, review at the next
  project session and set the following date two calendar months from the
  completed review.
- **Procedure:** fetch remote refs without merging; compare each recorded tip to
  its current default-branch remote tip; inspect source, tests, documentation,
  hardware evidence, resource costs, and license; append a new dated review;
  keep facts, reported measurements, local measurements, and hypotheses
  separate.
- **Roadmap rule:** a recurring review may add or close candidates, but never
  moves work into a phase automatically. Phase placement still requires the
  focused architecture and tradeoff review described above.
- **Automation status:** this is a documented project cadence, not an installed
  scheduled job or external reminder.
