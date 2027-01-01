# Developer and AI handbook

This handbook explains how to work on the standalone TouchUILaunch repository.
It serves Codex, Claude, other coding assistants, and human maintainers. The
project enables mobile UI for GI, SR, ZZZ, and WW, with NTE and experimental EF
and AK paths, plus an experimental PP control-mode path, an AP Android-UI
launch path, and an IN Lua-routed UE5.4 touch UI path; ZZZ and AK implement Windows touch bridges. EF uses native touch
with its own UI pointer policy. Their validation requirements differ.

All command examples use PowerShell from the repository root: the directory
containing `CMakeLists.txt` and `AGENTS.md`. In a larger research workspace that
directory may be named `native/`. A standalone clone needs no parent workspace,
metadata dump, private research folder, or game binary for its default build
and tests. Paths such as `C:/Samples/...` are placeholders for separately
supplied inputs, not expected checkout contents.

## First reading

1. Read [AGENTS.md](../AGENTS.md) for the entry rules.
2. Read [AI working guide](AI_GUIDE.md) for the change and verification workflow.
3. Read [Architecture](ARCHITECTURE.md) for component and process boundaries.
4. Choose the chapters below for the task. There is no need to load the entire
   handbook into every AI session.

[CLAUDE.md](../CLAUDE.md) points to these same instructions. For an assistant
that does not discover either entry file, explicitly provide the reading prompt
in [AI working guide](AI_GUIDE.md#portable-reading-prompt). Do not assume every
tool automatically reads every linked document.

## Choose a task

For branch isolation, concurrent sessions, or archival work, first read the
[branch and worktree rules](AI_GUIDE.md#branches-worktrees-and-shared-sessions).

| Task | Read next | Start tracing code here |
| --- | --- | --- |
| Set up, build, or package | [Development](DEVELOPMENT.md) | [Build script](../scripts/build.ps1), [CMake targets](../CMakeLists.txt) |
| Prepare or publish a version | [Release policy](RELEASING.md), [Testing](TESTING.md) | [Build/test entry points](../scripts/full.ps1), release notes and verified package contents |
| Change CLI, logging, UAC, or launch behavior | [Game support](GAME_SUPPORT.md), [Testing](TESTING.md) | [Launcher](../launcher/src/launcher.cpp), [game registry and child ownership](../launcher/include/game.hpp) |
| Change SR / retained legacy UI initialization | [Game support](GAME_SUPPORT.md#gi-and-sr-initialization) | [Process runtime](../common/process/include/mobile_runtime.hpp), [GI/SR resolver](../games/gi/include/mobile_resolver.hpp) |
| Change active GI UI discovery or joystick sizing | [GI touch](GI_TOUCH.md), [0.2.0 evidence](GI_TOUCH_71.md) | [Initializer](../games/gi/include/gi_touch.hpp), [discovery plan](../games/gi/include/gi_touch_plan.hpp), [joystick helper](../games/gi/include/gi_joystick_code.hpp) |
| Independently inspect the supplied GI 7.1 metadata | [Offline metadata recovery](GI_METADATA_71.md) | [Recovery tool](../games/gi/tools/recover_metadata71.py), [read-only query tool](../games/gi/tools/query_metadata71.py) |
| Change WW launch behavior | [Game support](GAME_SUPPORT.md#ww-launch) | [WW arguments](../games/ww/include/ww_launch.hpp) |
| Change WWM cloud touch config or launch | [WWM internals](WWM_INTERNALS.md), [Game support](GAME_SUPPORT.md#wwm-launch) | [WWM config staging](../games/wwm/include/wwm_launch.hpp), [WWM tests](../games/wwm/tests/wwm_tests.cpp) |
| Change AP launch, atlas or scene selection | [AP internals](AP_INTERNALS.md), [Game support](GAME_SUPPORT.md#ap-launch) | [AP arguments and signature](../games/ap/include/ap_launch.hpp), [atlas patch](../games/ap/include/ap_runtime.hpp), [scene worker](../games/ap/src/payload.cpp) |
| Develop Infinity Nikki touch UI or launch relay | [IN internals](IN_INTERNALS.md), [Game support](GAME_SUPPORT.md#in-launch) | [IN launch/relay](../games/in/include/in_launch.hpp), [UE5.4 discovery](../games/in/include/in_discovery.hpp), [Lua 5.4 routing](../games/in/include/in_lua_probe.hpp), [payload](../games/in/src/payload.cpp) |
| Develop experimental NTE UI/input switching | [NTE internals](NTE_INTERNALS.md), [Testing](TESTING.md) | [NTE discovery](../games/nte/include/nte_discovery.hpp), [payload](../games/nte/src/payload.cpp) |
| Change Endfield startup, UI selection or pointer handling | [EF internals](EF_INTERNALS.md), [EF tests](TESTING.md#endfield-checks) | [Official parent](../games/ef/include/ef_parent.hpp), [IL2CPP contract](../games/ef/include/ef_runtime.hpp), [pointer policy](../games/ef/include/ef_pointer.hpp), [payload](../games/ef/src/payload.cpp) |
| Change Arknights UI or Windows multitouch | [AK internals](AK_INTERNALS.md), [Testing](TESTING.md) | [Runtime contracts](../games/ak/include/ak_runtime.hpp), [hooks](../games/ak/include/ak_hooks.hpp), [payload](../games/ak/src/payload.cpp) |
| Develop Petit Planet touch UI | [PP internals](PP_INTERNALS.md), [Testing](TESTING.md) | [API table](../games/pp/include/pp_api.hpp), [hookless reflection](../games/pp/include/pp_hookless.hpp), [payload](../games/pp/src/payload.cpp) |
| Diagnose or extend ZZZ discovery | [ZZZ internals](ZZZ_INTERNALS.md#discovery-pipeline), [Testing](TESTING.md#external-sample-tests) | [Memory resolver](../games/zzz/include/profile_resolver.hpp), [semantic discovery](../games/zzz/include/short_discovery.hpp) |
| Change ZZZ touch or layout behavior | [ZZZ internals](ZZZ_INTERNALS.md#touch-state-and-frame-contract), [Testing](TESTING.md) | [Payload](../games/zzz/src/payload.cpp), [touch state](../games/zzz/include/touch_state.hpp) |
| Update generated schemas, rules, or evidence | [Development](DEVELOPMENT.md#generated-files), [ZZZ internals](ZZZ_INTERNALS.md#evidence-and-version-adaptation) | [ZZZ tools](../games/zzz/tools), [test data](../games/zzz/testdata/README.md) |
| Choose tests or report confidence | [Testing](TESTING.md) | [Verification script](../scripts/test.ps1), [CTest registration](../CMakeLists.txt) |
| Investigate a failure | [Troubleshooting](TROUBLESHOOTING.md) | Start with the reported stage and its owning module |
| Add another game | [Game support](GAME_SUPPORT.md#adding-or-changing-game-support), [Architecture](ARCHITECTURE.md) | [Registry](../launcher/include/game.hpp), an existing adapter, and its tests |

## What each document owns

- [AI working guide](AI_GUIDE.md): how to inspect, edit, verify, and hand off work.
- [Architecture](ARCHITECTURE.md): current structure, dependencies, process
  lifetime, and ownership boundaries.
- [Development](DEVELOPMENT.md): environment, build/package commands, generated
  files, source provenance, and coding conventions.
- [Release policy](RELEASING.md): version/tag naming, the two release editions,
  archive verification, manifests/checksums, known issues, and public release completion.
- [Game support](GAME_SUPPORT.md): CLI behavior and per-game implementations.
- [ZZZ internals](ZZZ_INTERNALS.md): resolver semantics, field meanings, input
  bridge, thread rules, and failure handling.
- [EF internals](EF_INTERNALS.md): runtime metadata, window-thread UI selection,
  official-parent lifetime, independent UI pointers, readiness/fallback and
  Endfield evidence/retest cases.
- [PP internals](PP_INTERNALS.md): custom IL2CPP ABI, input/UI switching chain, hook lifetime, readiness and outstanding live acceptance.
- [IN internals](IN_INTERNALS.md): official `xstarter -skiplauncher` relay, zero-RVA UE5.4 `UFunction::Func` slot hooks, Lua 5.4 selective platform routing, and Global 3.0.1.3017 live acceptance.
- [WWM internals](WWM_INTERNALS.md): zero-injection temporary `ntunisdk.cfg` staging beside `NtUniSdkBase.dll` to activate `IS_CLOUD_GAME_X_MOBILE` touch UI with automatic cleanup on game exit.
- [Testing](TESTING.md): checks, prerequisites, coverage, and acceptance evidence.
- [Troubleshooting](TROUBLESHOOTING.md): symptoms, diagnostics, and known tooling
  limitations.

End-user installation and examples remain in [English README](../README.md)
and [Chinese README](../README.zh-CN.md). Distribution notices remain in
[THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

## Evidence and maintenance

Legal/risk documentation: [user notice](../DISCLAIMER.md),
[maintainer guidance](LEGAL_MAINTENANCE.md), and [EF provenance review](EF_PROVENANCE.md).

Technical claims in this handbook link to checked-in code and tests. Follow
those links when changing behavior: the handbook is a guide to the source,
not a replacement for reading it. Comments, historical evidence, current
implementation, and desired design can disagree; record the difference before
deciding whether a task includes fixing it.

The versioned ZZZ files describe preserved evidence. They do not establish a
production version allowlist or prove that a current game installation works.
Keep build success, fixture success, sample validation, and real-game results
separate. See [Testing](TESTING.md#evidence-levels).

Update the chapter that owns a changed contract and keep links from the two AI
entry files working. Detailed synchronization rules are in
[AI working guide](AI_GUIDE.md#documentation-maintenance).
