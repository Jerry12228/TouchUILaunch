# TouchUILaunch 0.8.0

本版新增 **《无限暖暖》（Infinity Nikki，`--IN`）** 原生移动端触控 UI 与虚拟摇杆支持，并默认通过官方 `xstarter.exe -skiplauncher` 无官启窗口直连启动。以下变化以正式版 0.7.1 为基准。

## 无限暖暖（新增 `--IN`）

- 新增 `--IN` 与可选 `--in-launcher` 参数：
  - 默认自动定位最新版本的官方 `xstarter.exe`，以 `-skiplauncher` 启动并经由受管 `CreateProcessW` 中转跟随到新建的 `InfinityNikki.exe` → `X6Game-Win64-Shipping.exe`，无需弹出官启主界面。
  - 仅在需要可见官启主界面时，可通过 `--in-launcher` 显式指向 `launcher.exe`（或 `xstarter.exe` / `InfinityNikki.exe`）。
- 零硬编码 RVA、零代码段内联补丁的 UE 5.4 运行时反射切换：
  - 运行时动态发现 `GObjects`、`FNamePool` 与 `UObject` 布局，仅通过原子替换目标 `UFunction::Func`（`+0xD8`）函数指针槽位接管平台、输入与相机接口，不改写游戏 `.text` 代码段，也不附着已运行进程。
  - 内置只读 Lua 5.4 调用栈解析（`CallInfo → StackValue → LClosure → Proto → TString`），按直接调用模块对 `GameplayStatics.GetPlatformName` 分流：
    - `GameAdapter`、`BP_PaperMultiPlatformManager`、`X6GameLauncher`、`Input`、`UI`、`MainHUd`、`Setting`（除 PC 显示设置外）、`Loading`、相机与触控模块返回 `"Android"`，直接启用移动端标题页、移动端设置页、大世界移动端 HUD、左下角虚拟摇杆与右侧触控按键。
    - `PaperSDK`、`HotUpdate`、`SysLogin`、`LoginModule`、`PackageDownload`、`ClothesPackage`、`DisplaySettingHelper`、`ClothesChange*` 与 3D 场景渲染（`GetPlatformNameInEditorPreviewAndRuntime`）保持 `"Windows"`，保留 PC 登录、热更、资源包与高画质渲染链路。
  - 同步将 `X6InputProcessorHelper` / `PaperInputProcessorHelper` 输入设备类型与 `X6PlayerCameraManagerBase` 相机输入/平台类型切换为 `TouchScreen` / `Mobile`。
- 新增 `InfinityNikki`（`InTests`）离线单元测试，以及 `PayloadDispatch` 与 `validate_cli.py` 回归覆盖。

## 选包和启动

| Windows x64 下载 | 适用场景 |
| --- | --- |
| [Standard 标准包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.8.0/TouchUILaunch-v0.8.0-win-x64-standard.zip) | 无限暖暖及其他支持游戏，或用官方启动器登录异环。使用异环官方模式时请指定 `--nte-official` 或 `--nte-launcher`，标准包不会自动切换到官方启动器。 |
| [NTE Login 独立登录包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.8.0/TouchUILaunch-v0.8.0-win-x64-nte-login.zip) | 标准包全部功能，另含完整的异环独立登录宿主、运行时和依赖。请保留整个 `nte-login-host/` 目录。 |

两个包使用相同的原生 EXE 和 DLL。请先用官方渠道安装并更新游戏，异环独立登录仍需要本机对应地区的 SDK 和配置。
完整解压后阅读 `DISCLAIMER.md`，退出目标游戏及无限暖暖／异环官方启动器，按需选择一条命令并替换为实际路径。

```powershell
.\TouchUILaunch.exe --IN --game "G:\InfinityNikkiGlobal\X6Game\Binaries\Win64\X6Game-Win64-Shipping.exe"
.\TouchUILaunch.exe --PP --game "D:\PetitPlanet\PetitPlanet.exe" --log
.\TouchUILaunch.exe --NTE --nte-official --game "D:\NTE\hd\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"
.\TouchUILaunch.exe --NTE --nte-region CN --game "D:\NTE\hd\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"
.\TouchUILaunch.exe --NTE --nte-region Global --game "D:\NTEGlobal\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"
.\TouchUILaunch.exe --AP --game "D:\AzurPromilia\AzurPromilia.exe"
.\TouchUILaunch.exe --EF --game "D:\Endfield\Endfield.exe" --ef-launcher "D:\Hypergryph Launcher\Games.exe"
.\TouchUILaunch.exe --AK --game "D:\Arknights\Arknights.exe"
```

