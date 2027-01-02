# Game support and launch behavior

The [launcher](../launcher/src/launcher.cpp) and
[registry](../launcher/include/game.hpp) define the current command interface.
These paths describe implemented behavior, not a guarantee for every current
or future client build. Validation scope is defined in [Testing](TESTING.md).

## Game selection

| Flag | Accepted executable filename, case-insensitive | Explicit `--game` | Implementation |
| --- | --- | --- | --- |
| `--GI` | `YuanShen.exe` or `GenshinImpact.exe` | Required | Signature discovery; suspended startup, UI/input selection and joystick setup |
| `--SR` | `StarRail.exe` | Required | Suspended startup and periodic UI-state writer |
| `--ZZZ` | `ZenlessZoneZero.exe` | Optional | Normal startup, injected DLL, memory discovery, Windows touch bridge |
| `--WW` | `Client-Win64-Shipping.exe` | Required | Normal startup with Android cloud UI arguments |
| `--NTE` | `HTGame.exe` | Required | Official relay or independent CN/Global SDK login host with early shared DLL load by default; optional `--nte-no-inject` uses cloud touch UI (`-osType=11 -cloudgame=1` for CN, `-cloudgame=1` for Global) + temporary read-only `Engine.ini` restored on exit |
| `--EF` | `Endfield.exe` | Required | Verified official parent, early shared DLL, runtime IL2CPP Touch selection and independent UI pointers |
| `--AK` | `Arknights.exe` | Required | Early shared DLL, live IL2CPP UI predicate, unique `IsPCMode` signature cross-check, and Windows multitouch bridge |
| `--PP` | `PetitPlanet.exe` | Required | Experimental: custom API table, zero-MinHook IL2CPP reflection for TouchScreen mode, `OldInput.multiTouchEnabled`, and `EventSystem.current` independent UI pointers; two-finger touch and 1-hour CN run confirmed, residual camera wobble deferred |
| `--AP` | `AzurPromilia.exe` | Required | Android HUD with DXT5 alignment and formation/sign-in scene selection |
| `--IN` | `X6Game-Win64-Shipping.exe` | Required | Official `xstarter.exe -skiplauncher` relay, zero-RVA UE5.4 `UFunction::Func` slot hooks, Lua 5.4 selective platform routing, and touch input/camera mode selection |
| `--WWM` | `wwm.exe` or `yysls.exe` | Required | Zero-injection temporary `ntunisdk.cfg` beside `NtUniSdkBase.dll` for `IS_CLOUD_GAME_X_MOBILE` touch UI; waits for game exit to clean up |

Choose exactly one game; duplicate selectors, even for the same game, are
rejected. The file must exist and its filename must match the selected family.
Paths containing spaces or non-ASCII characters are supported by the Unicode
launcher and must be quoted as one argument.

ZZZ's implicit search is a development convenience. The launcher derives a
base directory two levels above its own executable directory and tries:

1. `Client/3.2/ZenlessZoneZero.exe`.
2. `Client/ZenlessZoneZero Game/ZenlessZoneZero.exe`.
3. `ZenlessZoneZero Game/ZenlessZoneZero.exe`.

This is not an installation registry scan or a requirement that the standalone
repository contain those directories. Prefer explicit `--game` in reproducible
commands and distribution instructions.

## CLI contract

| Option | Behavior |
| --- | --- |
| `--game <exe>` | Canonicalize the selected executable path; duplicate occurrences are rejected |
| `--extra <arguments>` | Append one raw argument string to the selected game; duplicate occurrences are rejected |
| `--nte-official` | NTE only: select the official launcher instead of the default independent SDK host |
| `--nte-direct` | Compatibility alias for default independent NTE login; conflicts with official options |
| `--nte-region <CN\|Global>` | NTE independent mode only: select installed SDK/login region; otherwise detect a unique region |
| `--nte-launcher <exe>` | NTE only: select official mode with an explicit launcher path; `--nte-official` otherwise searches near the game |
| `--nte-no-inject` | NTE only: optional zero-injection cloud touch UI + temporary read-only `Engine.ini` (skips `TouchUILaunch.dll`; keeps some keyboard prompts and keyboard/mouse-only actions) |
| `--ef-launcher <Games.exe>` | EF only: select the installed signed international/CN official launcher; otherwise detect under ProgramFiles |
| `--in-launcher <exe>` | IN only: override the auto-detected official entry (`xstarter.exe`, `launcher.exe`, or `InfinityNikki.exe`); defaults to latest versioned `xstarter.exe -skiplauncher` |
| `--log` | Enable console and launcher file diagnostics; also enable the ZZZ/NTE/EF/AK/PP/AP/IN payload log |
| `--ZZZ --probe` | Read-only GameAssembly file diagnostic and payload-existence check; no launch, injection, or elevation |
| `--probe-auto` | Compatibility alias for `--probe`, restricted to ZZZ |
| `--help`, `-h` | Print usage without requiring a game or elevation |

