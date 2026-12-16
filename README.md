<a name="top"></a>

![HITMAN: World of Cooperation — Dual Protocol](docs/nexus/banner.png)

<p align="center"><strong>Build 29 · Revision 88</strong> &nbsp; / &nbsp; Windows x64 &nbsp; / &nbsp; Two players &nbsp; / &nbsp; Free and open source</p>

<p align="center"><a href="https://github.com/crystalmaze01/hitman-world-of-cooperation/releases/tag/build-29-rev-88"><strong>Download 29.88</strong></a> &nbsp; · &nbsp; <a href="#installation">Installation</a> &nbsp; · &nbsp; <a href="#default-controls">Controls</a> &nbsp; · &nbsp; <a href="#known-issues">Known issues</a> &nbsp; · &nbsp; <a href="https://www.nexusmods.com/hitman3/mods/1644?tab=description">Nexus Mods</a></p>

**Play full HITMAN World of Assassination missions with a friend on PC.**

In **World of Cooperation**, you each choose your own suit and loadout. Take on a Mission Story together or split up and follow different leads. On supported routes, either of you can pick up where the other left off.

A camera catches you on the way in. Your partner wipes the footage from the security room, clearing the evidence for both of you. If your partner goes down, you have two minutes to reach them, get them back on their feet and finish the mission together.

**Both players need Simple Mod Framework, including when playing through Peacock.**

![The Co-op tab in HITMAN with Create session selected](docs/highlights/Main-Menu.png)

<a name="highlights"></a>
<a name="main-features"></a>

![Key features](docs/nexus/features.svg)

