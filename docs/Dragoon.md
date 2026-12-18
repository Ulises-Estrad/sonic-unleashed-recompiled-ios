# Egg Dragoon

With the stage pack present, choose **Continue → Eggmanland → Egg Dragoon**, immediately above Dark Gaia. Without the pack the selector keeps its original list. The new route uses the Super Sonic game document, pause, retry, timer and Results. Only the in-memory copy of the Eggmanland boss sequence and its stage gate change. The route returns to the world map without an autosave step or a story clear flag.

## Fight

| Action | PlayStation | Xbox |
| --- | --- | --- |
| Fly along the view or strafe | Left stick | Left stick |
| Rotate and pitch the camera | Right stick | Right stick |
| Face Eggman again | R3 | Click right stick |
| Boost | Square or R2 | X or RT |
| Parry | L1 + R1 together | LB + RB together |
| Strike | Cross, Cross, Circle | A, A, B |
| Finish | Triangle | Y |

The fight begins about 16 world units above the lava. The player can fly between 12 and 24 units above it. The camera faces Eggman until you turn the right stick. Release the stick to keep that heading. Aim up or down and fly forward to climb or dive. Boosting with a neutral left stick carries Sonic along the view. Click the right stick to resume automatic tracking. The scripted counterattack also restores automatic framing.

**Bank through the barrage and save a fresh boost for the ice shot.** The Vulcan fires 48 rounds in the first four-second volley and 60 in each later volley. Some cut ahead of Sonic, some cross his path, and others curve behind him to catch a reversal. At range, the second and fifth shots in each six-round cycle swing much farther out before turning back toward Sonic. The cannon keeps the shorter spread at close range and while Sonic is guarding.

Carry your boost across the arena and bank onto a new heading. The cannon tightens its spread if Sonic stays over one patch of lava, even when he loops vertically or varies his turning speed. It also leads a long straight boost or a constant strafe around Eggman. Repeated reversals on the same line can run into a returning shot.

Two of the six shots track bends in all three dimensions using the same velocity smoothing as the Phoenix feathers. They follow a predictable turn longer. Changing course while crossing the arena widens the spread and makes them commit earlier. After a shot commits, a late turn can leave its path. The first hit costs 2 HP and forces a crossed-arm block. Each guarded hit costs 1 HP. Boost to break out of the guard.

The freezing shot tracks a held boost all the way to the arena boundary. Release boost and press it again in the last six ticks of the wind-up or while the shot is in flight. The shot then commits to your position at that instant. A hit freezes Sonic until the crystals shatter for 12 damage. Every clean dodge leads into the drill swipe, even if a bullet hit earlier in the volley.

Press both shoulders together in the last quarter second of the swipe as the electrified drill sweeps toward Sonic. Watch the drill itself for the timing. Holding both shoulders through the wind-up does not count. A missed parry costs 24 HP. The drill swings through Sonic, leaving an electric trail. The arm completes its return as Eggman retreats to fire again.

A successful parry opens a fixed ten-second window to start Triangle. The clock runs from the parry and hits do not extend it. If you wait too long, the armor closes, progress on that round resets, and Dragoon powers up with the full entrance motion before firing again. The parry opens the armor without reducing Eggman’s health. Sonic can only damage him while the machine is malfunctioning. Attacks outside that window cannot reduce the gauge or bank a combo. Complete three XXO combos during that opening. Both punches and both kick arcs damage Eggman at contact. The first kick arc grants one charge. A wrong input breaks the chain but keeps damage from earlier hits until Dragoon recovers. The gold flare on Sonic signals that Triangle is ready. There are no charge markers above Eggman. Press Triangle for 64 punches in 3.3 seconds. Sonic vanishes as he darts across the armor. Only one punch afterimage appears at a time. The strikes alternate left and right, and the Dragoon recoils a little farther with each hit. Sonic returns on the right-hand jab that launches the machine. If Dragoon recovers before the barrage, you must earn a fresh opening.

