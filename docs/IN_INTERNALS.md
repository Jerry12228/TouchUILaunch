# Infinity Nikki (`--IN`) Internals

Infinity Nikki (`X6Game-Win64-Shipping.exe`, UE `5.4.4-0+UE5-X6Game`) runs a
Lua 5.4 UI/gameplay layer on top of Unreal Engine 5.4 and uses an official
multi-stage launcher chain (`xstarter.exe` -> `InfinityNikki.exe` ->
`X6Game-Win64-Shipping.exe`).

## Launch chain and owned relay

- [in_launcher.hpp](../games/in/include/in_launcher.hpp) discovers the official
  start entry automatically unless `--in-launcher` overrides it:
  1. Latest versioned `xstarter.exe` next to the installed launcher (started
     with `-skiplauncher`, so no visible launcher UI window is opened).
  2. Fallback to `launcher.exe` or `InfinityNikki.exe` when explicitly passed
     via `--in-launcher`.
- [in_launch.hpp](../games/in/include/in_launch.hpp) and
  [games/in/src/relay.cpp](../games/in/src/relay.cpp) install a scoped
  `CreateProcessW` relay in the newly created official parent, follow only new
  owned bridge/game children matching the configured installation paths, and
  map `TouchUILaunch.dll` into `X6Game-Win64-Shipping.exe` before its main
  thread runs. Already-running game or launcher processes are rejected; nothing
  is attached to pre-existing PIDs.

## Zero-RVA UE5.4 reflection and `UFunction::Func` slot hooks

- [in_discovery.hpp](../games/in/include/in_discovery.hpp) discovers
  `GObjects` (`FChunkedFixedUObjectArray`, `item_size = 0x18`), `FNamePool`
  (`blocks_offset = 0x10` or `0x18`), and verified `UObject` field offsets
  (`Class`, `Name`, `Outer`) from live module sections with zero hardcoded
  version RVAs.
- [in_callbacks.hpp](../games/in/include/in_callbacks.hpp) and
  [games/in/src/payload.cpp](../games/in/src/payload.cpp) swap only native
  `UFunction::Func` (`+0xD8`) function-pointer slots inside live UE objects via
  atomic compare-and-exchange (no inline `.text` writes inside the game image):
  - `GameplayStatics.GetPlatformName`: selective per-Lua-caller routing.
  - `GameplayStatics.GetPlatformNameInEditorPreviewAndRuntime`: observe-only
    (preserved as `"Windows"` to keep PC 3D lighting, sky, and materials).
  - `X6InputProcessorHelper.GetCurInputDeviceKeyType` /
    `PaperInputProcessorHelper.GetCurInputDeviceKeyType`: forced to
    `TouchScreen (4)`.
  - `X6PlayerCameraManagerBase.GetX6CameraInputDeviceType`: forced to
    `TouchScreen (3)`.
  - `X6PlayerCameraManagerBase.GetX6CameraPlatformType`: forced to
    `Mobile (2)`.
  - `PaperStreamingSubsystem.GetEffectivePreviewPlatformName`: rewritten in
    place to `"Android"`.

## Lua 5.4 selective platform routing

Returning `"Android"` unconditionally from `GameplayStatics.GetPlatformName`
breaks PC `PaperSDK` login, `HotUpdate`, `patchlist`/`gosserverlist`, and PC
display/character resource paths because the Windows binary lacks Android JNI
bridges. Returning `"Android"` too late leaves `GameAdapter` and
`BP_PaperMultiPlatformManager_C` initialized to `"PC"`.

[in_lua_probe.hpp](../games/in/include/in_lua_probe.hpp) resolves the live Lua
5.4 `lua_State*` on the current thread stack and walks `CallInfo -> StackValue
-> LClosure -> Proto -> TString*` read-only under SEH (calling zero game
functions), then routes `GetPlatformName()` per direct non-wrapper Lua caller
(skipping `PaperGlobalFunctions.lua` and `Utils/GameplayHelpers.lua`):

- **Always `"Windows"`**: any stack containing `PaperSDK`, plus direct callers
  in `HotUpdate/`, `SysLogin/`, `LoginModule`, `PackageDownload`,
  `ClothesPackage`, `ClothesChange*`, `GFManage`, `Analytics/`,
  `PerfSceneMonitor`, `PaperNetworkMgr`, `BinkMedia`, `DisplaySettingHelper`,
  and `PaperDataMgr`.
- **Rewritten in place to `"Android"`** (same-length UTF-16 `FString` overwrite
  without custom allocation): `GameAdapter`, `BP_PaperMultiPlatformManager`,
  `GameBP/`, `X6GameLauncher`, `Logics/Input/`, `Logics/UI/`,
  `Logics/MainHUd/`, `PaperPanelManager`, `Logics/Setting/` (except
  `DisplaySettingHelper`), `Logics/CenterInfo/`, `Logics/Loading/`,
  `Logics/FeatureUnlock/`, `@UI/` (except `SysLogin/`), `NikkiPlayerController`,
  `CameraPlayerSettingProcessor`, `Logics/Ability/`, `Logics/Combat/`,
  `Logics/Photograph`, `UTC`, and `Joystick`.

## Verification and live acceptance

- **Offline unit tests**: `InfinityNikki` (`InTests`) verifies CLI/registry
  handling, relay path classification, `xstarter.exe -skiplauncher` discovery,
  in-place UE `FString` rewrite, synthetic UE5.4 reflection discovery and
  rollback, synthetic Lua 5.4 `CallInfo -> Proto -> TString` walking, and
  per-module routing rules; `PayloadDispatch` and `validate_cli.py` verify
  exclusive worker dispatch and CLI contracts.
- **Live acceptance (2026-12-31 / 2027-01-01, Global `3.0.1.3017`, `X6Game-Win64-Shipping.exe`, UE `5.4.4-0+UE5-X6Game`)**:
  - Clean `xstarter.exe -skiplauncher` launch without visible official launcher
    window.
  - PC login, `HotUpdate`, `patchlist`, `gosserverlist`, `ace/start`, and
    `pay/productinfo` completed with zero errors in `"Windows"` SDK mode.
  - Title screen (`WBP_Login_Mobile_C`), vertical-sidebar Settings
    (`WBP_Setting_Main_Mobile_C`), world Mobile HUD (`MobileCustomLayout` /
    `MobileCustomButton`, `SetWidgetIndexByPlatformKey(key=Mobile)`,
    `SetUserSpecifiedScaleByPlatformKey(key=Mobile)`), left virtual joystick,
    right action buttons, touch camera, and touch interaction all initialized
    directly on startup without manual toggling.
  - Top-right HUD icon text labels follow the official in-game setting
    (`Settings → Features → Show Function Entry Names` /
    `设置 → 功能 → 开启功能入口名称显示`).
  - CN client builds and final packaged release ZIPs were not separately
    re-tested live.
