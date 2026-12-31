# Petit Planet experimental touch UI

`--PP --game <PetitPlanet.exe>` enables an experimental touch control-mode and
independent UI pointer policy. Implementation: [API binder](../games/pp/include/pp_api.hpp),
[hookless reflection controller](../games/pp/include/pp_hookless.hpp),
[metadata helpers](../games/pp/include/pp_runtime.hpp),
[payload](../games/pp/src/payload.cpp), and
[coordination](../games/pp/include/pp_launch.hpp).

The implementation is based on static analysis of the supplied `1.0` sample.
The user confirmed visible touch UI on 2026-12-05. Input issues and the
experimental correction are recorded below. A successful Ready event establishes
control-mode readback and normal return from the original switch path. It does
not establish that all touch assets exist in this PC build, that hotfix code
performed every expected notification, or that native/streamed touch works.

## Evidence and switching chain

The preserved GameAssembly SHA-256 is
`8272ddf8e87c6cf6f50844d663fdee031b8585282783265f393074e1ec684509`.
Its obfuscated metadata SHA-256 is
`43ceb6dd38410f40d5653c91c359f50846ca11ab5a0381b02deabd591a0705e8`.
These hashes identify research evidence; the production binder does not select
versions by hashes, addresses, or external dumps. The native repository builds
and tests without either file or any containing research workspace.

Recovered `miHoYo.HYG.Input.ControlModeType` defines `TouchScreen=0`,
`KeyboardWithMouse=1`, and `Joypad=2` in this sample. The runtime reads the
TouchScreen literal instead of assuming zero; fixtures deliberately use nine.
ControlModeType has Int32 storage; PlayerCtrlUIItem uses UInt32. The prefab
hook preserves the unsigned item's full 32 bits and changes only the mode.

The following VAs use the sample's preferred image base `0x180000000`. They
are analysis references and never production hook addresses.

| Method | Sample VA | Observed role |
| --- | --- | --- |
| `ApplicationUtil.IsMobilePlatform` | `0x18C10C1A0` | Hotfix-dependent platform predicate; its native fallback is false |
| `InputManager.InitControlMode` | `0x18CB5A2D0` | Constructs touch, key/mouse and joypad control objects |
| `InputManager.SetDefaultModeType` | `0x18CB5E470` | Picks PC default input mode |
| `InputManager.ApplyControlMode(ControlModeType)` | `0x18CB58510` | Resolves the control object, then calls the object overload |
| `InputManager.ApplyControlMode(control object)` | `0x18CB5F600` | Updates enum/current object, applies binding mask, cursor policy and UI notification path |
| `InputManager.ApplyBindingMask` | `0x18CB5F8A0` | Applies the selected scheme's action binding mask |
| `InputManager.LateUpdateControlMode` | `0x18CB593B0` | Probes active input and can call the object overload directly |
| `InputManager.ChangeControlModeByGM(ControlModeType)` | `0x18CB583A0` | Calls the real Apply path without the ordinary queued-switch checks |
| `CsInputManagerUtil.ChangeControlModeByGM(int)` | `0x18AFE78B0` | Static bridge obtains the current singleton and requests a switch |
| `CsInputManagerUtil.get_UIControlModeType` | `0x18AFE7570` | Static bridge reads the singleton's real current enum |
| `CsInputManagerUtil.get_initialized` | `0x18AFE99C0` | Static bridge reads the input initialization flag before forced requests |
| `PlayerControlConfig.GetPlatformElementPrefab` | `0x18C11FBA0` | Selects per-item touch/keyboard/joypad UI; includes inlined selection |
| `PlatformElementPrefabGroup.GetByPlatform` | `0x18C11FFC0` | Plain enum-to-prefab selection; hooking only this misses inlining |
| `UIAdaptiveUtils.GetLayoutVersionByControlMode` | `0x18B03DED0` | Selects layout from current input enum |
| `InputUtil.get_touchCount` | `0x18BA09280` | Enumerates Unity Input System touch controls |

