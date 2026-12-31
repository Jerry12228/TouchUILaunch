# Testing and acceptance evidence

Run commands from the repository root in PowerShell. The primary entry point
is [test.ps1](../scripts/test.ps1), which verifies existing artifacts. Use
[full.ps1](../scripts/full.ps1) when they need building and packaging first.
See [Development](DEVELOPMENT.md) for toolchain requirements and directory
options.

## Evidence levels

| Evidence | What it supports | What it does not establish |
| --- | --- | --- |
| Source review / command enumeration | Current interfaces and registered checks | Successful compilation or test execution |
| Build and install | The selected configuration compiles/links and produces artifacts | Correct runtime or input behavior |
| Owned fixture tests | Logic, ABI, lifecycle, and rejection behavior exercised by those fixtures | Compatibility with a real game installation |
| External file / simulated loaded sample checks | Resolver agreement with a specific preserved input and test oracle | Injection, live hotfix state, physical input, or gameplay |
| Manual game session | Observed behavior for the recorded game build, hardware, and scenario | All versions, devices, or streaming clients |

Report each level separately. The default suite deliberately needs no game
binaries, and passing it is not a real-game compatibility claim. Sample version
names refer to recorded evidence, not a production allowlist.

## Default verification

From a fresh checkout with the required toolchain:

```powershell
./scripts/full.ps1
```

For a previously built and installed tree:

```powershell
./scripts/test.ps1
```

Exit supported games and NTE login/official hosts before the complete suite.
The CLI checks use owned fixture executable names and assert validation-stage
errors. A real game already running can correctly trigger the earlier
already-running guard instead, invalidating those test preconditions. The suite
does not terminate that game to make the checks pass.

The verification script performs these steps:

1. Check the build directory, built launcher, and packaged EXE/DLL exist.
2. Run `generate_profiles.py --check` without modifying generated source.
3. Validate explicit external-sample options; external inputs are supplied by
   the caller, not discovered automatically in a parent workspace.
4. Run CTest against the selected build tree in Release configuration.
5. Compare GI signature discovery against the 7.1 IDA oracles if `-GiSample` was supplied.
6. Run Python CLI checks against the built launcher.
7. Check source boundaries and packaged imports/fingerprint strings, writing
   `memory-boundary.json` in the selected dist directory.

There are twenty-seven default CTest registrations in
[CMakeLists.txt](../CMakeLists.txt):