使用终末地（`--EF`）时请保持 TouchUILaunch 运行直到游戏退出。异环官方模式下，等 TouchUILaunch 提示等待启动时在官方启动器里点击开始；此模式不能与 `--nte-region` 同用。无限暖暖主界面右上角图标文字由游戏内 **设置 → 功能 → 开启功能入口名称显示** 控制。排查问题时可追加 `--log`。

## 已知问题

- **无限暖暖**：仅在国际服 `3.0.1.3017` 上完成开发版实机验收；国服客户端及其他版本尚未单独实测。偶发在游戏自检或启动器初始化早期退出时重试启动即可。
- **星布谷地**：PC 1.0.0 串流下使用鼠标或触摸拖动仍可能出现相近程度的视角晃动，原因未定，按用户要求搁置不修。
- **异环**：国服通过 Moonlight／Sunshine 原生触摸操作时，每次打开手机／ESC 菜单后首次滑动仍会失败，松手再滑一次即可翻页；设置列表按住拖动时滚动距离仍大于手指移动距离。

## 验证范围

- **无限暖暖实机验证（开发构建）**：2026-12-31 至 2027-01-01 在国际服 `3.0.1.3017`（`X6Game-Win64-Shipping.exe`，UE `5.4.4-0+UE5-X6Game`）完成实机验收：确认 `xstarter.exe -skiplauncher` 无官启窗口直连启动、PC 账号登录与热更/SDK 链路正常、无需手动切换直接进入移动端标题页/设置页/大世界 HUD，左下角虚拟摇杆、右侧动作按键、触屏转视角及按钮点击均正常可用；并确认右上角图标文字可由游戏内「开启功能入口名称显示」开关控制。
- **其他游戏**：沿用 [0.7.1 发布说明](RELEASE_0.7.1.md) 与 [0.7.0 发布说明](RELEASE_0.7.0.md) 中的开发版实测边界，本版未改动其他游戏的运行时行为。
- **最终发布包离线验证**：本次两个正式包均完成完整离线构建、自动化测试、独立登录宿主校验与解压复核，具体结果见 [release.json](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.8.0/release.json)。最终 ZIP 与无 `--log` 最终整理构建未另行启动真实游戏或串流复测（已离线核对无 `--log` 路径与实机验收路径执行同一套 Lua 路由与槽位逻辑）。可用 [SHA256SUMS.txt](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.8.0/SHA256SUMS.txt) 校验下载文件。

## English summary

0.8.0 adds **Infinity Nikki (`--IN`)** native mobile touch UI and virtual joystick support, launching by default through the official `xstarter.exe -skiplauncher` entry (no visible launcher window, overridable via `--in-launcher`).

The Infinity Nikki payload discovers UE 5.4 `GObjects`, `FNamePool`, and `UFunction::Func` slots dynamically with zero hardcoded RVAs and zero inline `.text` writes. Using a read-only Lua 5.4 call-stack walker (`CallInfo -> StackValue -> LClosure -> Proto -> TString`), it routes `GameplayStatics.GetPlatformName` to `"Android"` for UI, HUD, multi-platform, input, camera, and mobile settings modules (`GameAdapter`, `BP_PaperMultiPlatformManager`, `X6GameLauncher`, `InputModule`, `UIModule`, `MainHudModule`, `SettingModule`, etc.) while keeping `PaperSDK`, `HotUpdate`, `SysLogin`, downloads, PC display settings, character clothing/material loaders, and `GetPlatformNameInEditorPreviewAndRuntime` on `"Windows"`. Input and camera device/platform getters are switched to `TouchScreen` / `Mobile`.

Choose **NTE Login** for independent CN/Global NTE login. With **Standard**, use `--nte-official` or `--nte-launcher` for NTE; all other supported games including Infinity Nikki work with both packages.

In a live development test on Infinity Nikki Global `3.0.1.3017`, direct `xstarter -skiplauncher` startup, PC login, mobile login/settings screens, mobile world HUD, left virtual joystick, touch camera, and action buttons all worked on startup without manual toggling. CN Infinity Nikki builds and final release ZIP archives were not separately live-tested; final release packages were verified offline.