Egg Dragoon starts with 9,600 HP. On a clean round each of the twelve XXO contacts costs 144 HP. The 64 Triangle punches each take 23 HP, including the jab that launches him. Starting Triangle before the second arc of the final kick connects distributes the unspent damage across the barrage. Repeated broken strings deal less damage as the armor weakens so the last jab still completes the round.

Each completed round takes one third of Eggman’s health. After each of the first two knockbacks, Dragoon repeats the entrance motion. The jets flare as the arms snap apart. The machine turns and settles into its normal hover before winding up again. The drill and the camera swing from the opposite side in round two and switch back for round three. The third barrage launches Dragoon across the cavern, where it explodes.

## Time ranks

The clock starts when the entrance releases control. It stops on the last punch of round three. Boosting, missed attacks, combos, Triangle and both recoveries count toward the time. Pausing stops the simulation. A retry resets the clock. The explosion and Results animation add no time.

| Rank | Latest finish | Minimum points |
| --- | --- | --- |
| S | 1:30.00 | 100,000 |
| A | 1:45.00 | 90,000 |
| B | 2:05.00 | 80,000 |
| C | 2:30.00 | 70,000 |
| D | 3:00.00 | 60,000 |
| E | Later | 0 |

The cutoffs are inclusive to the simulation tick. The score interpolates between cutoffs. Results shows the time, its point total and the rank. The Dragoon route hides the four unused row groups, including their backgrounds and highlights. Only Dragoon changes the conversion. Dark Gaia retains its stage clock and scoring rules.

## Native scene and animation

* `dragoon_label.h` copies the shared letters directly from Super Sonic’s HUD texture. G, D and A use pieces of the same source strokes and coverage pixels. Both gauges use the original 720p rim artwork. Sonic’s bar sits lower to clear the flight pose.
* `dragoon_materials.inl` binds the supplied diffuse, specular, normal, gloss and reflection textures. The two halves of the reflection atlas encode opposite directions. Its alpha controls the strength of bright highlights. The body uses the Werehog boss's `Direct01.light` direction, diffuse, specular and six ambient light field samples. The warm red ports, green core, blue motors, purple fins and amber drill remain separate. The cavern uses the overhead stone, night sky and clouds from the Egg Dragoon descent. A shared distant haze softens the edge of the arena. The orange light is strongest near the shoreline and vents.
* `dragoon_lava.inl` reuses the nine Perfect Dark Gaia magma sections from the current frame. It retains the original Lava shader pair, material, GI textures, sampling and animation. It transforms the view into the source stage's units and matches the near depth used for depth of field. A missing or incomplete guest pass falls back to the local descent material. The lava uses the native game renderer throughout. The camera framing and the shadows cast by the new scenery differ between stages.
* `dragoon_shadows.inl` projects the cave ceiling and islands into two depth layers at load. The shader tests caster depth on stone, the machine and the fallback player. Super Sonic keeps the guest's own shading. The additional formations cast onto the native mantle through a receiver mesh built once at load. The moving cast shadows use both animated meshes, combine overlapping parts before filtering, and stay fixed in world space when the camera turns. If the projected player shadow is outside the camera and Sonic is clear of ice, only the native player skin runs.
* Static terrain and rigid effect meshes stay in two GPU buffers across frames. The 83 fixed stone instances share material batches. The other 36 are the suspended islands from the Egg Dragoon stage. The impact camera uses the same projection offset and D21 impulse history as Perfect Dark Gaia. Bullet hits, ice contact, shattering, swipe, parry, flurry and launch use separate impulse strengths. The HUD, aim direction and wide fatal camera stay fixed.
* `dragoon_arena.inl` adds 40 outer rock formations, 14 low outcrops and 22 vents. The tallest central rock reaches −4.3, leaving 6.3 units of clearance below the flight floor at +2. No player collision wall is needed. Eight pools under the flight area use lower spray, steam and a maximum column height of 5.4 units. The vents use the magma crown, particles and steam at fixed world positions across the entrance, free flight and the wide fall. Each placement checks the projected triangles of the final cliffs and leaves room for the surface glow, moving crown, droplets, steam and an outer column up to 38 units tall. Adjacent vents reserve separate footprints.
* `dragoon_atmosphere.inl` uses the original suspended `rockA`, `rockB` and `RockPieceB` models. The islands keep the same vertical drift through all three rounds and the final throw. Their terrain shadows use the resting positions. The smaller fire rocks use the 126 drift paths, mesh, rotation and shader from Perfect Dark Gaia. They remain full size until contact.
* `dragoon_contacts.inl` sweeps the animated hull, shoulders, gun and drill against the moving meteors and the triangles of the suspended islands. Each struck meteor bursts once and stays gone until the next attempt. The machine continues flying through the fragments. The first island impact stops the flight, with the full explosion on the final round. The camera finishes its pullback even after an early impact and the rank time still ends on the last punch.
* The far and near embers use the four frames of `eff_com_meltblock_pt04_00` in two world-space batches. The wall lightning uses the four cells of `eff_com_thunder_03` and the original half-second lifetime. It fades out for the final explosion. The two `boss_dg1_map_prominence` groups supply the paired columns, spirals, arcing lava, crown and falling droplets. Their scale and timing fit the new shoreline.