The strategy forces the input mode while preserving the game's own switch
path. It does not globally change application/SDK platform identity. Both
Apply overloads need interception because automatic device detection can skip
the enum overload. The outer prefab method is intercepted to cover its inlined
selection. The Apply methods preserve self and MethodInfo. The prefab selector
is static: its UInt32 item, MethodInfo and original return value are forwarded
unchanged, with no instance/self argument.

## Custom IL2CPP API contract

The sample exports `il2cpp_get_api_table` rather than individual IL2CPP names.
Its getter at `0x180EE8C20` is 3256 bytes, materializing 236 sequential pointers
using RIP-relative LEA and stores to RCX. The binder decodes a bounded copy of
the loaded getter; it never executes a writer into a guessed buffer. It
requires all stores in order, RET after slot 235, executable targets in the
same image, and the observed alias pairs 32/60, 66/157 and 210/211. Changed or incomplete
getter ABIs fail closed. Slot semantics below are specific to this table ABI;
structural validation alone cannot prove future slot semantics are unchanged.

| Slots | APIs used |
| --- | --- |
| 24, 71, 73, 210 | assembly image, domain, assemblies, image name |
| 32, 33, 37, 43 | class from type/name, field and method iterators |
| 81, 82, 85, 86, 90 | field flags/name/type, instance/static reads; slots 89/91 are writes and must not be used for readback |
| 137, 139, 142, 145, 146, 149 | return type, method name, generic flag, parameter count/types, flags |
| 161, 170, 184 | unbox, runtime invoke, attached current thread |
| 89, 157 | instance field write for pointer policy, object class for source classification |
| 199, 202 | type kind and byref flag |

This runtime's MethodInfo starts with `{invoker, methodPointer, ...}`. The
native entry is at **+8**, whereas stock assumptions about +0 would hook the
wrong function. The binder reads the entry and verifies same-module executable
memory. Name resolution rejects ambiguous methods, wrong static/generic/byref
ABIs, mismatched enum classes, static instance fields and shared hook entries.
The control-object class is derived from InputManager's `touch` field type;
its obfuscated class name is not embedded in the implementation.

## Thread, readiness and lifetime

The launcher creates only a new owned suspended `PetitPlanet.exe`. It creates
exclusive PP Log/Ready/Failed events and loads the adjacent shared DLL before
resuming main. The common dispatcher rejects partial or conflicting game
activation. Existing game processes are rejected before creation and after
acquiring the launch mutex. Failure or a 120-second wait timeout leaves the
new child owned for cleanup; it never attaches to another process.

The worker pins the payload and GameAssembly, finds an owned UnityWndClass
window, binds the native API table, and schedules a 20 ms window timer. Managed
metadata calls and runtime invocation occur only when that window thread is
already attached to IL2CPP. The worker does not attach an arbitrary thread.
The initial worker deadline is 120 seconds across module/window/input setup.

The current-thread accessor itself is unsafe before runtime TLS allocation:
the observed native code loads a holder pointer, then dereferences it without
a null check. The binder validates that accessor's instruction shape and its
TlsGetValue import, derives the holder slot through RIP-relative operands,
and reads holder/key with ReadProcessMemory. A missing holder, invalidated key
or unattached thread remains pending. It calls Windows TlsGetValue only after
those checks, and never executes the unsafe original accessor. Unsupported
accessor shapes or unreadable storage fail explicitly; no fixed data RVA is
used. Managed calls still require the calling window thread's own TLS token.

The metadata contract installs three MinHook detours as one transaction. The
object overload substitutes the live instance's touch object when available,
calls the original once, and only then increments completion if both current
object and enum read back as Touch. The enum overload and prefab selector
substitute the resolved enum. Early construction with no touch object passes
through without publishing completion. Partial creation rolls back owned
hooks and preserves an external MinHook owner.

The state pump runs at most every 250 ms. It waits for the static initialized
getter to return true before reading or switching modes. A default Touch enum
alone is insufficient. InitInputSystem sets that flag before InitControlMode;
the latter creates the mode objects in the same Init call, and a missing Touch
object produces no switch completion. The pump invokes the static mode getter and,
when necessary, static GM bridge using runtime_invoke with exception capture.
The bridge reacquires its singleton each call; no managed instance is retained
across callbacks. Ready requires a completed original object switch and Touch
readback. A switch exception never counts as success even if a field changed
before the exception. Later mode drift is repaired through the same game path.

