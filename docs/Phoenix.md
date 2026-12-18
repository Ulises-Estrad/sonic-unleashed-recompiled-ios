# Dark Gaia Phoenix

This is a native Arcade encounter for the Chun-Nan stage list. The working branch is based on `e5728b7`. Egg Dragoon lives in a separate checkout.

## Run a development build

Use the Windows or iOS build instructions in [Build.md](Build.md). Assemble from this checkout before compiling. A prebuilt Titan executable will ignore the new content.

For Windows, put the reviewed `Phoenix.bin` alongside `Titan.bin`, `Studio.bin`, `Audio.bin` and `Finale.bin` in the development game's `SoloGaia` directory. The local copy is under `Play/SoloGaia`. Keep the clean source data for packaging separate. For iPhone packaging, use the newly compiled code-only IPA.

```sh
python tools/package_titan.py clean-windows --phoenix Play/SoloGaia/Phoenix.bin
python tools/package_titan.py clean-windows --phoenix Play/SoloGaia/Phoenix.bin --compiled-ipa code-only.ipa --output Phoenix.ipa
```

Install the new PHX8 pack even if you already have a PHX8 file. The current pack excludes the six Werehog jars and retains the original emission masks for the paper lanterns, temple doors and windows, as well as the pond and lotuses. Verify the new checksum in `arcade/phoenix.sha256`. It includes both original projectile models, the grounded spin recovery, the explosion cells and the animated boss name. PHX7 and earlier packs lack the new assets. The optional pack has its own entry in `arcade/phoenix.sha256`. The base Arcade manifest stays unchanged. The selector omits Phoenix when its data or launch sequence is unavailable.

## Fight

Choose **Chun-Nan → Dark Gaia Phoenix**. The opening plays the full boss introduction and name animation, then moves behind Super Sonic. The native timer and both health bars appear together as control begins. Each round opens with the camera following the Phoenix. The Phoenix is invulnerable during ignition, orbit and dives.

- **Right stick** rotates and tilts the view using Perfect Dark Gaia’s stick response and the game’s camera inversion settings. Releasing the stick keeps that direction even when the Phoenix flies past. Looking around alone leaves Sonic in place.
- **Left stick** flies and strafes. In manual view, aim up or down and push forward to climb or descend. Boost with **Square or R2**. Boost alone flies along the view.
- **R3** eases the camera back onto the Phoenix. Automatic tracking adjusts Sonic’s altitude to follow the fight. The intro and Triangle sequence use their own framing.

Each round takes one third of the boss gauge. Flying into the burning body, head or wing roots during orbit or banking costs 12 health and scatters rings. The normal damage cooldown prevents repeated hits while the models overlap. Dives use their own parry and hit timing. The encounter runs at 60 simulation ticks per second. The Phoenix flies higher and moves faster in each round.

| Round | Volleys | Feathers per volley | Total | Time between wingbeats | Direct dive |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 4 | 6 | 24 | 1.8 s | 1.1 s |
| 2 | 5 | 8 | 40 | 1.5 s | 1.0 s |
| 3 | 6 | 10 | 60 | 1.2 s | 0.9 s |

Flat feathers bank across Sonic’s projected path. The longer corkscrews spin, turn more sharply and leave a longer fire trail. Each pair launches from opposite wings during a continuous downstroke. Vary your direction and altitude as you move across the arena. A feather commits to its last approach, so a late turn can evade it. Contact with Sonic or solid scenery triggers an explosion. A missed feather explodes at the end of its own timer. Nearby explosions can hurt Sonic, with a short period of invulnerability after damage.

Press **L1 + R1** together before each of the three dive contacts. The Phoenix keeps flying as it banks into the attack. The guard window remains 15 ticks in every round. The impact flash and parry sound play only when the counter connects. A successful parry holds the current animation for three ticks. The dive tracks Sonic through contact, including while boosting or changing altitude. All three parries must succeed in the same set for the Phoenix to burn out. Each miss costs 22 health. Finish the set, then retry all three dives without repeating the feather barrage. If Sonic loses his remaining health, the gameplay camera follows him down without a cut or zoom as the Dark Gaia tumble turns into a face-down landing. His arms and boots settle after his chest, and the retry fade starts while he is still on the ground. A new attempt restores the three towers.

The Phoenix flies through Sonic on the first two passes. It continues 108 metres past contact and climbs into a 22-metre-radius half-loop. It rolls upright on the way back. The path can cross the courtyard boundary. Boosting after the Phoenix lengthens its outbound path. Sonic's flight boundary stays in place. The third counter only breaks the flame shield if all three parries connected in the same set. The Phoenix recoils a short distance, spreads its wings and loses its flames as it sinks into the tired hover. It stays over that spot for the combos and slam. Very low counters lift the bird enough to clear the paving. Sonic backs into striking range, turning inward when the wall is close.