* `dragoon_route.h` maps the original Eggmanland boss entry to `SR_EnterDarkGaia2nd`. During this route the game’s `bgm_boss_last2` request opens the original Egg Dragoon theme in `SoloGaia/Dragoon`. The bank uses the cue name `boss_last2` with the original `bgm_boss_night_egg` intro and loop data. Returning to Dark Gaia restores its own bank.
* The opening plays the three-second `egb_start` motion on Dragoon in the live lava arena. The camera swings around the machine and moves behind Super Sonic before the first attack. The stage draws the original silver Egg Dragoon lettering, glints and streaks using the `name_so` scene and `04_Anim` motion from `ui_boss_name.yncp`.
* `dragoon_stage.inl` submits the world to the main scene colour and depth attachments before resolve. The pass matches format, sample count and depth direction, including reversed Z. It rejects the small effects view. The guest runs the same HDR, glare, colour, depth of field and Results pipeline as Perfect Dark Gaia. The gauges and fades use the HUD path.
* Super Sonic shares Perfect Dark Gaia's native shield emitter, boost, attack motion and Gold R03 shader. The base particles enter the HDR scene. After resolve, `titan_player_effects.inl` restores the posed player depth for attack blur and the gold flames behind his torso. Completing the third XXO during malfunction starts Titan's charge ramp. Spending the charge with Triangle or losing the opening clears the flame.
* The smaller moving gold dots come from `dot_common1`, the second particle on `sp_sonic_forceaura02` in the supplied Super Sonic archive. Its native lifetime is 0.35 seconds. The stage recognizes the local gold RGB while allowing the original alpha animation and batch size to vary. The large-particle filter still removes unrelated stage effects. The native emitter follows the posed torso in the HDR scene, disappears inside the ice or when Sonic vanishes during Triangle, and returns when Sonic reappears.
* When the host culls the player for a single frame, the stage reuses the last complete set of local aura quads, with the current camera and torso transform. It keeps the vertex data in a fixed buffer for one render interval. The fallback stays off while Sonic is frozen, absent, falling or fully obscured by white.
* The scene prepares effect depth and both alternating punch meshes on load. During the final six wholly white ticks, the game can skip invisible world rendering. The final white frame gives the director extra time to initialize Results.
* At the 60 FPS cap on Windows, the Egg Dragoon route waits once after GPU submission and just before the swap. The first intro frame starts a fresh timing period. Small overruns can use up to 4 ms from the next frame. An overrun of 16 ms or more starts a new period. Only the last white frame can start the next update up to 3 ms early. Results keeps the first arena pass per target and skips the first 350 ms of scenery under the opaque white hold. Other stages, frame caps and platforms retain their existing wait placement.
* Dragoon keeps a 60 Hz simulation clock. Near the target refresh, `StepWindow` tolerates 5.83 ms of timing jitter on either side of a tick boundary. Each update consumes a full tick and carries its remaining time forward. At 30 Hz or 120 Hz the game uses the ordinary fixed step, as it does for every other stage.
* `dragoon_player.inl` calls Dark Gaia's `posePlayer`, flight blends, strike projections, boost, afterimage and impact routines. Both stages use the same `Studio.bin` palette. The stage takes all 12 Super Sonic material draws together from the running game, including the skin at the original flyover anchor. It sets the joint palette, projection, view, and eye position for the new camera, draws the player, and restores the original shader state. If a complete set is unavailable, the original `SuperSonicRoot.model` on the 111-joint rig supplies a fallback for that frame. It also supplies the frost, impact projections and moving shadow.
* `titan_flight.h` shares Perfect Dark Gaia’s radial stick dead zones, turn rates and flight speeds. The same native input bridge applies horizontal and vertical camera inversion. The aim can rotate through a full circle. The flight poses still face the machine as Sonic strafes.
* On defeat, the fatal hit invokes Dark Gaia’s `Battle::push` and `Battle::advance`, including the original `ssonic_dead` animation, damage sounds and retry clock. A fatal Vulcan round keeps its single ring and chime. Other lethal hits retain Titan’s full scatter. The selected wide camera (11) frames the machine, the hit and the projected landing together. The framing leaves extra room above the cockpit for the full swing and keeps the landing above Sonic’s gauge. A separate copy of the active attack preserves projectiles, continues aiming the arm as Sonic falls and emits the remaining rounds on the same clock. Shots reaching the lava burst on its surface. Ice and drill recoveries finish their animation without another damage check. The fall scales to the lava mesh under the player. The magma splash uses the visible half of the original crown texture. The camera stays still until the fade to black. The encounter restarts at full health under the fade.
* The XXO timeline is 90 ticks at 60 Hz. Punches land on frames 6 and 20, and kick arcs land on 49 and 61. Both parries run for 24 frames. The attack link and parry windows are separate from the pose cursors.
* `dragoon_storm.inl` samples the actual zigzag path between both flanks, the upper hull and the underside. The camera tracks the center of the attack. Both the live player and his usual aura are hidden from tick 14 through 197. The 63 brief exposures use the D21 contact poses on frames 6 and 20. Each is attached by its leading wrist to the current impact point. The regular live player pose supplies the last right punch, for 32 strikes with each hand. Contact spacing drops from seven ticks to two. The mixer groups the impact sounds to let the vocal efforts play through. The regular right-hand contact at tick 198 starts the launch immediately. Each nonfatal recovery takes 254 ticks. Steering returns after the 12-tick punch follow-through while Dragoon is still recovering. The machine brakes for 42 ticks, plays the complete 180-tick `egb_start` motion from its new position, then resumes `wait_l` for 32 ticks. The jet flare coincides with frame 48 of the original clip. Only the opening uses the title and entrance camera. The final launch lasts up to 104 ticks. The drill keeps its mounted position from `destroy_s` during the roll in `destroy_shot`. With a clear path the machine disappears into a fireball about 230 units from Sonic.
* `dragoon_scene.inl` uses the original 121-joint machine, 23 motion clips, Eggman's seated pose, lava mantle, sky, clouds, cliff instances and effect models including the cockpit field. The inner rocks leave room for free flight. The original `evqt_egb` tracks and event definitions supplied camera and voice references.
* `dragoon_swipe.inl` samples the drill mount and tip at 60 Hz. The two swing clips both make contact on source frame 38 on a 0–68 timeline. On a hit the last 30 source frames continue into recovery, including during a fatal fall. A parry deflects the arm into the malfunction pose. Electricity lingers in the space the drill crossed.
* `dragoon_volley.inl` uses the original Vulcan bullet, charge, smoke, muzzle and impact assets. Each shot starts on the firing tick at one of `GunGuideA` through `GunGuideF`. The ice attack uses `GunGuideCenter`. The beam follows the sampled flight path, so later tracking cannot retroactively hit a player who dodged.
* `dragoon_particles.py` extracts 76 cannon records from eight Dragoon Sparkle groups and 16 environment records from four Perfect Dark Gaia groups. `dragoon_particles.inl` reads their counts, lifetimes, sizes, offsets, colours and materials. The native effects adapt emission and fading to the aerial fight. The muzzle uses 17 flashes, the projectile uses both original Vulcan strips and the ice projectile uses both concentric spheres. Sparks, fire and smoke can persist across consecutive hits.
* `dragoon_thrusters.inl` attaches the energy wings and exhaust to all six rear burners, vents both sides after each cylinder, and drives the cockpit field, drill electricity and malfunction sparks from the live pose. The shader animates the two jet materials at the scroll rates in the original UV tracks. The hover retains the vertical and fore/aft travel from `wait_l`. The gun wind-up uses `balkan_s`. The torso turn in `bazooka_s` leads into the open `bazooka_s_pose`.
* The ice shatter and a connected drill swipe use Titan’s spinning 13-ring scatter and original ring-loss sound at the moment HP drops. Each Vulcan hit releases one ring from the impact point, including guarded and fatal hits. The ring follows the same outward arc on a 21-tick clock. A 125 ms excerpt of the original sound can play once every 24 ticks (400 ms). It fades out before the next chime. Dodges, parries and rounds reaching the lava release no rings. The effect leaves HP costs and time-only scoring unchanged.
* The crossed-arm guard uses the original shoulders, elbows, wrists and D21 glove poses. Sonic turns his shoulders to expose the crossed gloves from the flight camera. A parry triggers the machine's damage and tired animations, interrupted thrusters and electrical arcs.
* `dragoon_freeze.inl` fits the original `boss_col_ice_break01.model` and its snow texture around the coated player mesh. The `evil_damage_ice00` and `evil_damage_ice01` particle groups both reference this mesh. Smaller instances form the fragments, with cold dust from the same player archive. The veins brighten before the crystals break at tick 70 and tumble away over 26 ticks. The eye boards stay clear. Shattering starts all 46 frames of the Dark Gaia damage clip. On a miss the shot bursts and the drill starts immediately.