Failure deactivates substitutions and signals Failed; installed callbacks,
trampolines and metadata remain resident until process exit. Production does
not unload live hooks. The test-only removal path requires quiescent callers.
There is no public attach/reload operation or replacement-window recovery.

## Validation and manual acceptance

`PetitPlanetTests` is a default CTest case with no game dependency. It exercises
relocated getters, malformed table rejection, metadata ABI validation, a
different Touch literal, actual three-function detours, argument/result
forwarding, early construction, readback/completion, exceptions, drift,
reentry, thread confinement, rollback, and readiness-event priority.
The common payload and CLI fixtures cover PP selection, quiet/mixed/partial
activation, wrong process identity, existing-process preservation and invalid
options. See [Testing](TESTING.md).

An owned `PPApiFixture.dll` exposes an actual 236-slot getter and TLS accessor.
It exercises the production binder, pending/attached TLS states, field read
slots and traps for accidental field-write dispatch. It is a test dependency,
not a distributed payload. Native exception diagnostics retain operation,
subject, exception code, PC/GameAssembly RVA, access address and registers
before stack unwinding; ordinary C++ errors keep their normal handler.

### Recorded initialization failure — 2026-12-05

The installed 1.0.0 client's GameAssembly hash matches the preserved sample.
An initial user run failed before contract resolution. Diagnostic retesting
localized the access violation to `field_static_get_value/TouchScreen` at
sample RVA `0x2A50C`, a write through a null destination. The first implementation
had incorrectly bound slots 89/91 as instance/static getters. They are setters:
their helper receives game field storage as the destination. The correct read
slots are 86/90, whose helper receives the caller's output buffer as the
destination; slot 90 also handles compressed literal defaults. The mappings
and documentation are corrected, and the owned binder fixture checks both
pointer/Int32 readback and that neither write trap is called. This failure
was an implementation ABI-labeling error, not evidence of client version drift.

The next run passed field resolution and was rejected by the method ABI check:
GetPlatformElementPrefab has metadata flags `0x96`, including Static. It had
incorrectly been specified as an instance method. Both resolution and the
detour now use `(UInt32 item, ControlModeType mode, MethodInfo*)` with no self
argument. The check rejected that mismatch before installing any detours.
All six required method contracts have also been compared with the preserved
metadata, independently of the synthetic runtime fixture.

The TLS readiness gate addresses a separate startup hazard. The captured
failure above was in field access, not the TLS accessor. PID 136044 subsequently
reached Ready at +17938 ms. The launcher completed successfully and the user
confirmed that the UI had switched. That validates UI selection for this build,
separately from the touch behavior below.

### Touch input report and experimental correction — 2026-12-05

The user reported that holding the movement joystick blocked camera input and
that single-finger camera movement stuttered/jumped. Real mouse dragging was
smooth and acted as a UI finger, without cursor capture. The delivery path
was Moonlight/Sunshine native touch. Local touchscreen support is also in scope;
no separate local-hardware result has been provided.

Static analysis shows that VirtualDrag and JoyStickDragProxy translate UI
events into a shared TouchScreenVirtualTouch device. InputSystem's UI module
can unify pointers and can also receive touchscreen-derived devices through
its bindings. This identifies pointer identity and virtual input feedback as
candidate causes; it does not establish which path dominated the live defect.

[pp_pointer.hpp](../games/pp/include/pp_pointer.hpp) installs an independent
capability on the attached UI thread. Before original Process/routing it
applies the metadata-derived AllPointersAsIs value and verifies readback. It
filters only the game's exact virtual-touch device class at
GetPointerStateIndexFor(InputControl, bool), returning the normal absent-index
value -1. OnPointCallback checks this result before accessing pointer records.
The virtual device remains available to gameplay actions, while physical
touch and real mouse callbacks retain their original arguments and results.
There is no streaming-client name check or OS input replacement.