Start **Cross, Cross, Circle** as soon as the flames go out. A fresh Cross press in the final 0.1 seconds of recoil also counts. Complete the combo three times at close range and start **Triangle** within 10 seconds of burnout. No charge markers or parry prompts appear. If the window closes, the Phoenix spins back up in the same round. Previously inflicted damage is retained. Parry three fresh dives and complete three fresh combos to earn another Triangle. A Triangle started in time always finishes.

Each Cross punch takes 3% of the round’s health on contact. Circle hits twice for 4% each. A full combo takes 14%. If you break off early, landed hits still count toward damage. Only a completed combo earns a charge.

Ordinary hits cannot kill the Phoenix. Each of the six Triangle passes takes one twelfth of the health remaining in that round when Triangle started. The slam takes the remaining half, six times the damage of one pass. Only the third slam can finish the fight. Perfect Dark Gaia and Phoenix share the same 13 spinning rings. They scatter from Sonic when he loses health, including on a fatal hit. The ring-loss sound plays once per hit. Parries and recovery waves are silent on the ring channel.

The Phoenix folds onto the paving directly below it, spreads its wings and drops its head. After each of the first two slams the Phoenix spins back up. Every recovery pushes Sonic about four metres away without hurting him. The first recovery breaks the three nearby pagodas, including when that recovery follows a timeout. The footings and distant pagodas remain. The Phoenix closes its eyes after each impact and reopens them as it rises. On the final slam it stays grounded with its eyes closed through Results. Sonic releases the punch and banks back into a hover. The white fade holds until the director starts Results. Sonic keeps the original fly-in and flip. The camera moves around a fixed mark above the courtyard. It follows the flip and then settles on his three-quarter pose with the forward glove raised beside his face.

The health bars share the Super Sonic sprite's 16-pixel height, baseline and sampling. The Phoenix label uses the original R, P, O, E, N and I cells and builds D, A, K, G, H and X on the same grid from those strokes and the C. The intro retains its animated boss title.

Only the clear time determines rank. The final slam freezes the stage time used for Results. Its impact plays at full volume, then the fight audio fades with the white screen. The native Results mix fades in over 150 milliseconds. The game keeps its time-to-points conversion. Phoenix assigns the grade directly from the frozen time. Perfect Dark Gaia retains its existing grade thresholds. Rings, shield health, combos and damage have no separate weight. The Phoenix time row uses the game's number atlas and narrow colon cell for minutes, seconds and hundredths. The text stays inside the panel before the game applies display scaling.

| Grade | Clear time |
| --- | --- |
| S | Through 1:30.00 |
| A | 1:30.01 to 1:45.00 |
| B | 1:45.01 to 2:05.00 |
| C | 2:05.01 to 2:30.00 |
| D | 2:30.01 to 3:00.00 |
| E | 3:00.01 and later |

The test replay stopped at 1:26.26. The S cutoff gives that route just under four seconds of headroom. A allows slower combos and a missed dive sequence. Later grades give additional time for a recovery or repeated attempts. These are tuning choices for this encounter.

## Integration

- The builder reads the extra water slot in the original terrain. The pond uses two animated normal maps, the original environment reflection, and highlights from the sky and the Phoenix. The waterfall and mist follow their source UV tracks. All 26 plants in the Design layer use the lotus cutout. They sink beneath a grounded wing and drift back up as the Phoenix rises. The builder omits all six breakable pots before packing the scenery. They leave no geometry in either the collision mesh or the shadow passes.
- The 428 terrain placements reference all 257 terrain model files. The pack keeps 414 placements. The 14 excluded instances belong to the three former Werehog platforms. The temple door, six torch sources and three destructible towers use the original stage coordinates. The torch flames use the original 4 × 4 and 2 × 2 animation sheets. Each fixture blends two successive cells, keeping the lower edge fixed as the camera moves. Their light remains baked into the terrain vertices. The torches and pond keep animating on Results.

- The original stage marks three objects as `chn_obj_soc_tower`. The pack builder uses the positions and rotations in `Set.set.xml` and all 15 rigid pieces named in `chnboss_obj_tower_brk.phy.hkx`. The native scene gives the sections outward momentum, gravity and independent rotation. The breakable objects come out of the projectile collision index after the first recovery. The tower sound and debris use the original Phoenix bank and particle cells.
- The Phoenix defeat camera follows the player to the paving. The game checks the height of the terrain under the landing area, including the steps and low foliage. It skins a set of position and weight samples from `SuperSonicRoot.model` against the current palette to keep the lowest part of Sonic clear of the floor. The player still uses the original draw packets. The regular Dark Gaia death sequence is unchanged.