A one-second fade to white begins 48 ticks into the explosion, while the fireball is still expanding. After six full white ticks the stage signals victory. The screen stays white until the boss director starts the game’s normal rank sequence. The Results transition holds white for another 0.42 seconds and reveals the rank screen over 0.83 seconds.

## Dialogue

[The cue sheet](Dragoon-voices.tsv) lists both language durations for 25 original event voices, four Werehog boss lines and nine further Eggman recordings. Attack callouts come from the supplied `vs_boss_eggman_robo` banks.

| Moment | Game cue | English performance |
| --- | --- | --- |
| Opening fly-in | V_EGG_038 | “Checkmate, Sonic! Hope you’ve said your goodbyes!” |
| Vulcan wind-up | V_EGG_012, V_EGG_027 | “How about this?!” followed by “Fire!” |
| Ice charge | V_EGG_021 | “Give it up!” |
| Drill rush after a clean dodge | V_EGG_029 | “Not good enough, Sonic!” |
| First malfunction | V_EGG_052 | “N-no! The controls won’t respond!” |
| Second XXO, when dialogue permits | V_EGG_022 | “Ouch!” |
| First Triangle | V_EGG_014, V_EGG_022 | Short damage grunt, then “Ouch!” |
| First knockback | V_EGG_044 | “Now look what you’ve done!” |
| After the first recovery | V_WHG_084 | “Jeez, Eggman! Simmer down!” |
| Second malfunction | V_EGG_046 | “Hey! W-wait! Stop! No! This is a delicate machine!” |
| Second Triangle | V_EGG_015 | Injury cry, with V_EGG_022 for shorter openings |
| Second knockback | V_EGG_041 | “You were lucky, Sonic! But luck can’t last forever!” |
| Third malfunction | V_EGG_042 | “Stubborn little pincushion! Give up and die already!” |
| Final launch | V_EGG_051 | Falling scream |