Only one probe action is allowed. Probe with GI/SR/WW/NTE/EF/AK/PP/AP/IN/WWM is rejected. Unknown or
incomplete options fail. `--extra` consumes exactly one following launcher
argument without parsing its contents; quote that value when it contains spaces.
It is accepted by the read-only ZZZ probe but is not used because no game is
started. The WW arguments are supplied internally by its module before any
extra arguments.

`--status`, `--enable`, `--disable`, and `--pid` are unsupported. Internal
bridge enable/disable state does not expose corresponding public commands.
`--elevation-relaunch` is an internal loop-prevention marker, not a way to
bypass administrator checks or a recommended user option.

Without `--log`, normal launch and validation failures are silent on stdout and
stderr; help still prints. Caught launcher exceptions return `2`. Successful
help, probe, and launcher setup return `0`. Elevation can return Windows
cancellation or the elevated launcher's exit code. Consumers must check exit
status instead of inferring success from silence.

EF keeps the controller running after successful UI setup to retain its owned
official parent. It returns `0` after observing game exit; it does not forward
the game's exit code. Keep the controller alive for the full session.

The [CLI verifier](../launcher/tests/validate_cli.py) protects flag handling,
default silence, invalid combinations, family rejection, and WW fixture
behavior. Preserve its `ERROR:` diagnostic expectations when changing logs.

## Launch, elevation, and diagnostics

Before creating a game, the launcher rejects any already-running process with
an accepted filename in that family. This also covers another installation
path. It requests UAC once if needed, obtains a per-game named mutex, then
checks again. WW currently requires elevation too, despite using no injection.

[Elevation helpers](../common/windows/include/elevation.hpp) encode Windows
CRT arguments, preserve working directory and normalized game path, and
propagate the child exit code. Failure to obtain an elevated token after a
relaunch stops the operation rather than prompting indefinitely.

