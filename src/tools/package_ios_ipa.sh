#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT/out/build/ios-device-release"
STAGING_DIR="$ROOT/out/ipa-staging"
APP_PATH="$BUILD_DIR/UnleashedRecomp/Sonic Unleashed.app"
IPA_PATH="$ROOT/out/Sonic-Unleashed.ipa"
ICON_SOURCE="$ROOT/UnleashedRecompResources/images/game_icon.png"
JOBS="${JOBS:-$(sysctl -n hw.logicalcpu 2>/dev/null || printf '8')}"

for tool in cmake python3 sips zip; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        printf 'Required build tool is missing: %s\n' "$tool" >&2
        exit 1
    fi
done

if [[ -n "${GAME_DATA_ROOT:-}" ]]; then
    mkdir -p "$ROOT/UnleashedRecompLib/private"
    cp "$GAME_DATA_ROOT/game/default.xex" "$ROOT/UnleashedRecompLib/private/default.xex"
    cp "$GAME_DATA_ROOT/update/default.xexp" "$ROOT/UnleashedRecompLib/private/default.xexp"
    cp "$GAME_DATA_ROOT/game/shader.ar" "$ROOT/UnleashedRecompLib/private/shader.ar"
fi

missing=0
for file in default.xex default.xexp shader.ar; do
    if [[ ! -f "$ROOT/UnleashedRecompLib/private/$file" ]]; then
        printf 'Missing private build input: %s\n' "$ROOT/UnleashedRecompLib/private/$file" >&2
        missing=1
    fi
done

if [[ "$missing" -ne 0 ]]; then
    printf 'Set GAME_DATA_ROOT to the prepared iOS user-data directory or copy your own compatible files into UnleashedRecompLib/private.\n' >&2
    exit 1
fi

cmake --preset ios-device-release \
    -DSDL2MIXER_VORBIS=VORBISFILE \
    -DUNLEASHED_RECOMP_DAY_STAGE_ARCADE=ON
# Report any independent compile errors in the same run.
cmake --build "$BUILD_DIR" --target UnleashedRecomp -j "$JOBS" -- -k 0

if [[ ! -d "$APP_PATH" ]]; then
    printf 'Expected app bundle was not produced: %s\n' "$APP_PATH" >&2
    exit 1
fi

case "$STAGING_DIR" in
    "$ROOT"/out/*) ;;
    *)
        printf 'Unsafe staging path: %s\n' "$STAGING_DIR" >&2
        exit 1
        ;;
esac

rm -rf -- "$STAGING_DIR"
mkdir -p "$STAGING_DIR/Payload" "$(dirname "$IPA_PATH")"
cp -R "$APP_PATH" "$STAGING_DIR/Payload/"

STAGED_APP="$STAGING_DIR/Payload/$(basename "$APP_PATH")"

if [[ ! -f "$ICON_SOURCE" ]]; then
    printf 'App icon source was not found: %s\n' "$ICON_SOURCE" >&2
    exit 1
fi

make_icon() {
    local filename="$1"
    local pixels="$2"
    sips --resampleHeightWidth "$pixels" "$pixels" "$ICON_SOURCE" \
        --out "$STAGED_APP/$filename" >/dev/null
}

# Legacy icon files are intentionally generated during packaging so the IPA
# works without an Xcode asset-catalog project.
make_icon "Icon-20.png" 20
make_icon "Icon-20@2x.png" 40
make_icon "Icon-20@3x.png" 60
make_icon "Icon-29.png" 29
make_icon "Icon-29@2x.png" 58
make_icon "Icon-29@3x.png" 87
make_icon "Icon-40.png" 40
make_icon "Icon-40@2x.png" 80
make_icon "Icon-40@3x.png" 120
make_icon "Icon-60@2x.png" 120
make_icon "Icon-60@3x.png" 180
make_icon "Icon-76.png" 76
make_icon "Icon-76@2x.png" 152
make_icon "Icon-83.5@2x.png" 167

if [[ "${BUNDLE_GAME_DATA:-0}" == "1" ]]; then
    if [[ -z "${GAME_DATA_ROOT:-}" ]]; then
        printf 'BUNDLE_GAME_DATA=1 requires GAME_DATA_ROOT.\n' >&2
        exit 1
    fi

    python3 "$ROOT/tools/bundle_ios_game_data.py" \
        --source "$GAME_DATA_ROOT" \
        --app "$STAGED_APP"
fi

if [[ -n "${CODESIGN_IDENTITY:-}" ]]; then
    if [[ -n "${MOBILEPROVISION:-}" ]]; then
        if [[ ! -f "$MOBILEPROVISION" ]]; then
            printf 'Provisioning profile was not found: %s\n' "$MOBILEPROVISION" >&2
            exit 1
        fi
        cp "$MOBILEPROVISION" "$STAGED_APP/embedded.mobileprovision"
    fi

    if [[ -d "$STAGED_APP/Frameworks/MoltenVK.framework" ]]; then
        codesign --force --sign "$CODESIGN_IDENTITY" "$STAGED_APP/Frameworks/MoltenVK.framework"
    fi

    codesign_args=(--force --sign "$CODESIGN_IDENTITY")
    if [[ -n "${ENTITLEMENTS:-}" ]]; then
        codesign_args+=(--entitlements "$ENTITLEMENTS")
    fi
    codesign "${codesign_args[@]}" "$STAGED_APP"
else
    printf 'Applying an ad-hoc signature; your sideloading tool must re-sign the IPA on import.\n' >&2
    if [[ -d "$STAGED_APP/Frameworks/MoltenVK.framework" ]]; then
        codesign --force --sign - --timestamp=none "$STAGED_APP/Frameworks/MoltenVK.framework"
    fi
    codesign --force --sign - --timestamp=none "$STAGED_APP"
fi

rm -f -- "$IPA_PATH"
(
    cd "$STAGING_DIR"
    zip -qry "$IPA_PATH" Payload
)

if [[ "${BUNDLE_GAME_DATA:-0}" == "1" ]]; then
    python3 "$ROOT/tools/bundle_ios_game_data.py" --verify-ipa "$IPA_PATH"
fi

printf '%s\n' "$IPA_PATH"