When the swipe lands, Eggman finishes the line even if Sonic falls. A parry interrupts the voice at contact and starts that round’s malfunction line on the same tick. The first round’s last XXO and the third round’s last XXO and Triangle trigger no new Eggman vocals. Each knockback line starts on the final jab. The only spoken Sonic reply plays once after Eggman’s first recovery. It takes priority over the next wind-up call. The Japanese track can skip a call if the previous line is longer. Sonic’s punch, kick, damage and sustained efforts use the Dark Gaia bank. The explosion and Results transition have no victory line.

During the stream, the mixer uses the first 40 ticks of the original shot, fading through the last 20 ticks. The final shot uses the complete 3.8-second recording. This keeps space for subsequent ice and speech cues on the 48-channel bus.

## Local asset build

Start with an extracted copy of the original `GameData/game` containing `BossCommon.ar.00`, `BossFinalDarkGaia.ar.00` and `.01`, the Dragoon and Super Sonic archives, `EvilSonic.ar.00`, packed stage, EvilSonic voice archives and original Sound banks. The smaller Titan distribution alone lacks these sources. Preparation uses the engine's X decompressor and Havok Toolset with its `modules` directory and `hk_to_gltf` converter. Python dependencies are NumPy, SciPy, Pillow and imageio-ffmpeg.

