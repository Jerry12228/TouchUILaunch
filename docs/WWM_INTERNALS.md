# Where Winds Meet (WWM) internals

`--WWM` enables the built-in mobile touch UI in Where Winds Meet (`wwm.exe` /
`yysls.exe`, NetEase Messiah Engine) with **zero DLL injection, zero memory
patching, and zero modification to shipped game files**.

## Mechanism

1. **Client-side cloud mobile UI mode (`IS_CLOUD_GAME_X_MOBILE`)**:
   - The Windows client ships the full mobile UI layouts (`UIScript/multiplatform.info`,
     mobile HUD/joystick/skill CSBs, and `*_m.csb` layouts) alongside PC DX12/DLSS/FSR
     rendering.
   - When UniSDK reports `CLOUD_GAME_CLIENT_PLATFORM == "ad"`, `imp_cloudgame.lua`
     (`LoginDoneWithDetail` -> `_do_on_cloud_game_login_done_task`) switches
     `UIPlatformManager` to `UI_PLATFORM_MOBILE`, disables mouse hover, shows the
     cursor (`SHOW_MOUSE_MOBILE`), and ignores keyboard/mouse inputs for auto-switching
     back to PC UI.
2. **Zero-injection `NtUniSdkBase.dll` config entry (`ntunisdk.cfg`)**:
   - `NtUniSDK::SdkMgr::init` in `NtUniSdkBase.dll` unconditionally loads the first
     existing JSON config file beside `NtUniSdkBase.dll` in priority order:
     `ntunisdk.cfg` -> `ntunisdk` -> `ntunisdk_config` (shipped Global default: `{"EB":"1"}`).
   - All parsed key-value pairs are inserted into `SdkMgr` before `ntInit` and forwarded
     to the first-level channel SDK (`NtUniSdkMpayOversea.dll`) via `SetPropStr`.

## Launcher lifecycle ([`wwm_launch.hpp`](../games/wwm/include/wwm_launch.hpp))

- Accepts `wwm.exe` (Global) or `yysls.exe` (CN) via `--WWM --game <exe>`.
- Requires `NtUniSdkBase.dll` beside the selected executable; does not require
  `TouchUILaunch.dll`.
- Discovers both the selected executable directory and any mirrored
  `Engine\Binaries\<arch>` / `LocalData\Patch\BinPatch\Engine\Binaries\<arch>`
  directory containing `NtUniSdkBase.dll`.
- Reads the existing highest-priority UniSDK config in each target directory to
  preserve all shipped keys (such as `"EB":"1"`), merges
  `"CLOUD_GAME_CLIENT_PLATFORM":"ad"` and default zero-notch
  `"CLOUD_GAME_CLIENT_DEVICE_INFO":"{\"hasCutout\":false,\"cutoutWidth\":0}"`,
  and writes temporary UTF-8 (no BOM) `ntunisdk.cfg`.
- Launches the newly created game process directly (no suspended initialization
  or injection), releases child ownership so the game is never killed on launcher
  interruption, and waits for the game to exit.
- On game exit or launcher console Ctrl+C/close (`ActiveGuardScope`), removes any
  temporary `ntunisdk.cfg` it created (or restores exact original bytes if a user
  already had `ntunisdk.cfg`), leaving `ntunisdk_config` and all original game files
  completely untouched.

## Verification & live evidence

- Unit tests: `WwmTests` (`games/wwm/tests/wwm_tests.cpp`) verify JSON merging,
  BOM handling, missing `NtUniSdkBase.dll` rejection, base/BinPatch mirroring,
  pre-existing `ntunisdk.cfg` restoration, and idempotent cleanup.
- CLI tests: `launcher/tests/validate_cli.py` verifies `--WWM` help, flag conflicts,
  `wwm.exe`/`yysls.exe` matching, already-running rejection, standalone launch without
  `TouchUILaunch.dll`, and elevation gating.
- Live test (2027-01-02, Global Lite `r57851-20261231161716`, `G:\wwm_lite`):
  user confirmed normal official login, automatic switch to full mobile touch HUD
  and mobile settings (`控制设备: 触屏`), simultaneous multi-touch (virtual joystick +
  camera/skills) working natively, and mouse/keyboard no longer snapping back to PC UI.
  Pinch-to-zoom was not observed in the tested prologue scene; camera zoom behavior
  in open-world scenes remains optional/unverified.