The capability retains no managed objects between callbacks, rolls back owned
hooks on a partial installation, and degrades to original forwarding on field
failure. Capability setup errors do not invalidate the accepted layout path.
Opt-in logs record at most four policy changes, eight filtered virtual events
and 32 native-touch routes, including device, control and state index. The
correction still needs manual input acceptance; passing model tests does not
prove smooth camera motion on the user's client.

`PetitPlanetPointerTests` exercises actual Process/routing detours, two contacts
on one physical device, interleaved updates, virtual feedback rejection, real
mouse forwarding, multiple UI modules, fresh device lookup, unattached calls,
failed readback, duplicate ownership and partial-install conflict preservation.

The preview process (PID 93124) reached Ready at +8687 ms, changed the UI
pointer policy from 0 to 2, and logged actual virtual-touch feedback being
filtered. The user reported improvement in both tested cases, with residual
camera wobble. They subsequently clarified that mouse and touch dragging now
show similar wobble and explicitly deferred further investigation. Preserve
this as the current baseline; do not classify the residual issue as proven
touch-specific or as evidence that control-mode switching failed.

The maintainer also reports that the CN server intermittently kicks players
out of the game with the multitouch fix. The exact cause remains unknown.
There is no verified workaround for these disconnects or the camera wobble.

### Input provenance audit and diagnostic build — 2026-12-05

The accepted preview does **not** establish whether the fingers reached the UI
as touchscreen events or as promoted mouse events. Its retained PID 93124 log
contains the verified TouchScreen mode switch, the policy change `0 -> 2`, and
eight virtual-touch feedback rejections, but no `UI native touch` records.
That logger compares the device's exact class with `Touchscreen`; this sample
also contains `FastTouchscreen : Touchscreen`, which the comparison misses.
Consequently, the missing records prove neither touch delivery nor its absence.
VirtualDrag and JoyStickDragProxy can produce game virtual-touch input from
mouse-origin UI events too. Those virtual events alone are not evidence of a
physical or streamed touchscreen source.

The original policy value zero is
`SingleMouseOrPenButMultiTouchAndTrack`, not `SingleUnifiedPointer` (one).
The sample's GetPointerStateIndexFor allocates separate touch records under
both zero and AllPointersAsIs (two). Therefore changing zero to two and observing
improvement does not establish that the original defect was a single touch slot.
The production patch does not alternate contacts, fabricate contact IDs, or
convert touch into mouse input. It forwards original physical controls and
mouse callbacks, changes the UI pointer policy, and rejects only the game's
virtual-touch feedback into UI routing. The relative contribution of those
two corrections to the original symptom remains unmeasured.

[pp_input_trace.hpp](../games/pp/include/pp_input_trace.hpp) adds opt-in,
read-only consumer observations when `--log` is enabled. It resolves the six
OnPointerDown/OnDrag/OnPointerUp callbacks on VirtualDrag and JoyStickDragProxy,
their active pointer fields, PointerEventData.pointerId, and the actual
ExtendedPointerEventData device/control, pointerType and touchId fields from
runtime metadata. Records include both pre-call and post-call ownership.
FastTouchscreen and FastMouse are recognized separately from their base types;
the game's virtual touchscreen is labeled separately. The Native bit is read
from the runtime InputDevice.DeviceFlags enum, without a hardcoded mask.
It means Unity considers that device native; it does not distinguish a local
panel from touch injected by a streaming host. Other event-data subclasses
without an exact ExtendedPointerEventData match are reported as unavailable.

These diagnostic detours forward each original callback once with the same
arguments, write no game fields, sample drag logs, retain no managed instances,
and disable only observation if reads fail. They run on the installation UI
thread. Partial setup rolls back only owned hooks. No-log sessions install no
consumer trace hooks. They do not change the existing input correction.

To obtain the missing evidence, use the separately staged diagnostic build:

```powershell
& './build/pp-input-provenance/TouchUILaunch.exe' --PP --game 'C:/Games/PetitPlanet/PetitPlanet.exe' --log
```

With an otherwise idle input source, compare real mouse camera dragging,
single-finger camera dragging, then held joystick plus second-finger camera
dragging. Inspect `logs/pp-<pid>.log` for `INPUT_SOURCE`:

- Touch with Touchscreen/FastTouchscreen and native=1 reaching a consumer,
  followed by a matching active_after ID, establishes accepted native-device
  touch at that UI consumer in that session.
- MouseOrPen with Mouse/FastMouse during the fingers-only interval establishes
  mouse-origin UI delivery for those observations. Without native Touch
  observations it does not locate the loss between the streaming host, OS,
  Unity device processing, and UI bindings.
- Concurrent accepted joystick/camera ownership of distinct Touch pointer IDs
  establishes separate contacts; sequential log lines alone establish neither
  alternation nor concurrency.
- Touch with GameVirtualTouch, native=0, or unknown provenance must not be
  counted as native touchscreen acceptance. Mixed mouse and touch observations
  require correlation with the operator's input intervals.

Owned fixtures exercise actual diagnostic detours, distinct contact/device
sources, original argument/count preservation, field/logger failures, and
partial-install conflict rollback. They validate the tracer, not live delivery.

#### Recorded consumer provenance — PID 145668, 2026-12-05

The user completed the diagnostic mouse, single-touch and held-joystick/camera
sequence. The retained `build/pp-input-provenance/logs/pp-145668.log` has SHA-256
`3e2f16bf4a6f8216d650e47dc509cee4298a3d891ee049930d72bdb3c5179a66`.
A snapshot and parsed report are under the same build's `validation/` directory.
The launcher records the newly owned PetitPlanet process. Ready occurred at
41,000 ms, verifying the TouchScreen object and enum as before. The consumer
trace reported no observation failures.

| Observed VirtualDrag source | Device | pointerType | touchId | Complete gestures | Records, including sampled drags |
| --- | --- | --- | --- | --- | --- |
| Real mouse interval | FastMouse, ID 2, native=1 | MouseOrPen (1) | 0 | 2 | 32 |
| Touch interval | FastTouchscreen, ID 3, native=1 | Touch (2) | 48416, 48417, 48419, 48420 | 4 | 40 |

At 459,953 ms, the camera consumer received Touch ID 48416 / pointer ID
50380064. Its active pointer changed from -1 to 50380064 after the original
OnPointerDown. All twelve sampled drags in that gesture retained that ID before
and after the original call. OnPointerUp at 465,718 ms released it to -1.
The three subsequent touch gestures likewise acquired, retained and released
their own IDs. This establishes that the camera's actual UI consumer accepts
Unity touchscreen input in this corrected session, rather than operating
exclusively on promoted mouse events. No MouseOrPen consumer records appear
after the first Touch record in this capture. This is a scoped consumer
observation, not an OS-wide assertion that no promoted mouse messages exist.

There are **zero JoyStickDragProxy records** in this capture. Other joystick
handlers, including VirtualJoyStick, exist in the client and are outside the
current consumer tracer. The missing proxy records do not establish a failure
to deliver joystick input. They leave simultaneous joystick/camera ownership
unverified by this capture; neither the gap at touchId 48418 nor sequential
camera IDs is proof of concurrent accepted contacts.

The earlier exact-class logger's FastTouchscreen blind spot is now observed,
not merely a possible explanation for missing native-touch records. The live
capture rules out mouse-only camera delivery for the corrected session. It
does not retroactively identify input delivery before the pointer correction,
prove which correction resolved the original conflict, or establish the root
cause of the deferred camera wobble. An uncorrected comparison has not been run.

The accepted input preview is under `build/pp-input-preview/`, separate from
the earlier layout build in `dist/`. It passed 142 PP core checks, 31 pointer
checks, the three focused CTest cases and package-boundary validation. Before
merging, all 19 default CTest cases and 320 CLI checks passed. Physical local
touchscreen acceptance remains unrecorded. No additional delta or frame-fill
correction was applied after the user's request to defer the issue.

For an external raw getter export, the test executable supports:

```powershell
./build/windows-x64-release/Release/PetitPlanetTests.exe --getter C:/Samples/PP/getter.bin 0x180EE8C20
```

This prints the decoded table as JSON without executing the target. The
supplied 3256-byte getter agrees with all 236 IDA operand-derived entries.
This is static sample evidence, separate from the default fixture suite.