Use fresh working and output directories. This example checks the resulting three files alongside a separate, clean Titan data tree.

```text
python tools/prepare_dragoon.py path/to/GameData/game work/DragoonSource --x-decompress path/to/x_decompress.exe --havok-toolset path/to/havok_toolset.exe
python tools/build_dragoon.py work/DragoonSource work/DragoonStage
python tools/package_titan.py path/to/clean/Titan/GameData --dragoon-pack work/DragoonStage
```

The revised scene requires pack version 110. Only the three entries in `arcade/dragoon.sha256` belong under `SoloGaia/Dragoon` in a staged build. The generated voice sheet stays outside the game. The usual `--compiled-ipa` and `--output` options can package a freshly compiled build containing the stage code. The original Titan executable does not include this route.

## Verification

The combat test checks the intro lockout, fade timing, right-stick dead zone, full rotation, pitch limits, camera-relative movement and return to tracking. It also covers all four dodge combinations in each round, repeat attempts after each failure, the first-hit block, boosting out of guard and getting caught again, damage per bullet, lethal hits through the guard, recoil at the edge, six barrel sockets, beam tracking, both swipe directions through recovery, all parry timings, armor before the malfunction, inactivity recovery, the exact timeout boundary, hit-based extensions, buffered XXO and interrupted attacks. It checks all 64 punch contacts against D21, increasing cadence, both knockbacks, the remaining health after each round, final launch range and early impact timing, the third-round victory and defeat. The route test checks stage selection, music isolation and the world map return.

The 1920 × 1080 Windows reference run uses the native Direct3D 12 game with 4× MSAA. The validation build drives the controls with a script, saves the resolved presentation frames and records the stereo game mixer. The video includes the original name card artwork, all three rounds and the game's own time-only Results screen. It uses the same lighting as gameplay. The delivery patch excludes the script, capture hooks and test build.

The same isolated game was run in Perfect Dark Gaia's Titan battle and the original Werehog Egg Dragoon encounter to compare the actual body shaders, material parameters and colour response. The aerial arena and boss material implementation are adaptations for free flight. The Windows capture does not establish iOS frame times or Metal rendering quality.
