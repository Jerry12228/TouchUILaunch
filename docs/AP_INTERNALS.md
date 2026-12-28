# Azur Promilia internals

`--AP --game <AzurPromilia.exe>` by default starts a new Windows client with the
game's own Android UI path, repairs DXT5 dynamic-atlas alignment in process
memory, and loads the shared scene selector before the main thread runs. The
implementation follows the working
[azur-promilia-touch-launcher](https://github.com/tignioj/azur-promilia-touch-launcher)
logic: launch arguments plus a runtime atlas patch. That reference repository
declares no license; this project reimplements the behavior in the existing
launcher rather than shipping the C# tool.

## Launch path

1. Reject an already-running `AzurPromilia.exe`. Default Android UI needs the
   shared DLL. `--ap-atlas-only` and `--ap-pc-touch` do not.
2. Elevate if needed, acquire the AP launch mutex and recheck.
3. Append the optional extra arguments to the selected plan.
4. For default Android UI, start the client suspended, map `TouchUILaunch.dll`,
   then resume. Use `-start=azurpromilia_launcher -clientPlatform=android`,
   wait up to 180 seconds for GameAssembly, verify atlas alignment, wait for
   scene-selector Ready, and release child ownership.
5. For `--ap-atlas-only`, start normally with the same Android arguments,
   apply the atlas patch, and skip the scene selector.
6. For `--ap-pc-touch`, use `-start=azurpromilia_launcher -inputMode=touch`.
   Release ownership immediately after creation. This path makes no changes
   to the game's memory or installed files.

TC 1.0.0.18 accepts a runtime input mode independently of the UI platform.
The native UI comparison relies on that separation. The client can still
choose PC mode for individual input handlers. Check touch, camera and joystick
availability in the game. The launcher can only confirm the arguments.
A manual check on TC 1.0.0.18 confirmed the PC layout and touch selection in
formation. Formation stayed open for 41.301 seconds and returned to the world.
Sign-in opened twice. Separate character animation errors did not close formation.
This confirms neither Android HUD scene compatibility nor party persistence.
The two options are exclusive. The native UI option also rejects platform
or input overrides from the extra arguments.

## Atlas patch

Mobile layout configures the dynamic atlas as 252×252 with 6-pixel padding.
The Windows client stores that atlas as DXT5, whose copies must stay 4-pixel
aligned. The patch rewrites the matching instruction immediates to 256 and 4:

```text
C7 40 20 FC 00 00 00   -> 00 01 00 00
C7 41 24 06 00 00 00   -> 04
```

The RIP-relative displacement in the intervening `mov rax, [rip+disp32]` is
ignored. The loaded `GameAssembly.dll` is scanned for this signature and
exactly one match is required. The site RVA is not hardcoded. An already
patched 256/4 site is accepted. Missing or ambiguous evidence fails without
writing.

On the preserved TC `1.0.0.18` sample (`GameAssembly.dll` SHA-256
`30eba66df7a4771f7daf4f432bda487901c26f461ed25e516486d5416b798b30`), a
read-only file scan finds one signature hit at RVA `0x5EFFBA2`, inside
`DynamicAtlasManager.Initialize` (`0x5EFFAB0`). That file scan is not a
live-process patch.

The launcher patches only the owned child. It does not attach to a later
replacement PID if the client restarts itself.

## Formation and sign-in experiment

The TC 1.0.0.18 Android UI requested two missing Mobile locations. R2
stopped three times after atlas verification because the scene DLL was
absent from the module list. The launcher cleaned up its newly started child.
R3 dropped that startup dependency so the Android HUD could still launch.
The 2026-12-28 catalog check found both matching Standlone prefabs in the
active package. Default `--AP` now maps the selector before the game main
thread runs. `--ap-atlas-only` keeps the R3 Android HUD path without that
DLL. The native UI comparison can use the client's normal PC scenes.

The [AP worker](../games/ap/src/payload.cpp) requires the exclusive AP
Log/Ready/Failed event set and the expected executable. It waits for
GameAssembly if the DLL was mapped before the main thread ran. The payload
and GameAssembly stay resident. A temporary timer runs initialization on the
Unity window thread once it is attached to IL2CPP. The [metadata resolver](../games/ap/include/ap_metadata.hpp)
requires unique static signatures from AzurPrecompile and AzurShell.
An unsupported contract fails before Ready. The timer stops after setup.
Ready only means the selector is installed. A 2026-12-28 TC 1.0.0.18 check
on the Android HUD loaded the selector before the main thread ran. Formation
stayed open for 10.111 seconds and returned. Sign-in opened from the activity
page and showed the character scene. The selector used the matching Standlone
prefabs. The user confirmed the fix passed. Streaming and party persistence
were not part of that check.

The worker uses bundled MinHook on `Lens.Framework.AzurAssets.ConvertLangLocation`.
Both the string validity check and the subsequent asset load call this method.
Keep the original conversion and notification exactly once per call. Apply
the [selection policy](../games/ap/include/ap_uiscene.hpp) only on the
attached window thread, for unchanged locations in mobile UI mode.
Nested conversions and other threads pass through. The two exact prefab
paths accept the optional `Assets/ResourcesAssets/` prefix.

Use `GetLocationPackage` on the already converted path to query the active
package list. Calling `HasAsset` here would re-enter language conversion.
Only a missing Mobile package followed by a valid matching Standlone
package selects the new string. Keep the spelling `Standlone`. An exception
or a second miss leaves the original path intact. The component retains no
managed strings or package results and starts no loads. The game owns pool
keys, operation keys, completion callbacks and release.

For live tests, check `logs/launcher-*.log` for the requested mode and the
corresponding `PersistentDataPath/Log/MJLog_*.log` for `pageFormationMain`,
`pageActivityNDaySign` and `Program/UIScene/` failures. A clean startup log
without a page opening provides no evidence of page behavior.

## Evidence boundary

Owned fixtures cover CLI identity, signature matching, relocated unique
matches, ambiguity rejection, and the 252/6 to 256/4 rewrite. A private
test host loads the production DLL against synthetic IL2CPP exports and
checks repeated selection, language changes, missing packages, exceptions,
re-entry, background calls and ambiguous metadata. The 2026-12-28 Android HUD
check confirmed formation and sign-in scene display. Party persistence and
streaming remain separate.
