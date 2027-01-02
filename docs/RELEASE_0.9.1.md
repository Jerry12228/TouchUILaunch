# TouchUILaunch 0.9.1

本版针对 **《异环》（NTE，`--NTE`）** 新增默认注入模式下的无文件运行时触控过滤增强，并基于 [Issue #18](https://github.com/Jerry12228/TouchUILaunch/issues/18) 新增可选的无注入备选模式 `--nte-no-inject`（同时支持国服／国际服、独立登录与官方启动器）。以下变化以正式版 0.9.0 为基准。

## 异环（`--NTE`）更新

### 1. 默认 DLL 注入模式：无文件运行时触控滑动增强（首选）

- **控制台级 CVar 优先级提升**：在 [nte_input.hpp](../games/nte/include/nte_input.hpp) 中动态定位 `Slate.PreventDuplicateMouseEventsForTouchForWindows7` 注册点对应的 `FAutoConsoleObject`（校验 `+0x50` `RefValue` 指向同一全局变量后），在窗口线程调用原生 `IConsoleVariable::Set(L"1", ECVF_SetByConsole)`（`0x0A000000`），同步更新底层变量与镜像值并提升优先级至最高控制台级，无需改动 `Engine.ini` 即可防止后续画质／配置重载将其刷回 `0`。
- **原生低级鼠标过滤**：在注入启动链路自动透传 UE 原生 `-FilterLowLevelMouse`（独立登录直接传给 `HTGame.exe`，官启通过 `gameCmd` 转发），由 `FWindowsApplication` 在 `WH_MOUSE_LL` 层过滤带 `0xFF515700` 签名的触控提升鼠标消息。
- 保留完整触控导航（`Touch`）与妮夏 HUD 修正（`GSkillPanel` 独立按钮与 `SwingTraversalCanvas` 桌面 `L Shift` 提示隐藏），继续作为 `--NTE` 默认首选模式。

### 2. 新增无注入备选模式（`--nte-no-inject`）

- 感谢 `tignioj` 在 #18 中提供的云游戏参数与 `Engine.ini` 方案。附加 `--nte-no-inject` 后无需加载 `TouchUILaunch.dll`：
  - **按区自动选参**：国服传递 `-osType=11 -cloudgame=1`（嵌套 `hd/Client/...` 独立登录自动补 `--saveddirsuffix=Hd`）；国际服仅传递 `-cloudgame=1`（规避额外传入 `-osType=11` 在国际服 1.6.4 触发登录回调死循环的问题）。
  - **临时只读 `Engine.ini` 守护**：按地区与画质目录自动定位 `%LOCALAPPDATA%\HT\<Saved|Saved_Hd|Saved_Global|Saved_GlobalHd>\Config\Windows\Engine.ini`（支持 `--extra` 显式 `--saveddirsuffix=` 覆盖），按节合并保留原文件加密／自定义内容并写入 `[SystemSettings]\r\nSlate.PreventDuplicateMouseEventsForTouchForWindows7=1`，临时设为只读；启动器轻量驻留等待游戏退出或窗口关闭后，按原字节与原文件属性无损还原。
  - 同时兼容默认独立登录与 `--nte-official` / `--nte-launcher` 官启模式；国际服官启自动发现优先选择 `NTEGlobal/NTEGlobalLauncher.exe`。
- 新增 `NTECloud`（`NteCloudTests`）单元测试与 `NTEInput` `IConsoleVariable::Set` 单元测试，并扩展 `validate_cli.py` 回归覆盖。

## 选包和启动

| Windows x64 下载 | 适用场景 |
| --- | --- |
| [Standard 标准包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.9.1/TouchUILaunch-v0.9.1-win-x64-standard.zip) | 燕云十六声、无限暖暖及其他支持游戏，或用官方启动器登录异环（含 `--nte-official` 与 `--nte-no-inject --nte-official`）。标准包不含 `nte-login-host/`，不会自动切换到官方启动器。 |
| [NTE Login 独立登录包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.9.1/TouchUILaunch-v0.9.1-win-x64-nte-login.zip) | 标准包全部功能，另含完整的异环独立登录宿主、运行时和依赖。请保留整个 `nte-login-host/` 目录。 |

两个包使用相同的原生 EXE 和 DLL。请先用官方渠道安装并更新游戏，异环独立登录仍需要本机对应地区的 SDK 和配置。
完整解压后阅读 `DISCLAIMER.md`，退出目标游戏及对应官方启动器，按需选择一条命令并替换为实际路径。

```powershell
# 异环：默认 DLL 注入模式（首选）
.\TouchUILaunch.exe --NTE --game "D:\NTE\hd\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"
.\TouchUILaunch.exe --NTE --nte-official --game "D:\NTE\hd\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"

# 异环：可选无注入备选模式（独立登录 / 官方启动器）
.\TouchUILaunch.exe --NTE --nte-no-inject --game "D:\NTE\hd\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"
.\TouchUILaunch.exe --NTE --nte-no-inject --nte-official --game "D:\NTEGlobal\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"

# 其他游戏
.\TouchUILaunch.exe --WWM --game "G:\wwm_lite\Engine\Binaries\Win64r\wwm.exe"
.\TouchUILaunch.exe --IN --game "G:\InfinityNikkiGlobal\X6Game\Binaries\Win64\X6Game-Win64-Shipping.exe"
.\TouchUILaunch.exe --PP --game "D:\PetitPlanet\PetitPlanet.exe" --log
.\TouchUILaunch.exe --AP --game "D:\AzurPromilia\AzurPromilia.exe"
.\TouchUILaunch.exe --EF --game "D:\Endfield\Endfield.exe" --ef-launcher "D:\Hypergryph Launcher\Games.exe"
.\TouchUILaunch.exe --AK --game "D:\Arknights\Arknights.exe"
```

使用 `--NTE --nte-no-inject`、`--WWM` 与 `--EF` 时请保持 TouchUILaunch 运行直到游戏退出（`--NTE --nte-no-inject` 退出后自动还原临时只读 `Engine.ini`）。排查问题时可追加 `--log`。

## 已知问题

- **异环无注入备选模式（`--nte-no-inject`）**：仍会保留部分键盘键位提示，且少数操作仅支持键鼠；妮夏都市技能在该模式下尚未经过持有角色账号的实机施放验收。日常使用建议保持默认 DLL 注入模式；若异常断电或强杀进程导致临时只读 `Engine.ini` 未还原，取消对应 `Saved*` 目录下 `Engine.ini` 的只读属性即可。
- **燕云十六声**：仅在国际服 Lite `r57851-20261231161716`（`wwm.exe`）完成开发版实机验收；国服客户端（`yysls.exe`）及其他版本尚未单独实测。序章实测中未观察到双指捏合缩放视角。
- **无限暖暖**：仅在国际服 `3.0.1.3017` 上完成开发版实机验收；国服客户端及其他版本尚未单独实测。偶发启动早期退出时重试即可。
- **星布谷地**：PC 1.0.0 串流下使用鼠标或触摸拖动仍可能出现相近程度的视角晃动，按用户要求暂缓。

## 验证范围

- **异环实机验证（开发构建，2027-01-02）**：
  - **默认注入模式（含 `IConsoleVariable::Set(ECVF_SetByConsole)` + `-FilterLowLevelMouse`）**：用户确认大地图拖动、ESC/手机菜单翻页与列表滚动表现正常；日志确认 `cvar_flags=0x0->0xa000000` 及两条妮夏 HUD 修正安装正常（妮夏实际施放沿用 2026-12-28 #8 r5 角色实测结论）。
  - **无注入备选模式（`--nte-no-inject`）**：国服 HD 1.6.8 与国际服 UHD 1.6.4 的独立登录与官方启动器共四种场景全部通过登录进世界、触控 UI 启用、大地图拖动与退出后 `Engine.ini` 逐字节/属性还原核验（国际服 HD `Saved_GlobalHd` 尚无本机安装未实测）。
- **其他游戏**：沿用 [0.9.0 发布说明](RELEASE_0.9.0.md)、[0.8.0 发布说明](RELEASE_0.8.0.md) 与 [0.7.1 发布说明](RELEASE_0.7.1.md) 中的开发版实测边界，本版未改动其他游戏的运行时行为。
- **最终发布包离线验证**：本次两个正式包均完成完整离线构建、自动化测试、独立登录宿主校验与解压复核，具体结果见 [release.json](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.9.1/release.json)。最终 ZIP 包未另行启动真实游戏复测。可用 [SHA256SUMS.txt](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.9.1/SHA256SUMS.txt) 校验下载文件。

## English summary

0.9.1 improves **Neverness to Everness (`--NTE`)** touch input in the default DLL injection mode without modifying `Engine.ini`, and adds an optional zero-injection mode (`--nte-no-inject`, addressing [Issue #18](https://github.com/Jerry12228/TouchUILaunch/issues/18)) for both CN and Global clients across independent login and official launcher flows.

- **Default DLL injection mode (preferred)**: `nte_input.hpp` now resolves the `FAutoConsoleObject` paired with `Slate.PreventDuplicateMouseEventsForTouchForWindows7`, validates its `+0x50` `RefValue` pointer, and invokes `IConsoleVariable::Set(L"1", ECVF_SetByConsole)` (`0x0A000000`) on the window thread so later config/scalability reloads cannot reset it to `0`. Injected launches also forward UE's native `-FilterLowLevelMouse` flag (`WH_MOUSE_LL` `0xFF515700` promoted-mouse filter) without touching `Engine.ini`.
- **Optional zero-injection mode (`--nte-no-inject`)**: launches without loading `TouchUILaunch.dll`, passing `-osType=11 -cloudgame=1` for CN (plus `--saveddirsuffix=Hd` for nested HD independent login) and `-cloudgame=1` only for Global (avoiding the Global 1.6.4 login callback loop triggered by `-osType=11`). Before launch it merges `Slate.PreventDuplicateMouseEventsForTouchForWindows7=1` into `%LOCALAPPDATA%\HT\Saved*\Config\Windows\Engine.ini` as a temporary read-only file, restoring exact original bytes and file attributes on game exit or launcher termination. Because zero-injection mode still leaves some desktop key prompts visible and certain actions keyboard/mouse-only (and Nitsa's city skill has not been live-tested in zero-injection mode), DLL injection remains the default.

Choose **NTE Login** for independent CN/Global NTE login. With **Standard**, use `--nte-official` or `--nte-launcher` for NTE (with or without `--nte-no-inject`). Live development testing confirmed all four zero-injection scenarios (CN HD 1.6.8 & Global UHD 1.6.4, independent & official) and normal touch dragging/paging/scrolling in the updated default injected build; final packaged ZIP archives were verified offline.