- The game loads the original Super Sonic document so it retains the player shaders, input, clock, pause, retry and results. The new controller takes over at the shield director. The existing Dark Gaia route remains available.
- The renderer submits Chun-Nan terrain and the skinned boss to the active scene color and depth attachments before the game's resolve. It uses the night sky, terrain instances, baked lighting, tower placements, torch positions, boss materials and effects from the original stage. The scene profile comes from the original Phoenix archive. The added HLSL reconstructs material shading from the texture maps.
- The renderer transfers the static terrain into device-local vertex and index buffers once. The first pose waits for the upload frame to retire on the existing frame fence. Each terrain batch has conservative bounds for camera, directional and flame visibility. A strip outside the camera frustum can still cast into either light. The shadow tiles remain 1536 × 1536 each. The pond and plant bounds allow for the original moving vegetation.
- The world draw uses the full scene target and follows the host depth convention. The guest resolves the rendered world and applies the Chun-Nan scene profile. The Phoenix uses the same glare mesh, down, violet feather rims and animated emission in every phase. The fire cells and the moving firelight fade on the last parry. The head, eye socket, iris and lens remain on the combat model.
- Static local lighting is stored on the terrain vertices when the scene loads. The shader samples the original GIA textures and directional visibility and adds the moving Phoenix and Super Sonic lights. Sonic lights nearby paving and water more strongly at full charge. The raised central ring also catches both moving reflections.
- One shadow atlas holds a directional view for the moon and a downward view from the Phoenix. Both views reuse the posed terrain fragments and Sonic's animated silhouette mesh. The Phoenix casts into the moon view. Excluding it from its own local light keeps the fire sockets from being occluded inside the body. Contact shadows remain at the ground and pond edges.
- The stage pack omits the three Werehog platforms, including the second tier, luminous trim and climbing vines. The original stone floor and round central medallion stay in place. The packer restores the stone lighting under each stand from adjacent uncovered tiles in the same lighting atlas. The slam, wing shadows and shockwave follow the local floor height throughout the courtyard.
- `tools/phoenix_card.py` samples the 180 frames of `ui_boss_name.yncp` from `BossCommon`. The `name_ev` scene's `01_Anim` motion uses `mat_boss_en_001.dds` and `mat_result_comon_001.dds`. The native pass draws the original casts with their UVs, colour keys and blend modes. The `start_game` pose uses all 111 source keys at 30 Hz with a small lift at the deepest part of the bow.
- The opening call begins at tick 98. The attack of the cry meets key 52 of the start_game clip. The sound uses the existing Phoenix start and attack recordings. Four colourless pressure fronts expand from the animated beak toward the camera. They share one scene resolve per active frame and use the original pressure cell for detail. The name card draws afterward. The view settles before the launch. This effect has no collision, damage, tower or input event.
- The red-orange recovery wave and dust use the flame colour for both a completed round and an expired attack window. The recovery timing, tower impacts, knockback, and gold Triangle slam are independent of the opening pressure fronts.
- With the Windows 60 FPS cap and VSync off, the Phoenix stage spends the usual wait just before presenting the frame, after submitting graphics work. Other settings retain the existing wait location. The simulation rounds to the nearest 60 Hz tick so small variations around a tick boundary do not produce a doubled step followed by a repeated pose.
- The opening retreat accelerates on a downstroke. Flight, flap sounds and launches use one continuous 54-interval `fly_l_A` cycle. The release positions follow the original FxB1, FxC1 and FxD1 spans and the flex of Thumb2. The flight clip continues through each volley.
- The original `em_boss_chb` mesh supplies the flat feather. The `em_boss_chh` mesh supplies the corkscrew. Both use their own geometry and flame shells. Each projectile has its own lead, steering limit, speed, path history and fuse. The collision test follows the moving tip, including the corkscrew offset. Solid stage triangles are indexed once before the landscape vertex buffers are released. The original feather trail, bullet impact and sphere explosion materials supply the particles.
- The inter-round recovery plays `landing_storm` from the ground, then continues with `storm` as the flames return. The third slam bypasses both clips. On Results, the game reads the animated joint palettes from the native Super Sonic draw packets. They drive one actor in the same world, depth buffer and projection as the grounded Phoenix. The same pose supplies both shadows, the aura, drifting motes and a moving gold light on the paving and water. The original rank interface remains on its own UI pass.
- The moving bank blends `fly_l_A`, `glide_s` and the continuous glide loop. The five tail chains follow prior flight directions in the rolling body frame. The breast feathers stream back with airspeed and the outer flight feathers flex in sequence. These adjustments run on the original skeleton before skinning.
- The Phoenix keeps its wing axis through the vertical part of the turn. The camera follows the arc from the side and looks back along the return dive. The third successful parry blends the original `damage`, `tired_landing_s` and tired flight clips. The fire sprites, local light and emissive material share a single fade.
- Super Sonic uses the existing Titan player draw packets, pose sampler and Studio timeline. The native player pass draws the four `supersonic_forceaura01` cells from the Dark Gaia finale behind his torso. The second force-aura texture adds the drifting particles. It uses the shared Dark Gaia boost, parry pulse, projected strikes and attack afterimages. Transparent scenery now draws before the afterimages. Each pass of Triangle also runs the shared boost and impact effects. A full charge strengthens the light on nearby surfaces without spawning charge markers. The six Triangle passes leave fine gold arcs. On the plunge, the first Studio punch stays in contact with the skinned back as the Phoenix blends into its original knockout clip. The torso, wings and head hit in sequence. The camera follows the plunge through the shockwave.
- The weakened hover blends the original `fly_tired_l_A` wingbeat with `tired_l`. The body sinks as the wings rise and catches itself on the downstroke. The neck, feet and tail follow with a delay. `tired_damage` plays on the upper body so that hits preserve the movement of the lower body. The hover fades out before the plunge.
- Phoenix flame sockets and the feather emitters follow the animated wings. The separate Phoenix sound bank supplies calls and effects. Player voices follow the Super Sonic English and Japanese settings. Triangle alternates between the original call in rounds one and three and the exertion take in round two. The updated PHX8 pack includes both. Earlier PHX8 packs repeat the original call. Dragon Road Night uses the original intro and loop sections.

