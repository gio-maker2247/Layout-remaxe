# Layout Remake 0.1.0

A Geode mod prototype for Geometry Dash, targeting Android 64-bit first.

## Editor tools

- **LAYOUT mode:** creates a four-bar starter pattern with spikes and raised blocks.
- **DECO mode:** creates a simple geometric decoration row made from semi-transparent blocks.
- **PREVIEW:** draws a translucent visual preview in the editor without adding gameplay objects to the level. Change mode to clear it, or press Generate to place the pattern.
- **GENERATE:** creates the selected pattern in the current level.
- **BPM setting:** choose a tempo from 40 to 300 BPM in the mod settings. Generated objects are spaced against a calculated beat grid.

## Android target

The first build target is **Android 64-bit (Android64 / arm64-v8a)**, intended for 64-bit Android devices such as the Samsung Galaxy Tab A9+.

The Android package is built by GitHub Actions:

1. Open the repository's **Actions** tab.
2. Open the latest successful **Build Geode mod for Android** run.
3. Download the `Layout-Remake-Android64` artifact.
4. Extract the archive and install the `.geode` file using the Geode Android launcher / mod manager.

If installing manually, Geode's Android mod directory is:
`/storage/emulated/0/Android/media/com.geode.launcher/game/geode/mods/`

## Important limitations

This is an early prototype, not a finished smart generator. BPM is entered manually; the mod does **not** analyse song audio or detect beats automatically. The generator creates a short four-bar pattern at a fixed starting X coordinate and does not yet adapt to existing gameplay, game mode, player physics, or level length. The preview is a visual guide; it does not simulate collisions or certify that a generated layout is playable. Use the editor's Undo command to remove generated objects.

The Android64 build is the first target. Windows support will be added in a separate build step later.

This repository is an independent community project and is not affiliated with RobTop Games or the Geode team.
