# Sonic Unleashed · Arcade

**[Download for iOS and Windows](https://github.com/Ulises-Estrad/sonic-unleashed-recompiled-ios/releases/tag/v1.0.19-titan.4)** · [Build guide](docs/Build.md) · [What was tested](docs/Verification.md) · [Original files](https://github.com/Ulises-Estrad/sonic-unleashed-recompiled-ios/releases/tag/recovery-v1.0.3)

Play up to 55 stages and boss encounters across nine countries using a controller. **Continue** opens the world map. Switch countries with L1 and R1, then move up or down to choose an act.

The combined build adds [Dark Gaia Phoenix](docs/Phoenix.md) in Chun-Nan and [Egg Dragoon](docs/Dragoon.md) before Dark Gaia in Eggmanland. Each entry appears when its own pack is present. The linked Titan releases retain their original 53 entries.

## Download

The [download helper](https://github.com/Ulises-Estrad/sonic-unleashed-recompiled-ios/releases/download/v1.0.19-titan.4/Get-Arcade.py) fetches **Titan.4 for iOS** or **Titan.3 for Windows**, checks each part and saves one complete file beside the script. It needs Python 3.9 or newer. In the folder where you saved the helper, run the command for your platform.

| Platform | Windows command | Open the result |
| --- | --- | --- |
| **iOS** · main build | `py -3 Get-Arcade.py ios` | Sign and install the full `.ipa` with iLoader. Connect a controller. |
| **Windows** · testing and development | `py -3 Get-Arcade.py windows` | Extract the `.7z` into a fresh folder with 7-Zip. Start `UnleashedRecomp.exe`. |

On macOS or Linux use `python3` in place of `py -3`. If you downloaded every part and its matching `.manifest.json` yourself, put them beside the helper and append `--offline`. For Windows you can also extract `.7z.001` directly with all six pieces together.

Keep your saves backed up. To update an iPhone install, use the same signing identity and bundle identifier. For Windows, keep the old folder until you have moved your save and verified it in the new one.

## Perfect Dark Gaia

Choose **Eggmanland → Dark Gaia** for all three boost sections, the seven shield heads and the free-flight fight. Windows also includes `Playtest.exe` for practice starts. The stage clock carries into Titan combat. Your final time determines the rank.

**Titan.4 for iOS** addresses a Metal crash when Sonic attacks during the Titan fight. The smear effect now samples a separate texture at default brightness. The Windows build remains at Titan.3.

Both builds include eight Japanese voice clips. Before entering the stage, set **Options → System → Voice Language → Japanese**. Sonic has two takes each for punches, kicks, damage and Triangle. The text language stays independent. Choose **English** to hear the original Titan clips.

| In the Titan fight | PlayStation controls |
| --- | --- |
| Fly and aim manually | Left stick to move, right stick to turn the camera |
| Boost | Square or R2 |
| Attack | Release boost, then press Cross → Cross → Circle. You can buffer both follow-ups. |
| Parry a claw | Press L1 and R1 together. The window lasts 15 frames at 60 fps. |
| Use the finisher | Land three spin kicks without taking damage. When the gold aura flares, use Triangle at close range. |

Punches deal damage and link into the spin kick. Only a kick that connects earns a charge. Either slash can earn it, and hitting with both still counts once. Charge stops at three. Triangle spends all three charges and can deliver the final blow.

## Project layout

| Location | Contents |
| --- | --- |
| [src](src) | Shared gameplay, rendering, sound and [stage list](src/UnleashedRecomp/patches/arcade_native_catalog.h) |
| [patches](patches) · [shaders](shaders) · [ios](ios) | Changes to the pinned engine, graphics backends and Apple support |
| [arcade](arcade) | Base catalog and checksums for 1,573 shared files |
| [tools](tools) · [tests](tests) | Source assembly, data preparation, packaging and regression checks |

The [recovery release](https://github.com/Ulises-Estrad/sonic-unleashed-recompiled-ios/releases/tag/recovery-v1.0.3) keeps the original Windows runtime, both upstream source archives and the unmodified boss files separate. [Arcade before Titan](https://github.com/Ulises-Estrad/sonic-unleashed-recompiled-ios/releases/tag/v1.0.19) remains available.

Built on [Unleashed Recompiled](https://github.com/hedge-dev/UnleashedRecomp) and [the iOS port](https://github.com/Markos-Th09/UnleashedRecomp). The daytime route uses [Eggmanland — Day Sections Only](https://gamebanana.com/mods/590834).