## Frame timing

On Windows the renderer requests the CPU-side Phoenix bank when the route is selected. The first update consumes that load before publishing the runtime. The render thread still owns the device upload and fence, and the scene and audio clocks start together after it retires.

At 60 FPS with VSync off, presentation uses a per-thread high-resolution timer followed by a short wait up to the frame deadline. Windows builds that cannot create the timer fall back to the existing limiter. This path leaves process priority and the system timer period unchanged.

The Phoenix route shares the shield stage's player and result director. In `tbridge.h`, the effect update at `82E8A838` identifies the shield arena's map and barrier effects by name. Only their particle creation calls at `82E92108` are skipped. The engine still advances each effect's lifetime and releases its resources. Super Sonic's force aura, gold particles and boost continue through the normal particle system.

The guest sound manager at `82E5B7C8` registers `bgm_sys_result` when it loads the boss-clear jingle. The Results request checks the current manager's package and cue sheet lists again, so an unloaded bank goes through the original loader. The director starts playback at its normal cue.

When profiling, include the first frame after the game changes to Results in the frame interval measurements. It can still be solid white while the sound manager is working. Check the same route with capture both enabled and disabled.

## Rebuilding the private data

Use the owner's extracted `BossPhoenix`, `#BossPhoenix`, `BossCommon`, `CmnActN_Terrain_China`, `tg-*` and `gia-*` directories. Under `game` include `#BossFinalDarkGaia`, `BossFinalDarkGaia`, `SuperSonic`, `CmnChina` and `CmnAct_China`. The terrain and light-map archives come from the original Phoenix stage PFD. Export the Phoenix HKX motions alongside their source files with HavokLib's `hk_to_gltf` and the original `em_boss_chn.skl.hkx` skeleton. Use metres, right-handed coordinates, Y up, positive Z forward, 30 Hz and no added bones.

```sh
python -m pip install numpy scipy Pillow imageio-ffmpeg
python tools/build_phoenix.py extracted SoloGaia Sound/bgm_stg_e_chn.csb Play/SoloGaia/Phoenix.bin
```

Run the two C++ tests in the iOS workflow and the Python suite. The optional private-data run of `phoenix_assets_test` accepts the game data root, extracted `game/#Application` directory, and a scratch directory for XML validation. Check the resulting pack digest against the reviewed manifest.

## Verification

The encounter tests cover all eight parry patterns in each of the three rounds, 1,458 unguarded tracking contacts and 320 paths through the final recovery arc. Other tests cover body contact, the 10-second deadline, the six Triangle contacts, the slam, tower breaks, rings, landing and retry. The asset tests check all five rank boundaries, the time digits, water, lotuses, omitted pot geometry, both flame animation grids and eyelid materials. The final-glide test verifies the Results mark and camera across 320 landing positions and approach angles.

A Windows Direct3D 12 game run at 1920 × 1080 with 4× MSAA went from the original introduction through three rounds and the white fade to the native time and rank display. A scripted controller drove the test. The release removes the controller script, audio tap and frame capture. Test on device before claiming iOS or Vulkan parity. Manual retry and switching back to the regular Dark Gaia route were not part of this recording.
