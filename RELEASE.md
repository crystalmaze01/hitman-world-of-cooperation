# HITMAN: World of Cooperation — Build 29 · Revision 88

![HITMAN: World of Cooperation — Dual Protocol](https://raw.githubusercontent.com/crystalmaze01/hitman-world-of-cooperation/main/docs/nexus/banner.png)

**Play full HITMAN World of Assassination missions with a friend on PC.**

In **World of Cooperation**, you each choose your own suit and loadout. Take on a Mission Story together or split up and follow different leads. On supported routes, either of you can pick up where the other left off.

A camera catches you on the way in. Your partner wipes the footage from the security room, clearing the evidence for both of you. If your partner goes down, you have two minutes to reach them, get them back on their feet and finish the mission together.

**Both players need Simple Mod Framework, including when playing through Peacock.**

[All features](https://github.com/crystalmaze01/hitman-world-of-cooperation/blob/main/README.md#main-features) · [Screenshots](#screenshots) · [Controls](https://github.com/crystalmaze01/hitman-world-of-cooperation/blob/main/README.md#default-controls) · [Nexus Mods](https://www.nexusmods.com/hitman3/mods/1644?tab=description)

![The Co-op tab in HITMAN with Create session selected](https://raw.githubusercontent.com/crystalmaze01/hitman-world-of-cooperation/build-29-rev-88/docs/highlights/Main-Menu.png)

![Key features](https://raw.githubusercontent.com/crystalmaze01/hitman-world-of-cooperation/main/docs/nexus/features.svg)

- Wear your own suits and weapon skins. See your partner’s disguise changes and hear supported sounds from their position.
- Share supported story steps, keycard and invitation access, NPC actions, doors, alarms, security cameras and evidence.
- Check team stats and the estimated Silent Assassin rating. HITMAN calculates your official results.
- Mark a point with **F6**, hold it for Team Link signals, or press **F5** for chat. Follow your partner on the radar and hold **H** to revive them.
- Customize the co-op HUD, pick from nine interface languages or try a solo session with ECHO.

## Screenshots

### Quests

![Two players working on separate objectives in town and in the Sapienza lab](https://raw.githubusercontent.com/crystalmaze01/hitman-world-of-cooperation/build-29-rev-88/docs/highlights/Quests.png)

### Stories

![A Mission Story conversation in Marrakesh](https://raw.githubusercontent.com/crystalmaze01/hitman-world-of-cooperation/build-29-rev-88/docs/highlights/Stories.png)

### Outfits

![Two agents wearing different outfits at the resort](https://raw.githubusercontent.com/crystalmaze01/hitman-world-of-cooperation/build-29-rev-88/docs/highlights/Outfits.png)

### Weapons

![A partner’s selected weapon and finish in the other player’s view](https://raw.githubusercontent.com/crystalmaze01/hitman-world-of-cooperation/build-29-rev-88/docs/highlights/Weapons.png)

### Revive

![Revive prompt showing distance and time remaining](https://raw.githubusercontent.com/crystalmaze01/hitman-world-of-cooperation/build-29-rev-88/docs/highlights/Revive.png)

### Team Link

![Team Link with Danger selected, a shared mark and the team radar](https://raw.githubusercontent.com/crystalmaze01/hitman-world-of-cooperation/build-29-rev-88/docs/highlights/TeamLink.png)

![Installation](https://raw.githubusercontent.com/crystalmaze01/hitman-world-of-cooperation/main/docs/nexus/installation.svg)

Choose **one player ZIP** from the assets below for each Windows x64 PC. Both editions support multiplayer. Each player needs the same build and access to the selected mission.

| Download | Main menu | Hub (AUTO) | Pause (AUTO) |
| --- | --- | --- | --- |
| **Peacock** | Copy the included plugin into Peacock’s `plugins` folder. | **Off** or absent | **On** |
| **Offline** | Use HITMAN’s offline menu. | **On** | **On** |

1. Close HITMAN and Peacock. Back up your mods and saves. Install [ZHMModSDK 4.2.1](https://github.com/OrfeasZ/ZHMModSDK/releases/tag/v4.2.1) and [Simple Mod Framework](https://github.com/atampy25/simple-mod-framework/releases).
2. Extract the download and copy `HitmanWoC.dll` into `Retail/mods`. Move any `HitmanCoop.dll` outside the game folder to prevent a conflict. Copy the folders inside `mod-mgr/Mods` into SMF’s `Mods` folder.
3. Enable the [six shared modules](https://github.com/crystalmaze01/hitman-world-of-cooperation/blob/build-29-rev-88/INSTALL.md#install-the-smf-modules), set HUB as shown above and select **Apply Enabled Mods**. Start Peacock if applicable. Launch HITMAN and enable **HitmanWoC** in the SDK’s Mods menu.
4. Choose **Co-op → Create session** and invite a friend. The guest can wait in the main menu with **Follow the host** enabled. If the mission doesn’t start after 12 seconds, launch the same mission manually.

[Full installation guide](https://github.com/crystalmaze01/hitman-world-of-cooperation/blob/build-29-rev-88/INSTALL.md) · [Troubleshooting](https://github.com/crystalmaze01/hitman-world-of-cooperation/blob/build-29-rev-88/INSTALL.md#troubleshooting)

![Development status](https://raw.githubusercontent.com/crystalmaze01/hitman-world-of-cooperation/main/docs/nexus/development.svg)

A friend and I have played many missions together from start to finish, including on Build 29, Revision 88.

### Known issues

- **Push near ledges.** HITMAN can still offer Push on your partner. Avoid using it when they’re close to an edge. A fix is planned.
- **NPCs and Mission Stories.** Each PC runs its own simulation. Routes, conversations, scripted actions and some items can fall out of sync. Revive animations can look awkward.
- **Skins and audio.** A missing suit may use a substitute. Some weapon variants, props and sounds may be missing. The mod doesn’t transfer custom assets.
- **Saves and transitions.** Reloading, restarting, spectating or returning to the menu can cause a crash. Spectator mode can leave a monochrome filter or cursor on screen.
- **Experimental features.** Automatic mission launch, reconnection and checkpoint recovery depend on the setup. Each player needs a compatible local save. The mod doesn’t transfer saves.

[Report a problem](https://github.com/crystalmaze01/hitman-world-of-cooperation/issues/new/choose) with the mission and what each player saw. Leave out personal details, IP addresses, join codes and raw logs.

![Credits](https://raw.githubusercontent.com/crystalmaze01/hitman-world-of-cooperation/main/docs/nexus/credits.svg)

**Crystal Maze — Project Developer**

**Third-Party Contributions**

The project incorporates open-source components from [HITMAN Co-op](https://github.com/JordanRodrigues021/hitman-coop) by **Jordan Rodrigues**.

[Matching source](https://github.com/crystalmaze01/hitman-world-of-cooperation/releases/download/build-29-rev-88/HITMAN-World-of-Cooperation-Build29-Rev88-Source.zip) · [GNU GPL v3.0 or later](https://github.com/crystalmaze01/hitman-world-of-cooperation/blob/build-29-rev-88/LICENSE) · [Modification notices and AI disclosure](https://github.com/crystalmaze01/hitman-world-of-cooperation/blob/build-29-rev-88/NOTICE.txt) · [Full credits](https://github.com/crystalmaze01/hitman-world-of-cooperation/blob/build-29-rev-88/CREDITS.md)

World of Cooperation is an unofficial fan project. IO Interactive does not sponsor or endorse it.