| CTest name | Executable | Main coverage |
| --- | --- | --- |
| `ButtonLayout` | `ButtonLayoutTests` | Relocated equality-return and branched warm/cold gate fixtures, unchanged shortcut/device state and UI guards, stale/ambiguous rejection, full live evidence checks, partial-install rollback, injected protection/flush failures and competing-owner preservation |
| `GITouch` | `GITouchTests` | Relocated GI discovery/fields, rejected conflicts, x64 UI/joystick execution and unchanged gesture deltas, protection, helper lifetime and owned suspended child cleanup |
| `MobileUI` | `MobileUITests` | Retained legacy GI/SR resolver variants, matching conflicts, assembly behavior on owned fixtures, suspended startup, remote loading, child ownership, extra-argument quoting, WW argument order/cwd |
| `TouchState` | `TouchStateTests` | Contact phases, multitouch, stable frame snapshots, Y conversion, deltas, recycled IDs, quick taps, ten-contact limit |
| `TouchBridge31` | `TouchBridgeTests 3.1` | Production bridge functions against owned window, callbacks, and 3.1 oracle layout |
| `TouchBridge32` | `TouchBridgeTests 3.2` | Same bridge harness with 3.2 oracle layout |
| `LauncherElevation` | `LauncherElevationTests` | Argument quoting, relaunch guard, cancellation/error propagation, owned argument round-trip child |
| `LauncherLog` | `LauncherLogTests` | Opt-in logs, default silence, Unicode paths, captured streams, restoration, error-dialog policy |
| `MemoryReader` | `MemoryReaderTests` | Raw offsets versus RVAs, cross-page reads, BSS slots, owned snapshots, module retention, invalid headers/protection rejection |
| `NTE` | `NteTests` | Synthetic UE registrations, owner and bool ABI validation, pending/ambiguous metadata, chained unwind, actual atomic and saved-register detours with concurrent callers, early buffer reuse and trampoline lifetime, ownership CAS, allocation/protection/cache failures; real payload worker failure handshake in the owned test process |
| `NTEInput` | `NteInputTests` | Named Slate/CVar discovery with a synthetic field offset; valid LOCK prefix traversal while ordinary matching remains strict; malformed/ambiguous/stale state rejection; read-only observation helper and filtering that preserves fallback; readonly storage rejection; owned-window thread handshake after a delayed message pump, and startup-window replacement; pager/list semantic discovery and original reply forwarding without diagnostics; scoped capture-query isolation, missing-start notification, geometry/offset metrics and later-owner preservation |
| `NTECitySkill` | `NteCitySkillTests` | Swing bridge ownership and bool forwarding, ordinary mobile behavior at both keyboard edges, touch press/release, scoped button and hint visibility, stale or ambiguous hint fallback, native input logging and last-error preservation |
| `NTERelay` | `NteRelayTests` | Real project DLL in owned fixture processes: two-level launcher propagation, mapping before main, requested suspension, normal resume, excluded children, original create failure, rejected DLL cleanup, inactive controller and transferred game handle; direct Game-role loading before main, forwarding the international entry map/profile flags before extras, inherited Unicode environment/SDK-path delivery, SDK discovery, and production direct-coordinator failure/cleanup |
| `LoaderDiagnostics` | `LoaderTests` | Direct loading before main with suspension preserved; full 64-bit module result, same-thread remote errors 126/193/1114, Unicode paths, rejected DLL initialization, and retained loader allocation after timeout, all in an owned test child |
| `PayloadDispatch` | `PayloadDispatchTests` | Verify exclusive ZZZ/NTE/EF/AK/PP/AP/IN worker startup in owned fixtures, including wrong processes, mixed or partial activation and quiet activation |
| `Endfield` | `EndfieldTests` | Fake IL2CPP metadata with a different Touch enum, strict method/field/entry contracts, pending initialization, rejected calls and managed exceptions, real field readback and drift repair, reentry/thread guards, actual MinHook argument forwarding, startup coordination and a worker-scheduled USER32 timer on an owned window thread |
| `EndfieldPointer` | `EndfieldPointerTests` | Independent enum/instance-field contracts, actual pre-route/Process detours, exact argument/result forwarding, multiple instances, pointer-record isolation model, failed readback, unattached thread, bounded logs, duplicate ownership and conflict preservation |
| `EndfieldButtonLayout` | `EndfieldButtonLayoutTests` | Exact HUD setting ID, Touch/window-thread scope, real gate/query hooks, nested scope and exception unwinding, unchanged other rules/items, failed queries/allocations/native access, partial-install ownership |
| `Arknights` | `ArknightsTests` | Synthetic live metadata and ABI/ambiguity rejection, optional missing gyro PC methods, unique/masked/duplicate `IsPCMode` signatures, actual UI/input detours, original PC callers, native input fallback, stable frame snapshots, dual contacts, source deduplication, quick taps and cancellation; shared dispatch and CLI suites also cover AK |
| `PetitPlanet` | `PetitPlanetTests` | Custom API getter, strict metadata, legacy control-mode/prefab hooks, readiness and rollback; details below |
| `PetitPlanetPointer` | `PetitPlanetPointerTests` | Legacy metadata-derived independent pointer policy, physical double contacts, virtual UI feedback filtering, real mouse forwarding, degradation and owned rollback |
| `PetitPlanetHookless` | `PetitPlanetHooklessTests` | Zero-MinHook pure IL2CPP reflection contract (linked without MinHook): TouchScreen/multiTouch switch, `EventSystem.current` -> `InputSystemUIInputModule.pointerBehavior` sync, scene-reload re-sync, drift repair, degradation and thread confinement |
| `AzurPromilia` | `AzurPromiliaTests` | AP identity, Android launch arguments, atlas matching and alignment, scene selection and launch events |
| `APSceneSelection`, `APSceneAmbiguity` | `APSceneHost` | Actual shared DLL with private synthetic GameAssembly and hidden window. Check scene decisions, original calls and ambiguous metadata rejection. Both test binaries stay under the build tree in `ap-fixture`. |
| `APLaunch` | `APLaunchTests` | Default Android launch maps the production DLL before resume, patches the atlas and waits for Ready. No game or elevation required. |
| `InfinityNikki` | `InTests` | CLI/registry checks, IN relay path classification, `xstarter.exe -skiplauncher` discovery, in-place UE `FString` rewrite, synthetic UE5.4 `GObjects`/`FNamePool`/`UFunction::Func` discovery and rollback, synthetic Lua 5.4 `CallInfo->Proto->TString` stack walking, and per-Lua-module platform routing policy |

