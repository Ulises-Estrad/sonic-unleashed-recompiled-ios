# Verification for Arcade 1.0.19 Titan

The Windows route tests used a separate profile and scripted controller input in the game engine. The packaged executable also passed a fresh extraction and launch check. The test controls and capture hooks are absent from the release builds.

## Titan.4 iOS attack fix

The crash report matched the Titan.3 iPhone executable. It traced a Metal texture copy to the attack smear in `TitanNative::drawScene`. At default brightness, the effect could receive a display drawable. The copy routine treated that drawable as a regular texture and read from the wrong field.

Titan combat now uses a separate texture on iOS. The smear checks the active target and its size before copying. It skips a frame if the target has just changed. The Metal backend resolves each texture through the correct object and rejects missing or [framebuffer-only textures](https://developer.apple.com/documentation/metal/mtltexture/isframebufferonly?language=objc) before starting the copy.

| Windows engine test with iOS target selection | Outcome |
| --- | --- |
| Japanese, 75% scale, 50% brightness | Cleared all seven heads, entered Titan, paused and resumed, then reached Results and Arcade. All 1,472 attack samples came from the separate texture. |
| English, 100% scale, 50% brightness | Took damage and finished Titan. All 1,454 samples stayed in bounds. |
| Japanese, 75% scale, 51% brightness | Confirmed Restart during combat, resumed attacks at the Titan checkpoint, finished and returned to Arcade. |

The copy test used a simulated encoder at three viewport sizes including 2796 × 1290. It covered unavailable targets, display-only resources and offscreen attacks. The [arm64 build](https://github.com/Ulises-Estrad/sonic-unleashed-recompiled-ios/actions/runs/49669951473) passed the native tests. The packaged executable contains the new texture lookup and drawable check. The full IPA matched all 1,573 game files and reassembled from six verified pieces. A playthrough on physical iPhone hardware remains pending.

| Full download | SHA-256 |
| --- | --- |
| `Arcade-iOS-1.0.19-Titan.4.ipa` | `bf125ad4fe019b189ef1de41842286963a1b4df7b9022f08ac101e3f7a4084c3` |

## Titan.3 voice update

The Windows tests used separate profiles with the text and voice languages set independently. In both runs Sonic took damage twice, completed the fight with Triangle, played the ending once and returned from Results to Arcade.

| Voice language | Text | Start | Audio verified |
| --- | --- | --- | --- |
| Japanese | English | Seven shield heads, with the event and gameplay threads separated as on iOS | All eight Japanese clips |
| English | Japanese | Titan practice | All eight original English clips |

The tests logged each voice cue and recorded the game mix before the master volume control. For each of the eight cues, the waveform in the recording matched the selected language more closely than the other language. The original 40 entries in `Audio.bin` remain byte-identical. The eight additional 48 kHz stereo clips match the approved cuts. The native test also covers switching languages without reloading, missing or empty Japanese clips and shared effects.

The [arm64 iOS build](https://github.com/Ulises-Estrad/sonic-unleashed-recompiled-ios/actions/runs/49599167159) passed its native checks. All 1,573 shared files in the full IPA match the [content manifest](../arcade/content.sha256). The Windows archive passed 7-Zip verification and a clean extraction and launch check. The helper reconstructed both files from six parts apiece. Installation and audio on physical iPhone hardware still need confirmation.

| Full download | SHA-256 |
| --- | --- |
| `Arcade-Windows-1.0.19-Titan.3.7z` | `25476d477f6751babcc32536e9242ee150c6b7db23ac7a4fcb0810e496543f95` |
| `Arcade-iOS-1.0.19-Titan.3.ipa` | `57d35d8004649fd5e84c53df2d116590dada9300232c7311fcd27e6a5faddf7f` |

## Titan.2 iOS shield-to-Titan update

iOS runs the game on a worker thread. The previous build checked for the shield-clear request on the UIKit thread, so the request stayed pending after the last head. The updated game checks the request on the thread that owns the gameplay loop.

A Windows test used the same split between the main event loop and the guest game. With the previous check, the normal seven-head clear left the request pending. With the fix, the controller defeated all seven heads, started Titan on the next frame, reached **04:21.65, S** and returned to the Arcade selector. The original ending played once, and the Results time matched the time at the final strike.

The corrected [arm64 build](https://github.com/Ulises-Estrad/sonic-unleashed-recompiled-ios/actions/runs/49583679014) passed packaging and integrity checks. The 2.28 GB IPA contains the same 1,573 verified game data files. Its SHA-256 is `ca526a0e51e7c162a3f5412c17e05f960afba0bdbeb2d1af97e0dd3974f01d90`. A physical iPhone playthrough is still pending.

## Arcade and Dark Gaia

| Check | Result |
| --- | --- |
| Country selector | Launched all 53 choices across nine countries in one process. Checked the stage identifier, pause menu, exit confirmation and return to the same country for each choice. See the [route log](Arcade-routes.csv). |
| Re-entry | Loaded Eggmanland Act 1 and then Dark Gaia. Verified the solo state, both edited voice banks and the hidden partner model. Other bosses started with their usual state. |
| Boost sections | Confirmed Quit returns to the selector from all three sections. Confirmed Restart returns to section two when started there. |
| Checkpoints | Exercised pause, cancellation, restart confirmation, death and retry in the Titan fight. |
| Shield through Results | Cleared the seven heads, entered combat, reduced 9,600 HP to zero with the finisher and observed one ending event. The time passed to Results matched the frozen stage clock at 253.8887 seconds. The displayed result was **04:13.88, S**. |
| Practice | A separate Titan start reached Results at 93.3947 seconds. |
| Input and effects | Exercised 676 buffered combo input pairs, the nine-hit threshold and 15-frame parry. Compared 612 trail samples against the motion data. |

The first Holoska Act 4 attempt stopped on the Act 3 row after a missed menu input. The stage matched that selection. After the test controller checked the highlighted row before confirming, Act 4 opened and returned correctly.

The world map run cleared the first two boost sections in sequence, including their three-button prompts. It reached the broken ramps in the third section. Damage and timeout retries worked. The scripted controller did not complete the third section from its normal start within the time limit.

Two additional Windows runs isolated the transition into the shield. A disposable copy started Sonic just before the middle launch pad in section three. Only the starting position in `Stage.stg.xml` changed. The normal countdown, controller prompts and course transition remained active. Both runs accepted R1 → Circle → Cross, played the launch and entered the Super Sonic scene. The game loaded both solo voice banks and hid the partner model. The second run also confirmed live flight with the timer and both health bars. The shield-to-Results run in the table started at the shield checkpoint. A continuous run from the map through Results remains unverified.

## Cinematic and audio

The event uses 255 motion samples at 30 Hz and two camera shots from `M8_11_1`. The rebuilt trail uses the original effect textures. Seven cues from `ev_m8_11_1.csb` start on event frames 0, 1, 27, 29, 33, 134 and 137. The ambience and flight loops use crossfades.

The mixed Windows output was captured at 48 kHz stereo before master volume. Both channels matched the packaged sequence by cross-correlation. The loudest sample stayed below full scale. The encoded preview placed the audio within 8 ms of the visual start. Rebuilding the two event packs from the [release inputs](Build.md#rebuild-the-ending) reproduced both shipped hashes.

## Original release package checks

- The [arm64 iOS build](https://github.com/Ulises-Estrad/sonic-unleashed-recompiled-ios/actions/runs/49472301981) compiled on macOS. The full unsigned IPA passed the app metadata, executable permission and bundled data checks. The 1,573 shared files matched the Windows data manifest. Signing, installation, frame rate, audio and controller behavior still need a physical iPhone check.
- 7-Zip tested the Windows archive. A fresh extraction started with the included starter profile. Local playtest saves and settings were excluded.
- The download helper reconstructed both full files from their six parts. Each result matched the original SHA-256. All 11 automated tests passed, including rejection of a damaged part and protection of a previously downloaded file.

| Complete file | SHA-256 |
| --- | --- |
| `Arcade-iOS-1.0.19-Titan.ipa` | `205fb1105eaca9263a103c781fe421972521930f5e128eb58474e183cd8c9ef7` |
| `Arcade-Windows-1.0.19-Titan.7z` | `f968d177e1ad886e9c58c1d66f39492cbd0d1986fbfe0eb31c92b8a774b00e40` |

[Installation and controls](../README.md) · [Build guide](Build.md)