To perform an intentional manual test after building:

```powershell
./dist/TouchUILaunch.exe --PP --game 'C:/Games/PetitPlanet/PetitPlanet.exe' --log
```

Use the complete installed client and its normal required launch arguments
via `--extra` when applicable. Inspect `logs/launcher-<pid>.log` and
`logs/pp-<game-pid>.log`. Verify Ready, visible touch HUD/prefabs and adaptive
layouts, menu interactions, movement/camera with two simultaneous contacts,
and attempts to switch back using mouse/keyboard/controller. Record the build
and delivery path. Input currently uses the game's existing Input System;
there is no PP Windows-to-Unity conversion bridge. Native touchscreen and
Moonlight/Sunshine delivery therefore each require their own acceptance.

### Zero-MinHook reflection migration ([#9](https://github.com/Jerry12228/TouchUILaunch/issues/9)) — 2026-12-31

Controlled CN 1.0.0 comparisons showed that every run installing inline MinHook
detours in `GameAssembly.dll` (including read-only diagnostics or pointer-policy
hooks) triggered a server disconnect (`ServerDisconnectClientNotify` reason `17`
/ `EnetMuipKick`, game error `7006` / `ServerKickByMuip`) within 4–8 minutes,
whereas runs without `GameAssembly.dll` code modifications—including the same
injected `TouchUILaunch.dll` using pure IL2CPP reflection—remained connected.

To eliminate all inline code patches in `GameAssembly.dll`, the production PP
payload ([payload.cpp](../games/pp/src/payload.cpp) and
[pp_hookless.hpp](../games/pp/include/pp_hookless.hpp)) now runs exclusively
through public IL2CPP reflection on the attached Unity window thread:

- Control mode and multi-touch: reads `ControlModeType.TouchScreen` from runtime
  metadata, waits for `CsInputManagerUtil.get_initialized()`, invokes
  `CsInputManagerUtil.ChangeControlModeByGM(TouchScreen)` and
  `UnityEngine.OldInput.set_multiTouchEnabled(true)`, and verifies readback
  through `get_curCtrlModeType()`, `get_UIControlModeType()`, and
  `get_multiTouchEnabled()`.
- Independent UI pointers: instead of hooking `InputSystemUIInputModule.Process`
  or `GetPointerStateIndexFor`, queries
  `UnityEngine.EventSystems.EventSystem.get_current()` and
  `get_currentInputModule()` from `UnityEngine.UI.dll`, verifies the live module
  class matches `UnityEngine.InputSystem.UI.InputSystemUIInputModule` from
  `Unity.InputSystem.dll`, and invokes `get_pointerBehavior()` /
  `set_pointerBehavior(AllPointersAsIs)` with readback verification.
- Lifetime and safety: no managed objects are retained across window timer
  callbacks; post-Ready polling (500 ms) performs zero writes while state
  matches and automatically re-applies `AllPointersAsIs` or `TouchScreen` if a
  scene reload creates a fresh `EventSystem` / `InputSystemUIInputModule` or if
  mode drift occurs. Enabling `--log` writes only reflection state transitions
  and installs no inline diagnostic hooks.

`PetitPlanetHooklessTests` (linked without `MinHook`, 63 checks) validates ABI
rejection, metadata-derived non-zero enum literals, delayed `EventSystem` /
`InputSystemUIInputModule` appearance, scene-reload re-sync, drift repair,
degraded pointer sync, thread confinement, and managed-exception handling.

In the 2026-12-31 CN live test (`PID 196852`), `pp-196852.log` confirmed
`TouchScreen=0`, `AllPointersAsIs=2`, `READY` at `+26,109 ms`, and
`pointerBehavior` updated `0 -> 2` via `EventSystem.current` at `+26,359 ms`
with zero subsequent writes or errors. The user confirmed working two-finger
joystick + camera input and deferred residual camera wobble as before; the
process remained connected and responsive past 30 minutes (`00:30:55`) with no
SDK switch-role or logout event. Legacy MinHook headers remain in `games/pp`
only for existing unit tests and are not compiled into the PP payload.
