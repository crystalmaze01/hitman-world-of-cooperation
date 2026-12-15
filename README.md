# HITMAN: World of Cooperation

**Build 29 · Revision 88 · Windows x64**

**Play full HITMAN World of Assassination missions with a friend on PC.**

In **World of Cooperation**, you each choose your own suit and loadout. Take on a Mission Story together or split up and follow different leads. On supported routes, either of you can pick up where the other left off.

A camera catches you on the way in. Your partner wipes the footage from the security room, clearing the evidence for both of you. If your partner goes down, you have two minutes to reach them, get them back on their feet and finish the mission together.

**Both players need Simple Mod Framework, including when playing through Peacock.**

[Download the pre-release](https://github.com/crystalmaze01/hitman-world-of-cooperation/releases/tag/build-29-rev-88) · [What stays in sync](#what-stays-in-sync) · [Installation](#installation) · [Full feature list](#main-features) · [Known issues](#known-issues) · [Build from source](BUILD.txt)

![The Co-op tab in the HITMAN main menu with Create session selected](docs/highlights/Main-Menu.png)

## Highlights

### Quests

![Two partners working on objectives in town and in the Sapienza lab](docs/highlights/Quests.png)

You can split up and work on the same objective. For instance, your friend can collect an invitation while you head to the entrance. Where the mission supports shared access, you can both get in.

### Stories

![Two players near a Mission Story conversation in Marrakesh](docs/highlights/Stories.png)

Follow the same Mission Story or head off in different directions. Either of you can advance a shared step. This works better on some routes than others, especially when an NPC has to finish a conversation or walk somewhere.

### Outfits

![Two players wearing different outfits at the resort](docs/highlights/Outfits.png)

Pick your own suit for Agent 47 when you plan the mission. Both players can see each other’s selected skins, right down to the suit variant. If you change into a disguise during the mission, your friend sees that change too.

### Weapons

![A partner holding a weapon in the other player’s view](docs/highlights/Weapons.png)

Bring your own weapons and pick the skins you like. When you draw a weapon, your partner sees the model and finish you chose. You’ll see theirs too. The game also plays your partner’s shots with the sound of the weapon they’re holding.

### Revive

![The rescue prompt shows the distance to a downed partner and time remaining](docs/highlights/Revive.png)

When your partner goes down, you have two minutes to reach them. Get close and hold **H** to help them up. If time runs out, they can watch you finish the mission.

### Team Link

![Team Link with Danger selected, a shared mark and the team radar](docs/highlights/TeamLink.png)

A tap of **F6** tells your friend where to look. Hold it, pick a signal with the arrow keys and let go to send. For anything that takes more than a quick “wait here”, there’s team chat on **F5**.

*That’s ECHO in a few of the screenshots. It’s a local test partner you can add from My session → Session and bot → Add test bot.*

## What stays in sync

### Cameras and evidence

If a camera catches your friend, you can be the one who gets rid of the footage. Erase the recordings or destroy the recorder and the mod shares that result with both games. Breaking a single camera also breaks it for your partner. It won’t erase anything the camera already recorded.

The team’s **Silent Assassin** estimate tracks who was recorded and whether the evidence is gone. If footage was the only thing counting against you, the estimate can recover when both games register the erasure. HITMAN still calculates each player’s official score.

### Missions and the world

- **Mission Stories.** Either player can discover a lead or complete a shared step. You can also follow separate stories at the same time. On supported routes the mod shares script choices, dialogue cues and where a character should go next.
- **Keycards, tickets and invitations.** One pickup can give both players access. If an NPC needs the actual item, the person carrying it has to hand it over. The mod shares the outcome.
- **Doors and switches.** Your partner can see a door you’ve opened or a switch you’ve used. For supported devices, the host decides which interaction counts if you both try it at once.
- **Alarms and evacuations.** The mod shares sirens, lockdowns and evacuation routes. Guards and civilians can still react at slightly different times.
- **NPCs and bodies.** Both games exchange movement, poses, alerts, knockouts and deaths. Your partner can see you drag a body, let go of it, hide it in a container or take a disguise.
- **Blending in.** When you take a supported spot, it stays occupied until you leave. Your partner can see props such as the newspaper you’re reading.
- **Team Link.** Marks, signals, chat, rescue timers and team stats travel between the two games. Your name display, HUD size and panel positions stay local.

Coverage varies by mission. Each PC runs its own copy of the game, so an NPC, a line of dialogue or a scripted interaction can still fall out of sync.

## Installation

Install the mod on **both PCs**. You’ll each need the same mod build, HITMAN on Windows x64 and access to the mission you want to play. The reference game version is 3.300.0. Back up your saves and start a fresh mission for your first session.

| Download | Hub (AUTO) in SMF | How to get the Co-op tab |
| --- | --- | --- |
| **Peacock** | **Leave HUB disabled** | Copy `WorldOfCooperation.plugin.js` from `Peacock/plugins` to your Peacock `plugins` folder. HUB isn’t included in this download. |
| **Offline** | **Enable HUB** | Use the included `WorldOfCooperationMenu` module and the offline game menu. You can still play together. |

**Keep Pause (AUTO) enabled in both setups.** With Peacock, only the main-menu HUB stays off.

1. Close HITMAN and Peacock. Install [ZHMModSDK 4.2.1](https://github.com/OrfeasZ/ZHMModSDK/releases/tag/v4.2.1) and a version of [Simple Mod Framework (SMF)](https://github.com/atampy25/simple-mod-framework/releases) that supports your game.
2. Extract **one** of the two player downloads to a temporary folder. Copy `Retail/mods/HitmanWoC.dll` into your game’s `Retail/mods` folder.
3. Open `mod-mgr/Mods` in the download. Copy the individual module folders into your SMF installation’s `Mods` folder. Each module should contain its own `manifest.json`. Don’t import the entire download as one SMF mod.
4. Open **SMF Mod Manager**. Enable **Pause (AUTO)**, **Physical Hand-ins**, **Shared Story Professions**, **Shared NPC Approaches**, **Shared NPC Movement Presets** and **Shared NPC Screenplays**.
5. Set **Hub (AUTO)** as shown in the table. Select **Apply Enabled Mods** to deploy the modules. Wait for deployment to finish successfully.
6. Start Peacock if you use it, then launch HITMAN. Enable **HitmanWoC** in the ZHMModSDK **Mods** menu. Restart HITMAN if prompted.

[Step-by-step installation and troubleshooting](INSTALL.md) · The **Source** download is for developers. `SHA256SUMS.txt` lists all three archives.

## Start a session

1. Open **Co-op → Create session** and invite a friend through Steam if it’s available. Your friend can also choose **Join session** and enter your address. Join codes require a configured relay.
2. Have your friend stay in the main menu with **Follow the host** enabled. Pick a mission and start it. If they’re still waiting after 12 seconds, they can start the same mission manually.

## Default controls

| Key | Action |
| --- | --- |
| **F5** | Open team chat |
| **F6** | Place or clear a mark |
| **Hold F6 + arrow** | ↑ Danger · ← Hold position · ↓ Need help · → Confirm. Release F6 to send. |
| **Hold H** | Revive a nearby partner during the two-minute rescue window |
| **F8** | Switch view while spectating |

## Main features

### Sessions

- Invite a Steam friend, connect directly or use a join code with a compatible relay. No public relay is configured by default.
- Check ping, jitter and packet loss. Streamer mode hides addresses and codes on screen.
- Run a ready check or countdown, regroup, leave as a guest or close the session as host.
- Let the host choose a mission. On compatible contracts the guest can follow from the main menu. You can wait for a slower PC at the start and try to reconnect if the connection drops.

### Playing together

- [Shared mission progress and world interactions](#what-stays-in-sync) cover story routes, access, hand-ins, cameras and recordings, alarms, NPCs, bodies and occupied spots.
- Your starting suit, outfit changes and the weapon variants you carry are visible to your partner when both games have the matching assets. Partner sounds play in the world. Distance and the surroundings affect what each of you hears.
- When you split up, the mod can pass control of an NPC between PCs and recover movement updates after packet loss. You can adjust NPC detail in Settings.

### Rescue and saves

- Each time a player goes down, the rescue timer starts at 120 seconds. Hold **H** beside them to help.
- Use **F8** to switch between watching your friend and opening the menu. The mod tries to keep play moving while someone checks the map, inventory or menus.
- Matching local checkpoints can help restore both players’ positions. The mod doesn’t transfer save files and only recognizes certain Windows save folders.

### Team Link and the HUD

- Chat on **F5**. The team panel counts unread messages.
- Tap **F6** to mark a place or an NPC. Tap the same point to clear it. Each player gets one mark.
- Hold **F6** and choose a direction. **↑** marks danger, **←** asks your friend to wait, **↓** calls for help and **→** confirms a signal or ready check. Release F6 to send. Release without choosing to cancel.
- Signals appear on the HUD without chimes. You can adjust partner sounds separately and rebind Team Link in Controls.
- Check health, distance, height differences, off-screen direction, marks and movement trails on the HUD and team map.
- Under **Settings → Interface → Arrange HUD**, move panels and the Team Link selector or reset their positions. You can hide names, scale the HUD from 75% to 175%, change colours and distance units, or turn on colour-blind mode.
- Match the game language or choose English, Russian, French, German, Italian, Spanish, Japanese, Simplified Chinese or Traditional Chinese. Some text and missing fonts fall back to English.

### Mission results and local testing

- Compare targets, other kills, knockouts, detections, bodies found, camera events, erased recordings and challenges for each player. Review team pickups, session records and the estimated team Silent Assassin rating.
- Try **/follow**, **/stay**, **/mark** and **/down** with ECHO. It mirrors recorded movement and can acknowledge signals. It can’t make mission decisions or test a real network connection.
- Check the local log for performance counters and connection diagnostics.

## Known issues

- **Push near ledges.** The game can still let you push your co-op partner over a ledge. Avoid using Push when your partner is near the edge. A fix is planned for a future update.
- **Skins and audio.** Both PCs need the matching game assets. A missing suit may use a substitute, and some weapon variants, props or sounds may be missing. The mod doesn’t transfer custom skin files.
- NPCs can take different routes on each PC. Some story steps, conversations and items can fall out of sync. Revive animations can look awkward.
- Loading a save, restarting, spectating or returning to the menu can cause a crash. Each player needs their own compatible save. The spectator view can stay black and white or leave the cursor on screen.
- Automatic mission launch and checkpoint recovery are experimental. The team rating is an estimate. The game handles official progression.

This build passed local tests for co-op logic, direct and relay connections, menu layouts and installation files. A friend and I have played many missions together from start to finish, including on Build 29, Revision 88.

## If something goes wrong

If something happens on one screen but not the other, tell me what each of you saw at that moment.

[Open an issue](https://github.com/crystalmaze01/hitman-world-of-cooperation/issues/new/choose) with the mission, who hosted, which menu you used, both build numbers and the steps that led up to it. Mention ECHO if you were testing alone. Please leave out names, IP addresses, join codes and local paths. Don’t post raw logs, crash dumps or saves.

[Build instructions](BUILD.txt) · [Testing](docs/TESTING.md) · [Project notices](NOTICE.txt) · [Release notes](RELEASE.md)

## Shout outs

Thanks to **Jordan Rodrigues** for [HITMAN Co-op](https://github.com/JordanRodrigues021/hitman-coop), where this project started.

Thanks to **OrfeasZ and the ZHMModSDK contributors**, the **Simple Mod Framework** and **Peacock** communities, and everyone who’s spent an evening testing missions with me.

## AI disclosure

I use **OpenAI Codex (Astra)** to write a substantial part of the code, interface and automated tests. The original project also credits **Claude by Anthropic**. I used AI tools for some menu artwork and ChatGPT to help write this page. I direct development, test the mod and take responsibility for what I publish.

## License and support

The modified code is distributed under GNU GPL v3 or later. The source download includes build instructions, the license and original credits. Game content and third-party projects remain the property of their respective owners.

World of Cooperation is an unofficial community project. It is not affiliated with or endorsed by IO Interactive. Please direct questions about this build to Crystal Maze.
