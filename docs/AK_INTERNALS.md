# Arknights UI and touch input

The experimental `--AK --game <Arknights.exe>` path supports the recovered
Arknights PC 37.7.41 contracts and the 2026-11-22 CN client whose `IsPCMode`
body matches that recovery. The production code resolves live IL2CPP metadata
and Unity internal calls, then cross-checks `IsPCMode` with a masked GameAssembly
signature. It contains no client RVAs, file hashes, external metadata
dependency, platform override, or installed-file patch.

## Launch and ownership

The launcher rejects an already-running Arknights process, creates its own
suspended child, and maps the adjacent `TouchUILaunch.dll`. AK uses its own
Log/Ready/Failed named objects. The shared dispatcher rejects mixed or partial
AK/ZZZ/NTE/EF activation. Initialization failure/exit/timeout keeps child cleanup
with the launcher; only verified readiness releases the owned child.

The payload pins itself and GameAssembly, waits for a visible owned
`UnityWndClass` window, and schedules a USER32 timer. Managed metadata calls and
`runtime_invoke` run only on that window's attached IL2CPP thread. Subclass
installation also runs on the window thread, as required by ComCtl32. The
loader worker does not attach to the managed runtime.

## UI selection

`Torappu.Common.dll / Torappu.DeviceInfoUtil` exposes exactly one static
non-generic `bool IsPCMode()`. In the examined PC implementation it invokes an
XLua hotfix delegate when present and otherwise returns true. `SetPCMode(bool)`
has no native fallback implementation, so repeatedly invoking that setter does
not establish mobile mode.

The `IsPCMode` detour returns false for UI/input callers, including native UI
display checks, PC input-helper initialization, cursor management, and callers
through Lua's managed binding. The original getter remains available for these
confirmed direct native callers:

- `Networker.CheckIfUseBestHttp`, nested `PostRetryContext.Init`, and the
  `_PostImpl` / `_PostWithProperNetworkUtil` coroutine `MoveNext` methods.
- `HotUpdater._UsePCFullResourceMode` and
  `GradingController.GetCurrentPlatform`.
- `FpsCacheSingleton._ApplyEntity`, `AudioManager.OnApplicationFocus`, and
  `LocalTrackGenerator._PCKeySettingTracks`.
- `CameraGyroController.IsGyroSupported` / `_EnableAutoUpdate` when those
  methods still exist, and `StandaloneGyroSimulator.IsSupported`.

These methods are located by metadata names, and their native unwind ranges
identify return addresses. The loaded `IsPCMode` entry must also be the unique
match of the recovered instruction signature. Image, class, and method names
are read only when the pointed-to C string is committed and terminated.
Missing/ambiguous contracts or missing unwind data fail initialization.
`CameraGyroController` methods that disappeared on the CN client are skipped
rather than treated as a hard contract failure. This policy preserves the observed native network/resource/
performance paths; it does not claim to classify arbitrary future Lua hotfix
call stacks. OS platform, SDK identity, frame rate, and installed settings are
not patched.

Ready requires `il2cpp_runtime_invoke(IsPCMode)` to return a boxed false value
on the attached window thread after all input hooks and the window subclass are
installed. This is an initialization check, not a screenshot or gameplay claim.

## Input contract

`UnityEngine.InputLegacyModule.dll / UnityEngine.Touch` must have a 68-byte value
layout with validated field positions. The bridge detours the resolved Unity
native internal calls:

```text
UnityEngine.Input::get_touchCount()
UnityEngine.Input::GetTouch_Injected(System.Int32,UnityEngine.Touch&)
UnityEngine.Input::get_touchSupported()
```

Frame identity and dimensions come from Unity Time/Screen icalls. Windows
`WM_TOUCH` and touch-typed `WM_POINTER` records become normalized contacts with
stable finger IDs. Coordinates convert from the client top-left origin to
Unity's bottom-left origin. The existing tested touch state machine provides
Began/Moved/Stationary/Ended/Canceled phases, quick taps, deltas, and up to ten
contacts.