- **[Shared missions](#shared-missions)** · Work on the same lead, share access to restricted areas or follow separate Mission Stories.
- **[Independent loadouts](#gameplay)** · Choose your own suits, disguises, equipment and weapon skins.
- **[A shared world](#what-stays-in-sync)** · See your partner’s interactions with NPCs, doors, cameras, recorders and more.
- **[Partner recovery](#recovery)** · Revive a downed partner or watch them finish the mission.
- **[Team Link](#team-link)** · Mark a location, send a signal, chat or check the radar without leaving the game.
- **[Co-op menus](#interface)** · Set up a session, customize the HUD, review team stats or practice with [ECHO](#echo).

<a name="gameplay"></a>

![Cooperative gameplay](docs/nexus/gameplay.svg)

Start together from **Co-op** in the main menu. Invite a Steam friend, connect directly or use a join code with a configured relay. Run a ready check, start a countdown or regroup from **My session**. The host can close the session there, and the guest can leave at any time.

When you split up, you can each follow a different lead. Your partner can be deep inside the mission while you’re still looking for a way through the front door.

<a name="shared-missions"></a>

![Shared mission experience](docs/nexus/missions.svg)

### Quests

![Two players working on separate objectives in town and in the Sapienza lab](docs/highlights/Quests.png)

Your friend picks up an invitation while you head to the entrance. On supported routes, you both get access. The same applies to certain tickets and keycards. If someone needs the physical item, the player carrying it hands it over and both games receive the result.

### Stories

![A Mission Story conversation in Marrakesh](docs/highlights/Stories.png)

One player can discover a Mission Story and the other can complete the next step. Supported routes share dialogue cues, script choices and instructions for where an NPC should go next. Following a different lead stays available to your partner.

### Outfits

![Two agents wearing different outfits at the resort](docs/highlights/Outfits.png)

Pick your own starting suit and skin for Agent 47. You’ll see each other’s suit variants and every supported change of disguise. When you occupy a blending spot, your partner can see props like a newspaper. The spot becomes available again when you leave.

### Weapons

![A partner’s selected weapon and finish in the other player’s view](docs/highlights/Weapons.png)

You each bring your own equipment. Your partner sees the model and finish of supported weapons and hears your shots from your position. The sound depends on the weapon, distance and surroundings. Both PCs need the matching assets.

<a name="what-stays-in-sync"></a>

![World and NPC synchronization](docs/nexus/world.svg)

**Doors and alarms.** Open a door or use a switch and your partner sees the change on supported objects. If you both use the same device at once, the host resolves conflicting actions. The games also share alarms, lockdowns and evacuation routes.

**NPCs and bodies.** Both games exchange movement, poses, alerts, knockouts and deaths. Your partner can see you drag a body, let go, hide it in a container or take a disguise. When you move apart, the mod can transfer control of an NPC between PCs and recover missed movement updates.

**Cameras and evidence.** Break a camera and it stops working for both players. Recordings made before it broke still count. Either player can erase the footage or destroy the recorder to clear that evidence for the team.

**Team Silent Assassin.** If the only issue was camera footage, the team estimate can recover once both games register the erasure. HITMAN calculates your official results separately.

<a name="recovery"></a>

![Partner recovery](docs/nexus/recovery.svg)

![Revive prompt showing distance and time remaining](docs/highlights/Revive.png)

Every time your partner goes down you get **120 seconds** to reach them. Stand beside them and hold **H** to help them up. If the timer runs out, they can follow you in spectator mode and use **F8** to switch views.

<a name="team-link"></a>

![Team Link](docs/nexus/team-link.svg)

![Team Link with Danger selected, a shared mark and the team radar](docs/highlights/TeamLink.png)

The radar shows your partner’s position, movement trail, distance and elevation relative to you. The HUD keeps their health and direction visible when they move off screen. Each of you can place one mark at a time. Signals are silent, and the chat panel counts unread messages.

### Default controls

| Key | Action |
| --- | --- |
| **F5** | Open team chat. |
| **Tap F6** | Mark a location or NPC. Tap the same point to clear it. |
| **Hold F6 + arrow** | ↑ Danger · ← Hold position · ↓ Need help · → Confirm. Release F6 to send, or release without choosing to cancel. |
| **Hold H** | Revive a nearby partner. |
| **F8** | Switch views while spectating. |

<a name="interface"></a>

![Interface and HUD](docs/nexus/interface.svg)

- **Settings → Interface → Arrange HUD** lets you move panels and the Team Link selector or reset their positions. Hide names, adjust scale from 75% to 175%, choose colours and distance units or enable colour-blind mode.
- **Controls** lets you rebind Team Link. You can also adjust partner sounds and NPC detail in Settings.
- **My session** shows latency, jitter and packet loss. Use streamer mode to hide addresses and session codes on screen.
- **Mission** compares targets, other kills, knockouts, detections, bodies found, camera incidents, erased recordings and challenges. Review team pickups and your estimated rating alongside each player’s stats.

<a name="languages"></a>

![Multilingual support](docs/nexus/languages.svg)

The interface follows your game language by default. You can also choose **English, French, German, Italian, Spanish, Russian, Japanese, Simplified Chinese or Traditional Chinese**. Some text falls back to English if a translation or font is missing.

<a name="echo"></a>

![ECHO local testing](docs/nexus/echo.svg)

The partner in several screenshots is **ECHO**. Select **My session → Session and bot → Add test bot** to try the HUD, marks and recovery on your own. Use `/follow`, `/stay`, `/mark` or `/down` in chat. ECHO can replay movement and acknowledge signals. It can’t make mission decisions or test a real network connection.

<a name="dual-protocol"></a>

![Dual Protocol](docs/nexus/dual-protocol.svg)

In **Dual Protocol**, Diana Burnwood directs two operatives who share the identity of Agent 47. This is an original, non-canonical story concept in development for World of Cooperation. The current build lets you play HITMAN’s existing missions together.

<a name="requirements"></a>

![Requirements](docs/nexus/requirements.svg)

On **both PCs** you’ll need HITMAN World of Assassination for Windows x64, access to the selected mission, the same mod build, [ZHMModSDK 4.2.1](https://github.com/OrfeasZ/ZHMModSDK/releases/tag/v4.2.1) and [Simple Mod Framework (SMF)](https://github.com/atampy25/simple-mod-framework/releases). The reference game version is **3.300.0**.

<a name="installation"></a>

![Installation](docs/nexus/installation.svg)

Choose one download per PC. Both editions support multiplayer. **Offline** means you use HITMAN’s offline menu.

| Download | Hub (AUTO) in SMF | Pause (AUTO) in SMF |
| --- | --- | --- |
| [Peacock Edition](https://github.com/crystalmaze01/hitman-world-of-cooperation/releases/download/build-29-rev-88/HITMAN-World-of-Cooperation-Build29-Rev88-Peacock.zip) | **Off** or absent | **On** |
| [Offline Edition](https://github.com/crystalmaze01/hitman-world-of-cooperation/releases/download/build-29-rev-88/HITMAN-World-of-Cooperation-Build29-Rev88-Offline.zip) | **On** | **On** |

1. Close HITMAN and Peacock. Back up your mods and saves. Install the SDK and SMF, then extract the player ZIP to a temporary folder.
2. Copy `Retail/mods/HitmanWoC.dll` into the game’s `Retail/mods` folder. If `HitmanCoop.dll` is present, move it outside the game folder to prevent a conflict. For **Peacock**, also copy `Peacock/plugins/WorldOfCooperation.plugin.js` into your Peacock `plugins` folder.
3. Copy the folders **inside** `mod-mgr/Mods` into your SMF `Mods` folder. Each module should contain its own `manifest.json`. Don’t import the entire ZIP as one mod.
4. In SMF, enable **Pause (AUTO)**, **Physical Hand-ins**, **Shared Story Professions**, **Shared NPC Approaches**, **Shared NPC Movement Presets** and **Shared NPC Screenplays**. Set **Hub (AUTO)** according to the table.
5. Select **Apply Enabled Mods** and wait for deployment to finish. Start Peacock if you use it, then launch HITMAN. Enable **HitmanWoC** in the ZHMModSDK **Mods** menu. Restart HITMAN if prompted.

[Detailed installation, module folders and removal](INSTALL.md) · [Verify the downloads](https://github.com/crystalmaze01/hitman-world-of-cooperation/releases/download/build-29-rev-88/SHA256SUMS.txt)

### Start a session

1. **Host** — Select **Co-op → Create session**. Invite your friend through Steam if available, or have them choose **Join session** and enter your address. Join codes need a compatible relay configured on both PCs.
2. **Guest** — Stay in the main menu with **Follow the host** enabled. Have the host start a fresh mission. Automatic launch depends on the contract. If nothing happens after 12 seconds, start the same mission manually.

<a name="troubleshooting"></a>

![Troubleshooting](docs/nexus/troubleshooting.svg)

**Missing Co-op tab?** Check that HitmanWoC is enabled. On Peacock, check the plugin and leave HUB disabled. Offline, enable HUB. Both setups need Pause and a successful SMF deployment.

**Can’t connect?** Check the build numbers and connection method on both PCs. For a direct connection, the host’s address needs to be reachable. For a join code, both players need the same relay. [More troubleshooting](INSTALL.md#troubleshooting)

<a name="development"></a>

![Development status](docs/nexus/development.svg)

**Build 29 · Revision 88** is the public pre-release. A friend and I have played many missions together from start to finish, including on this build. Local tests covered co-op logic, direct and relay connections, menu layouts and installation files.

**Development update · 16 December 2026**

The development build now includes translations for 153 more interface messages in seven languages. I’ve also added checks to stop old story choices, dialogue cues and disguise updates from carrying over when a scene ends. These changes have passed local checks and still need a two-player playtest. The 29.88 downloads are unchanged.

### Known issues

- **Push near ledges.** HITMAN can still offer Push on your partner. Avoid using it when they’re close to an edge. A fix is planned.
- **NPCs and Mission Stories.** Each PC runs its own simulation. Routes, conversations, scripted actions and some items can fall out of sync. Revive animations can look awkward.
- **Skins and audio.** A missing suit may use a substitute. Some weapon variants, props and sounds may be missing. The mod doesn’t transfer custom assets.
- **Saves and transitions.** Reloading, restarting, spectating or returning to the menu can cause a crash. Spectator mode can leave a monochrome filter or cursor on screen.
- **Experimental features.** Automatic mission launch, reconnection and checkpoint recovery depend on the setup. Each player needs a compatible local save. The mod doesn’t transfer saves.

<a name="open-source"></a>

![Open-source development](docs/nexus/open-source.svg)

[Source for 29.88](https://github.com/crystalmaze01/hitman-world-of-cooperation/releases/download/build-29-rev-88/HITMAN-World-of-Cooperation-Build29-Rev88-Source.zip) · [Build instructions](BUILD.txt) · [Testing](docs/TESTING.md) · [Release notes](RELEASE.md)

[Report an issue](https://github.com/crystalmaze01/hitman-world-of-cooperation/issues/new/choose) with the mission, host role, menu type, both build numbers and what each player saw. Mention ECHO if you were testing alone. Please leave out names, addresses, session codes and local paths. Don’t upload raw logs, crash dumps or saves.

<a name="credits"></a>

![Credits](docs/nexus/credits.svg)

**Crystal Maze — Project Developer**

Project direction, development, gameplay systems, synchronization, interface design, localization and testing.

**Third-Party Contributions**

The project incorporates open-source components from [HITMAN Co-op](https://github.com/JordanRodrigues021/hitman-coop) by **Jordan Rodrigues**.

Thanks to **OrfeasZ and the ZHMModSDK contributors**, the **Simple Mod Framework** and **Peacock** communities, and everyone who has played missions with me and reported issues.

**AI-assisted development**

My background is in 3D modelling. I direct development and test the mod. OpenAI Codex (Astra) wrote substantial parts of the new code, interface and automated tests. I used AI tools for some menu artwork and ChatGPT to help write this page. The original HITMAN Co-op credits Claude by Anthropic.

**License**

Crystal Maze modified HITMAN Co-op 0.15.0 for World of Cooperation in December 2026. The modified code is available under the [GNU GPL v3.0 or later](LICENSE), without warranty. See the [dated modification notices](NOTICE.txt), [original credits](CREDITS.md) and [source history](SOURCE_HISTORY.md).

World of Cooperation is an unofficial fan project. IO Interactive does not sponsor or endorse it. HITMAN and all third-party assets belong to their respective owners.

[Back to top](#top)
