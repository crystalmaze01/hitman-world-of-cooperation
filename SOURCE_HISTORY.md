# Source comparison for World of Cooperation

This historical comparison covers an internal development snapshot (revision 74). It is not a measurement of the public pre-release.

The reference is HITMAN Co-op 0.15.0 by Jordan Rodrigues at Git revision dff79c0cadcce8630c527d85953c3ad7db99cc59. Crystal Maze maintains World of Cooperation. The published source contains upstream code.

Of 62 original core and plugin paths, 20 match in full after CRLF normalization. 29 more have a matching run in that snapshot. For 13 paths this check found no such run.

A run consists of 12 consecutive equal lines after trimming outer whitespace and skipping blank lines, brace-only lines, lines starting with //, /*, *, # and lines containing only semicolons or braces. This mechanical filter is not a language parser. Ranges include intervening skipped lines. The scan includes new destination files under core/include, core/src and plugin/Src. It excludes tests, the relay, tools, resources and build files. A match can include boilerplate. Missing matches do not establish independent authorship. These counts do not measure ownership.

| Original path | Comparison | Original lines | Example in this release |
| --- | --- | --- | --- |
| core/include/coop/Bytes.h | No run found | — | — |
| core/include/coop/Connection.h | Matching run | 21–40 | core/include/coop/Connection.h L23–42 |
| core/include/coop/GameEvents.h | Matching run | 8–34 | core/include/coop/GameEvents.h L8–34 |
| core/include/coop/Interpolation.h | No run found | — | — |
| core/include/coop/Log.h | No run found | — | — |
| core/include/coop/Math.h | Matching run | 8–27 | core/include/coop/Math.h L8–27 |
| core/include/coop/Protocol.h | Matching run | 29–42 | core/include/coop/Protocol.h L58–71 |
| core/include/coop/RelaySocket.h | No run found | — | — |
| core/include/coop/Session.h | Matching run | 46–68 | core/include/coop/Session.h L95–117 |
| core/include/coop/Socket.h | No run found | — | — |
| core/src/Connection.cpp | Matching run | 14–31 | core/src/Connection.cpp L17–34 |
| core/src/GameEvents.cpp | Matching run | 7–26 | core/src/GameEvents.cpp L7–26 |
| core/src/Interpolation.cpp | No run found | — | — |
| core/src/Protocol.cpp | Matching run | 10–22 | core/src/Protocol.cpp L11–23 |
| core/src/RelaySocket.cpp | No run found | — | — |
| core/src/Session.cpp | Matching run | 27–45 | core/src/Session.cpp L61–79 |
| core/src/Socket.cpp | No run found | — | — |
| plugin/Src/BlackBox.cpp | Identical | Whole file | plugin/Src/BlackBox.cpp |
| plugin/Src/BlackBox.h | Identical | Whole file | plugin/Src/BlackBox.h |
| plugin/Src/BoneProbe.cpp | Identical | Whole file | plugin/Src/BoneProbe.cpp |
| plugin/Src/BoneProbe.h | Identical | Whole file | plugin/Src/BoneProbe.h |
| plugin/Src/CoopText.h | No run found | — | — |
| plugin/Src/CrashGuards.cpp | Matching run | 18–37 | plugin/Src/CrashGuards.cpp L21–40 |
| plugin/Src/CrashGuards.h | Matching run | 23–49 | plugin/Src/CrashGuards.h L31–57 |
| plugin/Src/CrashTrace.cpp | Matching run | 26–44 | plugin/Src/CrashTrace.cpp L30–48 |
| plugin/Src/CrashTrace.h | No run found | — | — |
| plugin/Src/GamePause.cpp | Matching run | 16–32 | plugin/Src/GamePause.cpp L18–34 |
| plugin/Src/GamePause.h | No run found | — | — |
| plugin/Src/GameTweaks.cpp | Identical | Whole file | plugin/Src/GameTweaks.cpp |
| plugin/Src/GameTweaks.h | Identical | Whole file | plugin/Src/GameTweaks.h |
| plugin/Src/HitmanCoop.cpp | Matching run | 48–66 | plugin/Src/HitmanCoop.cpp L54–72 |
| plugin/Src/HitmanCoop.h | Matching run | 78–94 | plugin/Src/HitmanCoop.h L90–106 |
| plugin/Src/HitmanCoopUi.cpp | Matching run | 33–55 | plugin/Src/HitmanCoopUi.cpp L43–65 |
| plugin/Src/Hotkeys.cpp | Matching run | 13–24 | plugin/Src/Hotkeys.cpp L14–25 |
| plugin/Src/Hotkeys.h | Matching run | 10–26 | plugin/Src/Hotkeys.h L10–26 |
| plugin/Src/LegacySdk.h | Identical | Whole file | plugin/Src/LegacySdk.h |
| plugin/Src/Log.cpp | Identical | Whole file | plugin/Src/Log.cpp |
| plugin/Src/Log.h | Identical | Whole file | plugin/Src/Log.h |
| plugin/Src/OnlineWatch.cpp | Identical | Whole file | plugin/Src/OnlineWatch.cpp |
| plugin/Src/OnlineWatch.h | Identical | Whole file | plugin/Src/OnlineWatch.h |
| plugin/Src/PartnerPuppet.cpp | Matching run | 25–40 | plugin/Src/PartnerPuppet.cpp L25–40 |
| plugin/Src/PartnerPuppet.h | Matching run | 30–52 | plugin/Src/PartnerPuppet.h L38–60 |
| plugin/Src/PoseHook.cpp | Matching run | 15–32 | plugin/Src/PoseHook.cpp L15–32 |
| plugin/Src/PoseHook.h | No run found | — | — |
| plugin/Src/RigScan.cpp | Identical | Whole file | plugin/Src/RigScan.cpp |
| plugin/Src/RigScan.h | Identical | Whole file | plugin/Src/RigScan.h |
| plugin/Src/SdkCompat.h | Identical | Whole file | plugin/Src/SdkCompat.h |
| plugin/Src/SdkWorld.cpp | Matching run | 72–92 | plugin/Src/SdkWorld.cpp L100–120 |
| plugin/Src/SdkWorld.h | Matching run | 90–109 | plugin/Src/SdkWorld.h L219–238 |
| plugin/Src/SteamLink.cpp | Matching run | 20–38 | plugin/Src/SteamLink.cpp L21–39 |
| plugin/Src/SteamLink.h | Identical | Whole file | plugin/Src/SteamLink.h |
| plugin/Src/TestChannel.cpp | Identical | Whole file | plugin/Src/TestChannel.cpp |
| plugin/Src/TestChannel.h | Identical | Whole file | plugin/Src/TestChannel.h |
| plugin/Src/TypeDump.cpp | Identical | Whole file | plugin/Src/TypeDump.cpp |
| plugin/Src/TypeDump.h | Identical | Whole file | plugin/Src/TypeDump.h |
| plugin/Src/UiKit.cpp | Matching run | 62–77 | plugin/Src/UiKit.cpp L109–124 |
| plugin/Src/UiKit.h | Matching run | 33–57 | plugin/Src/UiKit.h L38–62 |
| plugin/Src/UpdateKey.h | Identical | Whole file | plugin/Src/UpdateKey.h |
| plugin/Src/Updater.cpp | Matching run | 225–239 | plugin/Src/Updater.cpp L11–25 |
| plugin/Src/Updater.h | No run found | — | — |
| plugin/Src/WorldScript.cpp | Matching run | 57–75 | plugin/Src/WorldScript.cpp L68–86 |
| plugin/Src/WorldScript.h | Matching run | 35–53 | plugin/Src/WorldScript.h L37–55 |