One input source owns an active gesture. Parallel WM_TOUCH/WM_POINTER delivery
is deduplicated. Count and GetTouch consume the same snapshot throughout a
Unity frame, including terminal contacts and two empty tail frames. Native
Unity input remains the fallback when there is no bridge-owned frame; indices
from the two sources are never mixed.

The game already calls `ProcessTouchEvents` before mouse processing. Its map
`TouchWrapper` similarly prefers Unity touches and otherwise uses mouse input.
The bridge supplies that existing path, including multi-contact gestures.
Touch-promoted mouse messages are suppressed during owned input using Windows'
message-extra-info signature. Real mouse and pen messages are preserved.

WM_TOUCH is inspected before forwarding to `DefSubclassProc`; the native handler
retains ownership of `HTOUCHINPUT`. Focus/capture loss cancels contacts. Native
callbacks and trampolines remain resident until process exit; no unload or
reattach path is supported. Deactivation becomes pass-through. Fixture removal
is available only after all callers stop.

Windows API references: [WM_TOUCH handle ownership](https://learn.microsoft.com/en-us/windows/win32/wintouch/wm-touchdown),
[SetWindowSubclass thread requirement](https://learn.microsoft.com/en-us/windows/win32/api/commctrl/nf-commctrl-setwindowsubclass),
[promoted mouse signatures](https://learn.microsoft.com/en-us/windows/win32/tablet/system-events-and-mouse-messages).

## Automated and static verification

`ArknightsTests` exercises synthetic live metadata, ABI/ambiguity rejection,
optional missing gyro PC methods, unique and masked `IsPCMode` signatures,
actual MinHook predicate/input detours, preserved native callers, native
fallback, two contacts, source deduplication, quick taps, cancellation, and
stable frames. `PayloadDispatchTests` loads the production DLL in owned
wrong-process/conflict/partial AK fixtures. CLI checks cover selection,
explicit paths, probe rejection, and already-running process protection.

The 37.7.41 static research verifies 17 IDA function bodies (7,149 bytes) against
the disk DLL and maps 54 direct call sites to recovered metadata. Static evidence
does not establish live hotfix, login, or gameplay behavior.

The Windows x64 Release build and package passed 17 default CTest cases,
278 CLI checks, and the package/dependency-boundary checks. The final AK-specific
fixture reports 34 checks. After the last diagnostics change, the AK and shared
payload-dispatch cases were rerun successfully. Optional external GI/ZZZ/SR
sample checks and the optional NTE login host were outside this run.

## Live acceptance — 2026-11-29

The user confirmed that testing passed for the Arknights PC 37.7.41 mobile UI
and touch-input task. This is user-reported live acceptance, distinct from the
automated fixtures and the runtime readiness check.

The successful session's payload log records:

```text
[+14797 ms] Installed mobile UI predicate and Unity touch count/support/GetTouch hooks; preserved PC caller ranges=12
[+14797 ms] READY: IsPCMode=false verified on attached Unity window thread; native touch bridge active
[+498609 ms] input WM_TOUCH=1857 WM_POINTER=1857 promoted_mouse_filtered=0
```

The launcher also reports that the mobile predicate and Windows multitouch
bridge were verified. These logs establish initialization and Windows touch
delivery; the user's confirmation establishes the observed functional result.
They do not identify the hardware or streaming mode, prove every contact was
consumed, or exercise promoted-mouse filtering (that counter remained zero).

The device, streaming client, screenshot, and individual gesture results were
not recorded. Future client/device acceptance should explicitly cover mobile
visibility/key-card removal, ordinary mouse controls, taps and scrolls,
operator drag/drop/direction selection, two-finger map gestures, fast lift/re-touch,
and focus loss. A mouse-only streaming mode cannot convey independent
multi-contact input to Windows.

## Analysis-tool warning

The first real launch on 2026-11-29 mapped the payload successfully, then the
client displayed an analysis-tool warning and exited while the worker was still
waiting for GameAssembly and the Unity window. No UI/input hook readiness was
reported in that attempt; the later session above reached Ready. Save and exit
analysis tools before retrying this warning: the runtime does not depend on an
open IDA instance. The implementation does not disable the client's tool detection.
