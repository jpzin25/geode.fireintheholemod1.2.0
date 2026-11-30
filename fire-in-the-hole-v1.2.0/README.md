# Fire in the Hole (Geode mod for Geometry Dash)

A 70x70 "Fire in the hole!" image above the daily chest. The bottom bar gets a Shop (tabs: Upgrades, Achievements, Song) and a Rebirth button (1T clicks, max 5).

## Easiest way to get the .geode file (no setup): GitHub Actions
1. Create a new GitHub repository and upload all files from this folder (keep the `.github` folder!).
2. Open the **Actions** tab -> the "Build Geode Mod" workflow runs automatically.
3. When it finishes, download **Build Output** -> it contains `firedev.fire-in-the-hole.geode`.
4. Put the `.geode` file in your Geometry Dash `geode/mods` folder (or open it with Geode installed) and restart the game.

## Build locally
1. Install the Geode CLI and SDK: https://docs.geode-sdk.org/getting-started/
2. `geode sdk install` and `geode sdk install-binaries`
3. In this folder:
   ```
   geode build
   ```
4. The `.geode` file is created in the `build` folder.

## Customize
- Mod ID / developer name: edit `id` and `developer` in `mod.json` (format `yourname.mod-name`, lowercase).
- Position of the button: edit the offsets in `src/main.cpp` (`+ 38.f` / `+ 24.f`).
- If the game updates, change the `gd` versions in `mod.json`.
