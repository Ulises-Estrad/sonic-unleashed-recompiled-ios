# Building Arcade

Develop and test the fight on Windows first. The iOS workflow uses the same Arcade source and an iPhone build of each renderer pass. A fresh copy of the Windows release supplies the shared game data.

## Prepare a development tree

Use Python 3.10 or newer. From this repository, check out the pinned upstream port into a new directory. Fetch its submodules **after** selecting the commit. The assembly script checks for local edits, applies the patches to the engine, SWA, Plume and XenosRecomp, then installs the source overlay and shader headers.

```sh
git clone --no-checkout https://github.com/Markos-Th09/UnleashedRecomp.git ../ArcadeEngine
git -C ../ArcadeEngine checkout --detach 5d5adbc7e6953990be3184e8614787d93940b713
git -C ../ArcadeEngine submodule update --init --recursive --jobs 6
python tools/assemble_arcade.py ../ArcadeEngine
python -m unittest discover -s tests
```

The three input files are `default.xex`, `default.xexp` and `shader.ar`. Check them against `private-build-inputs.sha256` from the [build input release](https://github.com/Ulises-Estrad/sonic-unleashed-recompiled-ios/releases/tag/private-build-inputs-v1). Put them in `../ArcadeEngine/UnleashedRecompLib/private`. Keep the input files and all generated build products outside this repository.

## Windows

Use an x64 developer prompt with the upstream Windows dependencies, Windows SDK, Clang, Ninja and CMake. The engine includes a vcpkg preset. From `../ArcadeEngine` run

```sh
cmake --preset x64-Clang-Release -DUNLEASHED_RECOMP_DAY_STAGE_ARCADE=ON
cmake --build out/build/x64-Clang-Release --target UnleashedRecomp
```

Use a disposable copy of the [Windows release](https://github.com/Ulises-Estrad/sonic-unleashed-recompiled-ios/releases/tag/v1.0.19-titan.3) for testing. Replace the executable there and retain the matching runtime libraries, `portable.txt`, `Practice` and `SoloGaia` folders. Keep a second, untouched extraction for packaging.

- The [runtime catalog](../src/UnleashedRecomp/patches/arcade_native_catalog.h) extends the [52-entry data catalog](../arcade/stages.json) with Dark Gaia, [Dark Gaia Phoenix](Phoenix.md) and [Egg Dragoon](Dragoon.md). For both extra bosses, copy the files listed in [phoenix.sha256](../arcade/phoenix.sha256) and [dragoon.sha256](../arcade/dragoon.sha256) into the Windows test folder at their listed paths. Keep the original SoloGaia files in place.
- The optional [preview pack](../arcade/previews.sha256) replaces the two World Map tiles and provides the three loading backgrounds. Build [the encoder](../tools/boss_preview.cpp) with the engine's `thirdparty/stb` include directory. Give [the pack builder](../tools/build_boss_previews.py) the extracted `mat_stage_ss_031.dds`, `mat_stage_ss_091.dds` and decompressed `mat_loadinfo_bg_lb.dds` in its texture folder. Merge its output into the staging copy before packaging. The Dark Gaia fix extends the existing LCD treatment over four pixels at each side. The game still animates the tutorial and the three-stripe transition.
- The [fight code](../src/UnleashedRecomp/gpu/titan.inl) loads `Studio.bin`, `Audio.bin`, `Titan.bin` and `Finale.bin` through the game data root.
- The [voice selector](../src/UnleashedRecomp/gpu/titan_voice.h) uses the current voice setting when a cue starts. The Titan.3 audio bank contains the original 40 entries and eight Japanese takes under `ja/`, all in 48 kHz stereo. An older bank falls back to English. Test both languages and fallback with [the C++ mixer test](../tests/titan_voice_test.cpp).
- [Rendering](../src/UnleashedRecomp/gpu/titan_shaders.inl) selects Direct3D 12, Vulkan or Metal. The source overlay carries the Direct3D headers. Assembly embeds the [SPIR-V files](../shaders) and, with `--ios` on macOS, compiles the matching Metal sources. Refresh all three variants together after changing HLSL.
- [Performance diagnostics](../tools/performance_lab.py) remain available for device investigations. Run `python tools/performance_lab.py --help` for commands.

## Build the iPhone app

Run [Compile unsigned Sonic Unleashed iOS](../.github/workflows/compile-ios-ipa.yml) on the intended revision. It uses Xcode on macOS, the pinned port and `--ios` assembly. It runs the native policy tests and checks the compiled arm64 app, its metadata, icons and runtime features.

The Actions download is an **intermediate**. Extract it, then use the included IPA as `code-only.ipa` below. Back in the Arcade repository, point `clean-windows` at the untouched folder containing `UnleashedRecomp.exe`.

```sh
python tools/package_titan.py clean-windows --phoenix clean-windows/SoloGaia/Phoenix.bin --dragoon-pack clean-windows
python tools/package_titan.py clean-windows --phoenix clean-windows/SoloGaia/Phoenix.bin --dragoon-pack clean-windows --compiled-ipa code-only.ipa --output Arcade-iOS.ipa
```

The examples use a fresh combined folder. The first command checks the [shared file manifest](../arcade/content.sha256) and both boss manifests. The second stages the 1,577 listed files, writes the app and verifies the embedded hashes. A changed starter save fails verification. Windows settings, practice overrides, debug data and captures stay out of the IPA. Use the resulting full IPA with iLoader.

## Rebuild the ending

Download [Finale-inputs.zip](https://github.com/Ulises-Estrad/sonic-unleashed-recompiled-ios/releases/download/v1.0.19-titan.1/Finale-inputs.zip), extract it and choose a new output directory. The input set includes the pre-finale pack, event and model resources, motion data, original textures, camera, cue sheet and sound bank.

```sh
python -m pip install numpy scipy Pillow imageio-ffmpeg
python tools/rebuild_finale.py Finale-inputs rebuilt
```

Compare `rebuilt/Titan.bin` and `rebuilt/Finale.bin` with the two `SoloGaia` entries in the shared manifest. Copy changes to the Windows test folder first. When promoting a deliberate content change, refresh only its reviewed checksums and rerun [the release checks](Verification.md).