The launched game's working directory is its executable's directory.
Only the newly created process is owned for failure cleanup; an existing game
is neither attached to nor terminated. See
[process lifetime](ARCHITECTURE.md#launch-and-process-lifetime).

With logging enabled, files reside beside the executable/DLL under `logs/`:
`launcher-<launcher-pid>.log`, for ZZZ `touch-<game-pid>.log`, for NTE `nte-<game-pid>.log`, for EF `ef-<game-pid>.log`, for PP `pp-<game-pid>.log`, and for IN `in-<game-pid>.log` (plus `in-relay-<pid>.log`). Both AP modes use only the launcher log.
An elevated relaunch has a different launcher PID. The payload retains the
logging event after the launcher exits. See [Troubleshooting](TROUBLESHOOTING.md#collect-the-right-diagnostics).

For an intentional manual game session, use one applicable command below;
these are real launches, not automated documentation checks:

```powershell
./dist/TouchUILaunch.exe --GI --game 'C:/Games/GI/GenshinImpact.exe' --log
./dist/TouchUILaunch.exe --SR --game 'C:/Games/SR/StarRail.exe' --log
./dist/TouchUILaunch.exe --ZZZ --game 'C:/Games/ZZZ/ZenlessZoneZero.exe' --log
./dist/TouchUILaunch.exe --WW --game 'C:/Games/WW/Client/Binaries/Win64/Client-Win64-Shipping.exe' --log
./dist/TouchUILaunch.exe --EF --game 'C:/Games/Endfield/Endfield.exe' --log
./dist/TouchUILaunch.exe --GI --game 'C:/Games/GI/GenshinImpact.exe' --extra '-screen-width 1920 -screen-height 1080' --log
```

## GI and SR initialization

### GI

The active GI entry uses [signature discovery and joystick setup](GI_TOUCH.md).
It discovers eleven or twelve instruction windows, depending on the validated
compiler shape, from the selected file and the owned
suspended EXE, selecting Mobile layout and TouchScreen input. The 360 DPI
baseline and touchscreen caption remain; joystick diameter/travel match 0.2.0
and gesture delta/pinch increments remain unmodified.
Missing or ambiguous evidence fails without a fixed-address fallback. No hash
allowlist selects versions, but only the supplied 7.1 file has been checked.
The existing Unity input path is used. Latest streaming behavior needs manual
acceptance, as described in the GI evidence chapter.

### SR

SR explicitly loads `GameAssembly.dll` beside the game executable, captures
the loaded image, and resolves a writable UI-state location. Its resolver
supports three signature variants and requires exactly one match across them;
the matching original instruction writes state `3`.

The installed [SR worker](../games/sr/src/sr_stubs.asm) writes state `2` every
500 ms. Setup waits for its `started` flag before resuming the main thread.
`SrContext` has `target`, `sleep`, `stop`, and `started` fields shared with MASM.
The internal stop flag is not exposed as a user command. Worker startup is
evidence of installation, not visible UI or touch behavior.

The adaptation's provenance and excluded upstream features are documented in
[third_party/gi_sr](../third_party/gi_sr/README.md). Neither GI nor SR receives
ZZZ's Windows multitouch bridge through these paths. Test their actual input
behavior separately rather than promising ZZZ-equivalent touch handling.

## WW launch

[ww_launch.hpp](../games/ww/include/ww_launch.hpp) supplies exactly
`-CloudGame -CloudGamePlatform=Android`. The launcher appends the optional
`--extra` string after those flags, starts WW normally, and releases its child
immediately. This path has no suspended initialization, memory patch, or
payload dependency.

## WWM launch

[wwm_launch.hpp](../games/wwm/include/wwm_launch.hpp) validates `NtUniSdkBase.dll`
beside `wwm.exe` / `yysls.exe` (and mirrors any sibling `BinPatch` directory),
preserves existing UniSDK properties such as `"EB":"1"` from `ntunisdk_config`,
stages a temporary `ntunisdk.cfg` with `"CLOUD_GAME_CLIENT_PLATFORM":"ad"` and
zero-notch `CLOUD_GAME_CLIENT_DEVICE_INFO`, starts the game normally without DLL
injection or payload dependency, and waits for game exit (or console close) to
remove or restore `ntunisdk.cfg`. See [WWM internals](WWM_INTERNALS.md).

## AP launch

[ap_launch.hpp](../games/ap/include/ap_launch.hpp) supplies the launch plan.
`--AP` uses Android UI arguments, maps the shared scene selector
before the main thread runs, and corrects the mobile dynamic atlas for DXT5
alignment. The TC 1.0.0.18 client reported missing mobile scenes for
formation and sign-in. Default launch now selects the matching Standlone
prefab when the Mobile location is absent and the Standlone location is valid.
A 2026-12-28 Android HUD check kept formation open and displayed the sign-in
scene. The user confirmed that fix. Extra arguments are appended after the
Android UI flags. Exit the game before launching again. See
[AP internals](AP_INTERNALS.md) for acceptance criteria.

## EF touch UI selection

A [button layout editor capability](EF_INTERNALS.md#hud-button-layout-customization)
also evaluates the game's existing setting path through scoped rule evaluation.
It needs no extra option. Static/fixture verification is complete for the
investigated 1.5 contracts. The user confirmed development-session testing
passed on 2026-12-05; the exact tested client/input source was not specified.
Version 1.7 has not been analyzed, and the final release archives have not
received separate live-game acceptance.

User setup: [English](../README.md#notes) /
[简体中文](../README.zh-CN.md#注意). Both package editions use the
shared EXE/DLL; no NTE login host is required. The installed official launcher
must already exist; TouchUILaunch does not install/update the game.

`--EF --game <Endfield.exe>` verifies the installed international or CN official launcher and
creates an owned suspended official parent. A new suspended game uses that
parent's Windows process attribute. The shared DLL loads before main resumes;
its window-thread timer later resolves the Touch enum, real input field and
`ChangeInputType` through IL2CPP. It raises normal game UI notifications,
checks real state every 250 ms and guards later input-switch requests.

Ready means state readback succeeded; the launcher allows 120 seconds for
GameAssembly and a fresh 120 seconds for UI. The controller then remains
running until game exit to retain the official parent. `--ef-launcher` selects
Games.exe for a custom installation or to choose a region when both are installed.
Discovery checks `%ProgramFiles%/GRYPHLINK` first, then
`%ProgramFiles%/Hypergryph Launcher`, with numeric version folders in each.
The parent is x64, signed and verified as a `GRYPHLINK` or `鹰角启动器` product;
existing launchers are not attached to or terminated.

Native touch uses independent UI pointer records, without mouse emulation.
Basic UI/movement/camera/team switching is user-accepted. The pointer policy
addresses the intermittent menu/story tap issue, which the user confirmed
resolved on 2026-11-29; see [live acceptance](EF_INTERNALS.md#live-acceptance--2026-11-29).
Touch input must reach the native backend; EF does not use the ZZZ conversion
bridge. The pointer capability can degrade independently while layout still
reaches Ready. There is no public per-feature switch, attach or reload command.
Implementation, evidence and diagnostics: [EF internals](EF_INTERNALS.md),
[readiness markers](EF_INTERNALS.md#readiness-and-fallback) and
[manual retest](EF_INTERNALS.md#manual-retest).

## ZZZ launch and probe

For launch, the EXE waits up to roughly 120 seconds for the new child's
GameAssembly module, checks process identity and unexpected payload presence,
and injects the adjacent DLL through `LoadLibraryW`. It verifies the actual
loaded module path instead of treating a truncated thread exit code as a
64-bit module handle. A loader wait timeout retains its remote argument buffer.

The launcher then looks for the payload startup event for roughly 20 seconds.
The worker creates that event before discovery and hook installation. After
the event appears, initialization continues asynchronously inside the game.
See [ZZZ lifecycle](ZZZ_INTERNALS.md#initialization-and-readiness).

For a read-only file diagnostic with an explicit installed/supplied game path:

```powershell
./dist/TouchUILaunch.exe --ZZZ --probe --game 'C:/Games/ZZZ/ZenlessZoneZero.exe' --log
```

Probe maps the neighboring `GameAssembly.dll` as data, computes SHA-256, runs
automatic discovery, and checks that the adjacent payload exists. `--log`
controls output, including the JSON result; the probe computes the diagnostic
hash even without logging. It does not select by hash, start the game, or
establish runtime compatibility.

## NTE launch and independent login

`--NTE --nte-official --game <HTGame.exe>` starts a new owned official launcher and loads the
adjacent `TouchUILaunch.dll` as a process-creation bridge before resuming it.
Exit existing official launchers first, then click Start in the newly opened
launcher within five minutes. The bridge propagates through known official
launcher children and loads the game DLL before its main thread resumes.
`--nte-launcher <exe>` selects an explicit x64 official launcher if ancestor
search cannot find it. It is accepted with `--NTE` only. NTE's `--extra` is
passed to that official launcher; its internal game arguments are preserved.
CN auto-discovery prefers the installed `NTELauncher.exe` bootstrap. The relay
also follows known regional updater executables inside this installation,
covering bootstrap/update/game-launcher handoffs before the exact selected game.

The game worker then waits for `UnrealWindow` (120 seconds) and live reflection
initialization (30 seconds). Only UI Ready releases the newly created tree.
Failure, timeout or controller closure terminates that owned launcher/game tree.
A transferred owned creation handle reports early game exit status; no attach
to a discovered game or launcher PID is used. Original caller-requested child
suspension is preserved. Module full-path verification and startup handshakes
are required; a nonzero loader thread exit code never proves success.

By default, `--NTE --game <HTGame.exe>` starts the bundled independent
SDK host suspended and installs the creation relay there. The host supplies
regional SDK context and authenticates through the publisher service; its
creation-owned game receives the touch DLL before main. `--nte-region CN` and
`--nte-region Global` select separate protocols/configuration. Auto-detection
requires exactly one installed region. Keep the matching installed SDK files
and the complete bundled host folder. The host remains alive for game session
callbacks after native UI initialization completes. Login/world acceptance is
separate from UI Ready. See [NTE internals](NTE_INTERNALS.md#independent-sdk-login-host)
for profile coverage and current live results. `--nte-direct` remains an alias
for the default. An explicit `--nte-launcher` also selects the official route;
its mode conflicts with `--nte-region` and `--nte-direct`.

HD content may live under `hd/Client` with the regional SDK one level above
`hd`. Independent login preserves the exact `--game` executable and uses its
own `Client` working directory. SDK profile checks remain separate from this
layout detection. Unknown SDK pairs require the explicit official route.

CN 1.6.6 HD official-relay startup, mobile UI selection and basic touch were
user-confirmed on 2026-12-23. This session retained native paging after optional
discovery failed. For the later issue #8 touch-button test and the confirmed
r5 PC prompt retest, see [Nitsa swing HUD](NTE_INTERNALS.md#nitsa-swing-hud).

The payload captures the main module once, resolves UE registrations and code
relationships, waits up to 30 seconds for live reflection caches, and installs
mobile bool and navigation callbacks. The supplied Global entry uses aligned
atomic publication; the supplied CN entry uses a validated saved-register
MinHook detour. The 2026-11-27 live acceptance covers CN independent login,
world entry and basic touch, Global official-relay HUD/basic controls, and Global
independent login. Exact evidence levels and remaining manual cases are listed
in [NTE internals](NTE_INTERNALS.md#accepted-live-scenarios--2026-11-27).

NTE touch corrections also run without `--log`: duplicate-mouse filtering
preserves native touch fallback, and phone paging retains native drag/capture
handling. Logging adds bounded input diagnostics. CN native touch over Moonlight
and Sunshine confirmed combat/map/settings click and slider improvements.
The first swipe after opening the phone still fails, and settings-list dragging
still scrolls too far. See [known touch limitations](NTE_INTERNALS.md#known-touch-limitations)
for the exact acceptance scope; these defects remain in 0.3.1.

## Arknights UI and input

Arknights uses `--AK --game <Arknights.exe>` and requires the adjacent shared
payload. Its newly created process receives the DLL while suspended. The payload
resolves `Torappu.DeviceInfoUtil.IsPCMode` and the Unity input contracts on the
attached window thread, verifies the mobile predicate, and then signals Ready.
This confirms hook installation and input ABI; visual UI/gameplay acceptance is
separate. The user confirmed live testing passed for PC 37.7.41 on 2026-11-29;
the successful log also records Ready and touch delivery. See
[AK internals](AK_INTERNALS.md) for the preserved non-UI calls, touch source
policy, the recorded acceptance scope, and device-specific retest cases.

## Petit Planet experiment

`--PP --game <PetitPlanet.exe> --log` preloads the shared DLL into a new
suspended game, then uses pure IL2CPP reflection on the attached Unity window
thread—with zero MinHook code patches in `GameAssembly.dll`—to switch control
mode to `TouchScreen`, enable `OldInput.multiTouchEnabled`, and set
`InputSystemUIInputModule.pointerBehavior` to `AllPointersAsIs` via
`EventSystem.current`. Ready requires verified `TouchScreen` control/UI mode
and `multiTouchEnabled` readback; post-Ready polling re-applies
`AllPointersAsIs` after scene reloads and repairs mode drift without retaining
managed pointers. Failure/timeout cleans only the newly created child. No
existing process is attached to. Native touch delivery, touch assets and
visible layouts require manual acceptance; no PP touch-conversion bridge is
installed. On 2026-12-31, a CN live run confirmed working two-finger movement
and camera control past one hour without the earlier inline-hook disconnects.
Residual camera wobble appears similar with mouse and touch; further
investigation is deferred at the user's request. See [PP internals](PP_INTERNALS.md).

## IN launch

`--IN --game <X6Game-Win64-Shipping.exe>` launches newly created Infinity Nikki
through the official `xstarter.exe -skiplauncher` entry (no visible official
launcher window; overridable via `--in-launcher <exe>` when a visible
`launcher.exe` or explicit `InfinityNikki.exe` entry is needed). Exit existing
Infinity Nikki game and launcher processes first.

The owned `CreateProcessW` relay follows only matching official bridge/game
children and loads `TouchUILaunch.dll` into `X6Game-Win64-Shipping.exe` before
its main thread resumes. The payload discovers UE 5.4 `GObjects`, `FNamePool`,
and `UFunction::Func` (`+0xD8`) slots dynamically with zero hardcoded RVAs and
zero inline `.text` writes, routes `GameplayStatics.GetPlatformName` per Lua
5.4 caller stack (`GameAdapter`, `BP_PaperMultiPlatformManager`, `X6GameLauncher`,
UI/HUD/Input/Mobile Settings -> `"Android"`; `PaperSDK`, `HotUpdate`, `SysLogin`,
downloads, PC display settings, and character clothing loaders -> `"Windows"`),
preserves `GetPlatformNameInEditorPreviewAndRuntime` for PC 3D lighting, and
switches input/camera getters to `TouchScreen` / `Mobile`. See
[IN internals](IN_INTERNALS.md).

## Adding or changing game support

1. Define the requested launch behavior and executable identity. Update
   `game::Kind`, its descriptor registry, selection/validation messages, and
   help when introducing a new game.
2. Place signatures, arguments, and initialization semantics in the game
   module. Add the adapter and required CMake target/include/link wiring.
   Audit the launcher's current branches explicitly: an unhandled kind must
   not accidentally fall through to ZZZ setup or a GI/SR helper branch.
3. Define creation mode, setup success, and failure ownership. Preserve
   family-level running checks, UAC forwarding, and child cleanup.
4. Add owned fixtures for positive behavior and failures. Update CLI cases,
   registration, and packaging checks where affected. Add external samples
   separately if signatures need regression evidence.
5. Update both user READMEs, this chapter, architecture routing, and test
   guidance. Report real-game acceptance independently of automated coverage.

A new ZZZ client sample normally calls for discovery/evidence work rather than
a new game selector or a production version table. See
[version adaptation](ZZZ_INTERNALS.md#evidence-and-version-adaptation).
