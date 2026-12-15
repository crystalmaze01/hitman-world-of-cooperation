# Install HITMAN: World of Cooperation

**Build 29 · Revision 88 · Windows x64 · First public pre-release**

**Simple Mod Framework (SMF) is required on both PCs, including the Peacock setup.** SMF installs the gameplay modules and pause tab. ZHMModSDK loads the co-op DLL. Peacock can provide the main-menu tab.

## Pick one download

| You launch HITMAN through | Download | Hub (AUTO) in SMF | Pause (AUTO) in SMF |
| --- | --- | --- | --- |
| Peacock | **Peacock** | **Leave HUB disabled** | **Enable** |
| The offline game menu | **Offline** | **Enable HUB** | **Enable** |

Offline refers to the game menu. You can play with a friend in either setup. The Source archive is for developers.

## Prepare both PCs

1. Check that you both own the mission and have the same mod build. The reference game version is 3.300.0. Back up your mods and saves outside the game folder.
2. Close HITMAN, Peacock and your mod manager. Install [ZHMModSDK 4.2.1](https://github.com/OrfeasZ/ZHMModSDK/releases/tag/v4.2.1) for HITMAN. Install [Simple Mod Framework](https://github.com/atampy25/simple-mod-framework/releases) for your version of the game. Locate the `Mods` folder in your SMF installation.
3. Extract the **Peacock** or **Offline** download into a temporary folder. Copy `Retail/mods/HitmanWoC.dll` into `Retail/mods` inside your HITMAN installation. Keep a single co-op DLL there. If `HitmanCoop.dll` is present, move it outside the game folder, even if it is disabled. The two plugins conflict.
4. **Peacock only** — Copy `Peacock/plugins/WorldOfCooperation.plugin.js` from the download into the `plugins` folder of your Peacock installation. Leave Peacock closed until deployment finishes.

## Install the SMF modules

1. Open `mod-mgr/Mods` in the extracted download. Copy all the folders inside it into your SMF `Mods` folder. Keep the folders intact. Don’t import the whole player ZIP as one mod.
2. Check the folder layout. For example, `Mods/PhysicalHandIns/manifest.json` should exist. An extra `Mods/Mods` or `Mods/mod-mgr` layer will prevent discovery.
3. Open **SMF Mod Manager**. Find the entries beginning with **World of Cooperation**. Enable the six shared modules below. For **Offline**, also enable **Hub (AUTO)**.

| Name in Mod Manager | Folder name | Peacock | Offline |
| --- | --- | --- | --- |
| Pause (AUTO) | `WorldOfCooperationPause` | On | On |
| Physical Hand-ins | `PhysicalHandIns` | On | On |
| Shared Story Professions | `ProfessionRoutes` | On | On |
| Shared NPC Approaches | `StoryApproaches` | On | On |
| Shared NPC Movement Presets | `ActorVariations` | On | On |
| Shared NPC Screenplays | `StoryActPhases` | On | On |
| Hub (AUTO) | `WorldOfCooperationMenu` | **Off or absent** | **On** |

**Playing through Peacock? Leave HUB disabled.** The Peacock archive already includes the main-menu plugin, so you won’t see HUB on a clean install. If you have it in SMF, switch it off. Keep Pause enabled.

4. Review the script prompts. `RestoreNumericProperties.ts` restores numeric values for Haven resources. `StageSharedTemplate.ts` places a shared template in two content chunks. Select **Apply Enabled Mods** to deploy the selected modules. Wait for a successful deployment before launching the game.
5. Start Peacock if applicable. Launch HITMAN and open **Mods** in ZHMModSDK using the key below Esc. Enable **HitmanWoC**, then restart HITMAN if prompted.
6. Look for **Co-op** in the main menu. Both players should see it before connecting.

## Start a session

1. The host selects **Co-op → Create session**. Use a Steam invite if available, or have your friend select **Join session** and enter a reachable host address. Direct connections use UDP port 47047 by default. LAN and private virtual networks are supported. Join codes require a compatible relay configured on both PCs.
2. The guest stays in the main menu with **Follow the host** enabled. The host starts a fresh mission. Automatic launch uses normal difficulty and depends on the contract. If it hasn’t started after 12 seconds, the guest can start the same mission manually. Waiting for the other player can take up to 90 seconds.
3. Press **F5** for chat. Tap **F6** to mark or clear a point. Hold **F6**, choose an arrow and release F6 to send. Up marks danger, left asks your partner to wait, right confirms and down calls for help. Hold **H** beside a downed partner to revive them.
4. Open **Settings → Interface** for language, names, scale and HUD layout. The menu follows the game language by default. End or leave the session from **My session**.

## Troubleshooting

- **No Co-op tab** — Check that SMF deployed successfully. For Peacock, check the plugin location and restart Peacock. For Offline, check Hub (AUTO). Disable conflicting main-menu replacements.
- **The tab opens but nothing responds** — Check that HitmanWoC is enabled in ZHMModSDK and that `Retail/mods` contains only one co-op DLL. The tab and DLL load separately.
- **Deployment failed** — Keep the error message, close HITMAN and restore your known-good mod configuration before trying again. Don’t start a session with a partial deployment.
- **Testing alone** — Select **My session → Session and bot → Add test bot**. ECHO mirrors recorded movement and acknowledges signals. Try `/follow`, `/stay`, `/mark` and `/down` in chat. End the test before inviting a friend.
- **Reporting a problem** — Tell us what both players saw and which mission you chose. Leave out player names, local paths, IP addresses and session codes. Don’t share raw logs, crash dumps or saves.

## Known issues and removal

- **Push near ledges.** The game can still let you push your co-op partner over a ledge. Avoid using Push when your partner is near the edge. A fix is planned for a future update.
- Start with a fresh mission. Reloads, restarts, spectating and menu transitions can cause crashes. Matching checkpoint recovery requires a compatible local save on each PC. The mod does not transfer saves.
- Story steps, dialogue, NPC routes, props and animations can differ between players. The team rating is an estimate.
- To uninstall, close HITMAN and Peacock. Remove `HitmanWoC.dll` and the Peacock plugin if present. Disable the World of Cooperation modules and deploy SMF again. Restore backups if needed.

Crystal Maze provides support for this build. See NOTICE.txt, LICENSE, CREDITS.md and DISCLAIMER.md.