`PetitPlanet` / `PetitPlanetTests` additionally covers the 236-slot custom API
getter, relocation and malformed-table rejection, strict synthetic metadata,
actual three-function detours, switch completion/readback, exceptions, drift,
thread/reentry guards, partial-install rollback and launch-event priority.
An owned DLL additionally exercises production API-table binding, early TLS
initialization, per-thread attachment, correct field-read versus write slots,
and fault-time diagnostics without loading a game binary.
`PetitPlanetHookless` / `PetitPlanetHooklessTests` validates the active
zero-MinHook reflection path used by `TouchUILaunch.dll` without linking
`MinHook`. PP touch UI, two-finger movement/camera control, and a 1-hour CN
live run without inline-hook disconnects were confirmed on 2026-12-31; residual
camera wobble remains deferred. Static sample validation is documented in
[PP internals](PP_INTERNALS.md#validation-and-manual-acceptance).

The AK 37.7.41 live test was confirmed passed by the user on 2026-11-29.
Runtime logs independently confirm Ready and touch-message delivery. Device,
streaming mode, and per-gesture results were not recorded; see
[AK acceptance](AK_INTERNALS.md#live-acceptance--2026-11-29).

`LoaderDiagnostics` deliberately writes a non-PE `invalid image.dll` and expects
Windows error 193. Its test processes set `SEM_FAILCRITICALERRORS` before child
creation/readiness so DLL failures return to the remote loader thread without
interactive Windows error dialogs. This is local to the synthetic test process
tree; production launcher/game error modes are not changed. Each expected
failure is printed before execution to identify a stalled step.

NTE layout fixtures cover legacy, HD and UHD paths, exact executable forwarding,
the selected content's working directory, and ambiguous/outside-layout rejection.
Pager fixtures cover an unsupported allocation contract returning no correction
plan while retaining the original callback slots. Installation errors remain
outside this optional-discovery boundary.
Separate-constructor pager fixtures use a different synthetic allocation and
reject invalid shared counts, object adjustment, control-table write and primary
vtable owner. Captured-module sample checks still perform no hook installation.
`NteCitySkillTests --sample <RVA-layout module>` checks the two Nitsa HUD
callers independently of the optional swing input observer. The read-only
check derives the core mobile predicate from the owner/exec registration even
if its entry was already detoured. Missing input metadata prints SKIP for the
observer. The sample check requires both the button and PC prompt matches.
For older captures without the character layout, use
`NteCitySkillTests --sample-no-hud <RVA-layout module>`. It requires a
successful core predicate lookup and a skipped HUD plan with a reason.
Neither check installs hooks or demonstrates live startup.
The relay also executes an owned four-stage CN bootstrap/updater/game-launcher/
game fixture, checks pre-main DLL mapping, verifies outside-installation
rejection for the new roles, and checks that qualified/excluded child paths
are logged without command-line arguments.

To inspect an installed login plan without starting vendor software, run
`NteRelayTests --plan <HTGame.exe> <package directory> CN` from the build's
Release directory. The package must include the login host. The host's
`--verify-installation <root> CN|Global [--game-executable <absolute HTGame.exe>]`
checks SDK files and the selected edition's resource version offline. Multiple
installed editions require an explicit selection. Both regions return 1 for
failed installation checks and 2 for usage errors. An unknown CN pair reports
`CnUnsupportedSdk`. Neither check proves real-game UI or authentication support.
`NteRelayTests --official-plan <HTGame.exe>` separately checks the installed
official executable and common installation root without creating a process.

Test sources: [GI discovery/joystick tests](../games/gi/tests/gi_touch_tests.cpp),
[process tests](../common/process/mobile_tests.cpp),
[touch state](../games/zzz/tests/touch_state_tests.cpp),
[bridge harness](../games/zzz/tests/bridge_test_body.inc),
[elevation](../common/windows/tests/elevation_tests.cpp),
[logging](../launcher/tests/launcher_log_tests.cpp), and
[memory reader](../games/zzz/tests/memory_tests.cpp).

The [NTE test kit](DEVELOPMENT.md#labelled-nte-city-skill-test-kit) defaults
to NitsaButton. The 2026-12-28 r5 character retest confirmed that the HP-side
L Shift icon stayed hidden and that swing press/release counts stayed paired,
with no error or crash reported. The optional Navigation comparison checks
forwarding separately. Window fixtures verify that keyboard messages produce
no trace records.

Bridge tests compile the production payload with `TOUCHUI_BRIDGE_TESTING=1`
into a separate object target. They exercise forwarding, source deduplication,
snapshot consistency, cancellation, native fallback, UI notifications and
owned restoration, registration, and stale compare/exchange rejection. They
do not start the full worker in an actual game or certify real event delivery
from a physical touchscreen.

`MobileUITestChild` is a fixture dependency, not a separate CTest registration.
`ProfileDiscoveryTests` is compiled by the default build but has no registered
default case; its tests need external samples.

Inspect registrations without executing tests:

```powershell
cmake --list-presets=all
ctest --preset windows-x64-release --show-only
python games/zzz/tools/generate_profiles.py --check
```

CTest enumeration requires an already configured build tree. Its output lists
tests; it does not mean those tests passed. After rebuilding, execute native
cases with `ctest --preset windows-x64-release`, or the complete script to also
cover CLI and packaged boundaries.

## External sample tests

NTE has an independent, optional read-only check of a recovered **RVA-layout
memory image**, not the packed on-disk EXE:

```powershell
./build/windows-x64-release/Release/NteTests.exe --sample 'C:/Samples/NTE/1.5.5/HTGame.module.memory.bin'
```

This compares static discovery against independent 1.5.5 IDA oracles kept only
in test code. It does not execute the image, recover heap UFunctions, or prove
visible UI/input. Default fixtures need no game files. See [NTE acceptance
cases](NTE_INTERNALS.md#manual-acceptance) before reporting real-game results.

External checks read game files as data. They do not execute or load the
supplied game binaries through the OS loader. The discovery fixtures simulate
loaded layouts using owned mappings and test buffers. Default process tests
can still create owned helper processes and execute project stubs; that is a
different operation from executing supplied game samples.

Prepare a separately supplied root with:

```text
C:/Samples/ZZZ/
  2.5/GameAssembly.dll
  2.6/GameAssembly.dll
  3.1/GameAssembly.dll
  3.2/GameAssembly.dll
```

Use a separate build and output tree to avoid confusing sample registration
with the normal default configuration:

```powershell
./scripts/full.ps1 -BuildDir build/windows-x64-samples -DistDir dist/samples -ZZZSampleRoot 'C:/Samples/ZZZ'
```

Add optional SR/GI checks when their inputs exist:

```powershell
./scripts/full.ps1 -BuildDir build/windows-x64-samples -DistDir dist/samples -ZZZSampleRoot 'C:/Samples/ZZZ' -SRSample 'C:/Samples/SR/GameAssembly.dll' -GiSample 'C:/Samples/GI/GenshinImpact.exe'
```

The optional GI oracle comparison requires the analyzed 7.1 EXE; see
[GI UI evidence](GI_TOUCH.md). Production does not use these oracle addresses.
For another EXE, use `GITouchTests --discover <exe>` for discovery acceptance
without the 7.1 oracle. Neither check establishes live touch compatibility.
The old `UserAssembly.dll` layout is not accepted by these checks.

For an explicit read-only button-layout check against a newly supplied module:

```powershell
./build/windows-x64-release/Release/ButtonLayoutTests.exe --sample 'C:/Samples/ZZZ/new/GameAssembly.dll'
```

This mode runs automatic discovery and validates each planned local edit without
loading or executing the sample, installing a patch, or writing game files. It
prints all primary/copied hardware checks and whether the edit is a comparison
or a same-target equality-branch replacement. It does not use an address/hash
oracle and does not establish runtime or streaming compatibility. Synthetic
fixtures, including cold-path execution and ownership faults, remain the default
CTest case; supplied game binaries must never be uploaded to CI.

CTest adds `ProfileDiscovery2.5`, `ProfileDiscovery2.6`,
`ProfileDiscovery3.1`, and `ProfileDiscovery3.2`, plus
`MobileUIStarRailSample` when configured. GI's optional check is run by the
script after CTest and is not a CTest case. `-SRSample` currently requires
`-ZZZSampleRoot` in the wrapper scripts; `-GiSample` does not.

The [discovery executable](../games/zzz/tests/discovery_tests.cpp) compares all
15 fields to an independently supplied manual oracle for the input hash. It
tests full file and simulated loaded views, compact fixtures, altered and
ambiguous candidates, valid dispatch permutations, ASLR bases, initialized
slots, unreadable storage, unknown fixture hashes, removed backing files, and
memory-only mutations. An unrecognized sample hash fails the test's oracle
selection even though production discovery has no hash allowlist.

GI's `-GiSample` wrapper option uses the 7.1 oracle. For the independently
inspected 7.2 and 7.3 samples use `GITouchTests --sample-7.2` and `--sample-7.3`;
the separate CN 7.3 oracle uses `--sample-7.3-cn` with `YuanShen.exe`.
`--discover` accepts a supplied EXE without an address oracle. These modes only
read files and compare discovery with a simulated loaded image; they do not
create or execute a game process. The 7.3 oracle covers twelve sites, including
both local touchscreen captions. GITouch also tests dynamically located refresh
patches, moved coordinator/zero-mode/caption blocks, padding changes, unrelated
and ambiguous candidates, plus transformed file/loaded plan equality. See [7.3 evidence](GI_TOUCH.md#73-revised-instruction-shape).

Direct read-only checks on a built tree are also available:

```powershell
./build/windows-x64-release/Release/ProfileDiscoveryTests.exe 'C:/Samples/ZZZ/3.1/GameAssembly.dll'
./build/windows-x64-release/Release/MobileUITests.exe 'C:/Samples/SR/GameAssembly.dll'
./build/windows-x64-release/Release/GITouchTests.exe --sample 'C:/Samples/GI/GenshinImpact.exe'
./build/windows-x64-release/Release/GITouchTests.exe --sample-7.2 'C:/Samples/GI/7.2/GenshinImpact.exe'
./build/windows-x64-release/Release/GITouchTests.exe --sample-7.3 'C:/Samples/GI/7.3/GenshinImpact.exe'
./build/windows-x64-release/Release/GITouchTests.exe --sample-7.3-cn 'C:/Samples/GI/7.3/CN/YuanShen.exe'
```

For direct use of the samples preset, configure its required paths first:

```powershell
cmake --preset windows-x64-samples '-DTOUCHUI_ZZZ_SAMPLE_ROOT=C:/Samples/ZZZ'
cmake --build --preset windows-x64-samples
ctest --preset windows-x64-samples
```

This runs native sample tests only, not the complete packaging/Python suite.
Use `-DTOUCHUI_SR_SAMPLE=...` at configure time for the optional SR CTest case.

### Cached registration matters

`test.ps1` does not reconfigure CMake. Passing it a different sample root does
not retarget existing CTest commands. Those commands use paths cached when
the tree was configured. The script checks that samples exist and the external
option is on, but does not compare every cached path with its arguments.

Likewise, omitting `-ZZZSampleRoot` prints a skip message but does not remove
sample cases from a previously configured tree. A previously cached SR path
can persist if a later configure does not explicitly clear it. Inspect
`CMakeCache.txt` and CTest enumeration, use separate trees, and explicitly
configure/clear sample cache values before claiming which samples ran.

## Diagnostics and boundary checks

Run the [CLI verifier](../launcher/tests/validate_cli.py) against the built
launcher, where its `MobileUITestChild.exe` companion is present:

```powershell
python launcher/tests/validate_cli.py build/windows-x64-release/Release/TouchUILaunch.exe
```

It covers help, silence/logging, invalid flags and combinations, Unicode/space
paths, executable identity, preservation of an existing owned fixture process,
and WW behavior without the payload. The internal relaunch marker prevents
real UAC prompts. On a standard token the WW case checks the elevation guard;
on an elevated token it checks actual owned-fixture argument delivery and
survival. Record the token context if that distinction matters to a change.

Optional `--probe-game 'C:/Games/ZZZ/ZenlessZoneZero.exe'` adds positive probe
and alias checks against supplied files. This option is not used by the default
verification script and does not launch the game.

Run the [boundary verifier](../games/zzz/tools/validate_memory_boundary.py)
against freshly packaged artifacts after resolver or dependency changes:

```powershell
python games/zzz/tools/validate_memory_boundary.py --output-dir dist
```

It checks the resolver's transitive local source includes for forbidden
file/hash/path/loader dependencies; release include closures for test-oracle
leakage; one payload resolution call; launcher file probing confined to the
probe branch; the DLL's crypto imports; and known manual hash strings in the
EXE/DLL. Its JSON contains the checked sources' digests and imported DLLs.
This is a static/source and artifact check, not OS tracing or gameplay.

The CLI test uses the built EXE while the boundary check uses packaged files.
`test.ps1` checks existence, not that both locations came from the latest
sources. Build and install before using these checks to validate code changes.

Field-schema checking is part of the default suite. Scan-rule checking and
the older static evidence validator are additional workflows with different
inputs; see [Development](DEVELOPMENT.md#generated-files).

## Choose checks for a change

Commands below assume the affected Release targets have been rebuilt. Add
`./scripts/full.ps1` for changes crossing multiple modules or packaging.

| Change | Focused checks | Additional evidence |
| --- | --- | --- |
| Documentation only | Relative links/anchors, paths, command syntax, `git diff --check`; preset/test enumeration where relevant | No runtime test claims from enumeration |
| CLI, registry, family rejection, extra arguments | `python launcher/tests/validate_cli.py build/windows-x64-release/Release/TouchUILaunch.exe`; `ctest --preset windows-x64-release --no-tests=error -R '^MobileUI$'` | Update both usage READMEs when behavior changes |
| EF metadata/state, pointer routing, scheduling or activation | [Endfield checks](#endfield-checks); CLI checks above | Fixtures are not a real Endfield UI/input acceptance; see [EF internals](EF_INTERNALS.md) |
| UAC/quoting | `ctest --preset windows-x64-release --no-tests=error -R '^LauncherElevation$'`; CLI checks | Actual UAC cancel/accept scenarios need manual observation if affected |
| Launcher logs | `ctest --preset windows-x64-release --no-tests=error -R '^LauncherLog$'`; CLI checks | Inspect durable elevated-session logs when that path changes |
| Active GI UI plan or initializer | `ctest --preset windows-x64-release --no-tests=error -R '^GITouch$'`; `scripts/test.ps1 -GiSample <7.1-exe>` | Read-only sample validation; manual mobile layout and touch acceptance |
| SR / retained legacy resolver or MASM | `ctest --preset windows-x64-release --no-tests=error -R '^MobileUI$'` | Relevant read-only GI/SR samples; manual per-game UI/input check |
| WW arguments/startup | `MobileUI` CTest plus CLI verifier | Manual WW acceptance for the target game build |
| AP arguments, atlas or scenes | `AzurPromilia`, `APLaunch`, `APSceneSelection`, `APSceneAmbiguity`, `PayloadDispatch` and CLI verifier | Check formation, sign-in and touch HUD on the target build |
| ZZZ contact state | [Contact-state checks](#contact-state-checks) | Real multi-finger and streaming scenarios when affected |
| ZZZ payload/window/UI calls | [Touch-bridge checks](#touch-bridge-checks); boundary check | Frame stability, focus/capture loss, reentrancy, and manual input |
| PE reader, decoder, semantic discovery | [Reader and discovery checks](#reader-and-discovery-checks); all available `ProfileDiscovery` sample cases; boundary check | Positive variations and relevant malformed/ambiguous rejection cases |
| Generated schema or rules | Corresponding generator `--check`, rebuilt dependent tests, boundary check | Scan rules need explicit 3.1 provenance and available version regressions |
| CMake, includes, dependencies, package | `./scripts/full.ps1` and install/destination inspection | Sample configuration too if registration changed |

Register new `*_tests.cpp` targets and cases in `CMakeLists.txt`; retain
standalone executables and meaningful failure messages. No numerical coverage
threshold is configured. Add regression cases for changed behavior rather than
only duplicating implementation details.

The grouped filters below are outside the table so their `|` alternation is
identical in raw Markdown and rendered commands. Focused commands use
`--no-tests=error` so an empty selection fails. To inspect a selection without
executing tests, add `--show-only`; enumeration still does not establish a pass.

### Endfield checks

Configure and build the EF fixtures, shared dispatcher, launcher and CLI child:

```powershell
cmake --preset windows-x64-release
cmake --build --preset windows-x64-release --target TouchUILaunch EndfieldTests EndfieldPointerTests EndfieldButtonLayoutTests PayloadDispatchTests MobileUITestChild
ctest --preset windows-x64-release --no-tests=error -R '^(Endfield|EndfieldPointer|EndfieldButtonLayout|PayloadDispatch)$'
```

The filter selects four tests. All use owned fixtures and require no game
installation, GRYPHLINK installation, account or metadata dump. EndfieldTests
creates its own parent/child processes and exercises early production-DLL
loading; EndfieldPointerTests executes real detours with synthetic metadata
and a deliberately small pointer-record model. This is not a Unity/menu
reproduction. EndfieldButtonLayoutTests uses a synthetic setting-rule context
with real detours; the game's editor UI and persisted layout need the separate
[HUD layout acceptance](EF_INTERNALS.md#hud-button-layout-customization).
Sources: [EF fixtures](../games/ef/tests/ef_tests.cpp),
[pointer fixtures](../games/ef/tests/ef_pointer_tests.cpp),
[HUD rule fixtures](../games/ef/tests/ef_button_layout_tests.cpp) and
[dispatch fixtures](../payload/tests/payload_tests.cpp).

For an installed official launcher, the optional check below validates its
identity without starting it or the game. Replace the example path/version:

```powershell
./build/windows-x64-release/Release/EndfieldTests.exe --parent 'C:/Program Files/GRYPHLINK/1.6.0/Games.exe'
./build/windows-x64-release/Release/EndfieldTests.exe --parent 'C:/Program Files/Hypergryph Launcher/1.7.4/Games.exe'
./build/windows-x64-release/Release/EndfieldTests.exe --parent-auto
```

Both regions require the same x64/offline Authenticode verification and an exact
supported signed product name (`GRYPHLINK` or `鹰角启动器`). The default fixture
also checks product-name rejection, newest-first discovery in both directory
layouts, exclusion of non-version/deep subdirectories, and rejection of discovered
unsigned images. `--parent-auto` uses production discovery without creating any
process; when both regions are installed, GRYPHLINK retains priority.
For an isolated copied installation layout, `EndfieldTests --parent-root <root>`
calls the same discovery/verification function using `<root>` in place of
ProgramFiles. This is a read-only fixture option, not a launcher CLI option.

After supported games have exited normally, run the complete CLI verifier in
[Diagnostics and boundary checks](#diagnostics-and-boundary-checks). It also
covers EF option scope/duplicates, probe rejection, missing payload,
unsigned/wrong official parents and preservation of an existing game fixture.
Do not substitute the parent's read-only identity check for real startup
acceptance. A prepared package can be checked with `./scripts/test.ps1`;
use `./scripts/full.ps1` when rebuilding is required.

For visible UI/input testing, follow [EF manual retest](EF_INTERNALS.md#manual-retest).
That chapter records the 2026-11-28 automated results and the
[2026-11-29 user-confirmed resolution](EF_INTERNALS.md#live-acceptance--2026-11-29)
of the intermittent menu/story tap issue. Layout Ready and pointer-policy ready/application are separate
markers; report each, along with actual observed behavior.

### Contact-state checks

Selects `TouchState`, `TouchBridge31`, and `TouchBridge32` (three tests):

```powershell
ctest --preset windows-x64-release --no-tests=error -R '^(TouchState|TouchBridge31|TouchBridge32)$'
```

### Touch-bridge checks

Selects `TouchBridge31` and `TouchBridge32` (two tests):

```powershell
ctest --preset windows-x64-release --no-tests=error -R '^TouchBridge(31|32)$'
```

### Reader and discovery checks

Selects `MemoryReader` and `MobileUI` (two default fixture tests). Run the
available external `ProfileDiscovery` cases separately when discovery changes:

```powershell
ctest --preset windows-x64-release --no-tests=error -R '^(MemoryReader|MobileUI)$'
```

## Manual acceptance

Use explicit game paths, the recorded EXE/DLL build, and `--log` for a planned
session. Record game version/build, Windows version, input device, display
size/scaling, and streaming software when applicable. Close the selected game
normally before using the launcher.

| Scenario | Observe |
| --- | --- |
| Launch and elevation | One game starts, cancellation performs no game action, an already-running game is preserved, launcher exit status/logs are coherent |
| GI/SR | Initialization stages complete, mobile UI visibly appears, input behaves as required, and gameplay remains usable; record each game separately |
| WW | Correct cloud arguments yield the expected UI/input behavior and the game survives launcher exit |
| EF startup/lifetime | Verified official parent and early load reach layout Ready; controller remains alive through game exit; see [EF lifecycle](EF_INTERNALS.md#entry-and-ownership) |
| EF UI/pointers | Distinguish layout confirmation, pointer-policy readiness/application and observed menu/story/mixed-input behavior; use [EF retest cases](EF_INTERNALS.md#manual-retest) |
| ZZZ startup | Separate startup, discovery, bridge readiness, effective layout, and actual input; inspect payload log after launcher exit |
| ZZZ contacts | Single tap, hold, move, rapid tap, two or more simultaneous fingers, release ordering, and ID reuse do not leave stuck touches |
| ZZZ coordinates | Corners, resized windows, full-screen/windowed transitions, and relevant scaling remain aligned |
| ZZZ focus/capture | Focus loss and capture changes cancel active contacts without stuck input after return |
| ZZZ sources | Physical and streamed touch are checked independently; input is not duplicated when Windows supplies overlapping event forms |
| ZZZ lifecycle | Clean game exit; restart after a disabled/faulted bridge; no claim of supported DLL unloading or public disable command |

For hook-conflict, rollback, or native-fault changes, prefer controlled owned
fixtures for fault injection. Do not manufacture corruption in a real game as
an incidental acceptance test. Existing bridge fixtures do not exercise every
worker error path; add relevant coverage when changing such a path.

## Reporting results

State the commands actually executed and whether each passed, failed, or was
skipped. Include custom build/dist directories, sample identifiers, and token
context when relevant. Distinguish a missing toolchain or sample from a product
failure. Report known unverified manual scenarios plainly.

For example: “Default verification passed; external sample checks were skipped
because no inputs were supplied; no real game was launched.” Do not report
that result as verified support for every game or every client version.

## NTE live result — 2026-11-27

The user confirmed that the CN independent-host retest passed after adapting
the saved-register native entry. The requested test covered login, world entry
and basic touch. Logs confirm early DLL mapping, saved-register detour selection
and successful UI installation. Global official-relay HUD/basic controls had
already been confirmed by screenshot/user feedback; independent Global login
was subsequently confirmed. These results do not imply separate acceptance of
multitouch, streaming, scene transitions or independent Global world/touch.
On 2026-12-29 the user confirmed both r3 independent login tests passed on
CN 1.6.6 HD and Global 1.6.4 (2026-12-23 SDK pair). Both sessions reached
UI Ready and installed both HUD corrections. Neither recorded a swing.
The separate r5 test by the issue #8 reporter covers Nitsa's swing.
See [the live acceptance table](NTE_INTERNALS.md#accepted-live-scenarios--2026-11-27)
for evidence and the preserved Global relay session.

## Optional NTE login host

Build/package with `scripts/build.ps1 -NteLoginHost`; requires .NET 10 SDK and
NuGet access for the pinned Avalonia packages. `-NteNugetSource` can select a
local package feed. The published x64 host includes its runtime; keep the entire
`nte-login-host/` folder. Source/provenance are in `third_party/nte_login_host/`.
Run `scripts/test.ps1 -NteLoginHost` to add offline SDK/resource checks and an
actual owned .NET Process.Start relay fixture to the native suite. These checks
need no game/account/network. Its short-lived console leaf uses CreateNoWindow
with redirected output, and checks that the relay preserves the no-console
flag, avoiding Windows Terminal handoff races. The suite checks the configured
diagnostic build ID in the packaged EXE, payload DLL and managed host.
Use `--verify-installation <root> Global` on the
host for read-only installed SDK/config checks. This does not test authentication.
The public `--nte-region CN|Global` selects the independent SDK host region;
CN and Global have separate login protocols. See NTE_INTERNALS.md for live
acceptance status and ownership details.
