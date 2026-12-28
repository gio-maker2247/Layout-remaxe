# Layout Remake

A Geode mod prototype for Geometry Dash, targeting Android 64-bit first.

## Current prototype

- **LAYOUT mode:** adds a four-bar starter pattern of spikes and raised blocks.
- **DECO mode:** adds a simple geometric decoration row made from semi-transparent blocks.
- **BPM setting:** choose a tempo from 40 to 300 BPM in the mod settings. The generator spaces objects against a calculated beat grid.
- **Editor controls:** choose a mode and press Generate from the level editor.

## Android target

The first build target is **Android 64-bit (Android64 / arm64-v8a)**, intended for 64-bit Android devices such as the Samsung Galaxy Tab A9+.

The Android package is built by GitHub Actions:

1. Open the repository's **Actions** tab.
2. Open the latest **Build Geode mod for Android** run.
3. Download the `Layout-Remake-Android64` artifact after the build succeeds.
4. Extract the `.geode` file.
5. Install it using the Geode Android launcher / mod manager for your Geometry Dash installation.

If installing manually, Geode's Android mod directory is:
`/storage/emulated/0/Android/media/com.geode.launcher/game/geode/mods/`

## Important limitations

This is an early prototype, not a finished smart generator. BPM is entered manually; the mod does **not** analyse the song audio or detect beats automatically. The current generator places a short pattern at a fixed starting X coordinate and does not yet adapt to existing gameplay, game mode, player physics, or level length. Use the editor's Undo command to remove the generated batch.

The Android64 build is the first target. Windows support will be added in a separate build step later.

This repository is an independent community project and is not affiliated with RobTop Games or the Geode team.
