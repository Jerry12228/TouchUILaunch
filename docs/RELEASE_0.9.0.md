# TouchUILaunch 0.9.0

本版新增 **《燕云十六声》（Where Winds Meet，`--WWM`）** 零注入移动端触控 UI 启动支持（兼容国际服 `wwm.exe` 与国服 `yysls.exe`，可脱离官启直接启动），并包含自 0.8.0 以来主线新增的双语 GitHub Issue 表单模板。以下变化以正式版 0.8.0 为基准。

## 燕云十六声（新增 `--WWM`）

- 新增 `--WWM` 参数（兼容 `wwm.exe` 与 `yysls.exe`），**无需 DLL 注入、无需 `TouchUILaunch.dll`、不改写游戏 `.text` 代码段、也不修改任何原游戏文件**：
  - 校验所选可执行文件同目录存在 `NtUniSdkBase.dll`，并自动镜像匹配同目录组中的 `Engine\Binaries\<arch>` 与 `LocalData\Patch\BinPatch\Engine\Binaries\<arch>`。
  - 启动前读取同目录原有 UniSDK 配置（如国际服自带的 `ntunisdk_config` 中的 `"EB":"1"`），保留全部原有键值后写出临时 UTF-8（无 BOM）`ntunisdk.cfg`，设置 `"CLOUD_GAME_CLIENT_PLATFORM":"ad"` 与零刘海 `"CLOUD_GAME_CLIENT_DEVICE_INFO":"{\"hasCutout\":false,\"cutoutWidth\":0}"`，触发游戏内置 `IS_CLOUD_GAME_X_MOBILE` 移动端触控 UI（登录后自动切入移动 HUD、动态摇杆与移动设置页，保留 PC 渲染，且点击鼠标/键盘不会切回 PC UI）。
  - 直接启动新建的 `wwm.exe` / `yysls.exe`（可脱离官启启动），并保持 TouchUILaunch 运行至游戏退出；游戏退出或关闭启动器控制台时自动删除临时 `ntunisdk.cfg`（若用户原本存在自定义 `ntunisdk.cfg` 则按原字节复原），不影响后续通过官启进入 PC 模式。
- 新增 `WhereWindsMeet`（`WwmTests`）离线单元测试（覆盖 JSON 合并/BOM 处理、缺失 `NtUniSdkBase.dll` 拦截、基础目录与 `BinPatch` 镜像、既有 `ntunisdk.cfg` 备份复原与幂等清理），以及 `validate_cli.py` 与 `validate_memory_boundary.py` 回归覆盖。

## 选包和启动

| Windows x64 下载 | 适用场景 |
| --- | --- |
| [Standard 标准包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.9.0/TouchUILaunch-v0.9.0-win-x64-standard.zip) | 燕云十六声、无限暖暖及其他支持游戏，或用官方启动器登录异环。使用异环官方模式时请指定 `--nte-official` 或 `--nte-launcher`，标准包不会自动切换到官方启动器。 |
| [NTE Login 独立登录包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.9.0/TouchUILaunch-v0.9.0-win-x64-nte-login.zip) | 标准包全部功能，另含完整的异环独立登录宿主、运行时和依赖。请保留整个 `nte-login-host/` 目录。 |

两个包使用相同的原生 EXE 和 DLL。请先用官方渠道安装并更新游戏，异环独立登录仍需要本机对应地区的 SDK 和配置。
完整解压后阅读 `DISCLAIMER.md`，退出目标游戏及对应官方启动器，按需选择一条命令并替换为实际路径。

```powershell
.\TouchUILaunch.exe --WWM --game "G:\wwm_lite\Engine\Binaries\Win64r\wwm.exe"
.\TouchUILaunch.exe --IN --game "G:\InfinityNikkiGlobal\X6Game\Binaries\Win64\X6Game-Win64-Shipping.exe"
.\TouchUILaunch.exe --PP --game "D:\PetitPlanet\PetitPlanet.exe" --log
.\TouchUILaunch.exe --NTE --nte-official --game "D:\NTE\hd\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"
.\TouchUILaunch.exe --NTE --nte-region CN --game "D:\NTE\hd\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"
.\TouchUILaunch.exe --NTE --nte-region Global --game "D:\NTEGlobal\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"
.\TouchUILaunch.exe --AP --game "D:\AzurPromilia\AzurPromilia.exe"
.\TouchUILaunch.exe --EF --game "D:\Endfield\Endfield.exe" --ef-launcher "D:\Hypergryph Launcher\Games.exe"
.\TouchUILaunch.exe --AK --game "D:\Arknights\Arknights.exe"
```

使用燕云十六声（`--WWM`）与终末地（`--EF`）时请保持 TouchUILaunch 运行直到游戏退出（`--WWM` 退出后自动清理临时 `ntunisdk.cfg`）。异环官方模式下，等 TouchUILaunch 提示等待启动时在官方启动器里点击开始；此模式不能与 `--nte-region` 同用。无限暖暖主界面右上角图标文字由游戏内 **设置 → 功能 → 开启功能入口名称显示** 控制。排查问题时可追加 `--log`。

## 已知问题

- **燕云十六声**：仅在国际服 Lite `r57851-20261231161716`（`wwm.exe`）完成开发版实机验收；国服客户端（`yysls.exe`）及其他版本尚未单独实测。序章实测中未观察到双指捏合缩放视角（摇杆、转视角、技能按键与多指并发均正常）；若游戏更新或异常中断未经过正常退出，重启 `--WWM` 或手动删除 `NtUniSdkBase.dll` 同目录的临时 `ntunisdk.cfg` 即可恢复原状。
- **无限暖暖**：仅在国际服 `3.0.1.3017` 上完成开发版实机验收；国服客户端及其他版本尚未单独实测。偶发在游戏自检或启动器初始化早期退出时重试启动即可。
- **星布谷地**：PC 1.0.0 串流下使用鼠标或触摸拖动仍可能出现相近程度的视角晃动，原因未定，按用户要求搁置不修。
- **异环**：国服通过 Moonlight／Sunshine 原生触摸操作时，每次打开手机／ESC 菜单后首次滑动仍会失败，松手再滑一次即可翻页；设置列表按住拖动时滚动距离仍大于手指移动距离。

## 验证范围

- **燕云十六声实机验证（开发构建）**：2027-01-02 在国际服 Lite `r57851-20261231161716`（`G:\wwm_lite\Engine\Binaries\Win64r\wwm.exe`）完成零注入 `ntunisdk.cfg` 及打包 `TouchUILaunch.exe --WWM` 实机验收：确认脱离官启直启、账号登录正常、登录后自动切换完整移动端触控 HUD / 移动菜单 / 移动设置页（`控制设备: 触屏`）、左手虚拟摇杆与右手视角/技能并发原生多点触控正常、点击鼠标与键盘不会切回 PC UI，退出后自动清理临时 `ntunisdk.cfg`。
- **其他游戏**：沿用 [0.8.0 发布说明](RELEASE_0.8.0.md)、[0.7.1 发布说明](RELEASE_0.7.1.md) 与 [0.7.0 发布说明](RELEASE_0.7.0.md) 中的开发版实测边界，本版未改动其他游戏的运行时行为。
- **最终发布包离线验证**：本次两个正式包均完成完整离线构建、自动化测试、独立登录宿主校验与解压复核，具体结果见 [release.json](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.9.0/release.json)。最终 ZIP 包及国服 `yysls.exe` 未另行启动真实游戏复测。可用 [SHA256SUMS.txt](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.9.0/SHA256SUMS.txt) 校验下载文件。

## English summary

0.9.0 adds **Where Winds Meet (`--WWM`)** zero-injection mobile touch UI launch support (accepting Global `wwm.exe` and CN `yysls.exe` directly without the official launcher), along with the bilingual GitHub issue form templates added on `master` after 0.8.0.

`--WWM` requires no DLL injection, no `TouchUILaunch.dll`, and no modification to shipped game files. Before starting the newly created game process, TouchUILaunch validates `NtUniSdkBase.dll` beside the executable (and mirrors any sibling `Engine\Binaries\<arch>` / `LocalData\Patch\BinPatch\Engine\Binaries\<arch>` directory), reads existing UniSDK defaults (such as `"EB":"1"` from `ntunisdk_config`), stages a temporary UTF-8 (no BOM) `ntunisdk.cfg` with `"CLOUD_GAME_CLIENT_PLATFORM":"ad"` and zero-notch `CLOUD_GAME_CLIENT_DEVICE_INFO`, and waits for the game to exit (or console close) to remove or restore `ntunisdk.cfg`. After login, the client activates its built-in `IS_CLOUD_GAME_X_MOBILE` mobile HUD, dynamic joystick, and mobile settings while keeping PC rendering and preventing mouse/keyboard inputs from snapping back to PC UI.

Choose **NTE Login** for independent CN/Global NTE login. With **Standard**, use `--nte-official` or `--nte-launcher` for NTE; all other supported games including Where Winds Meet work with both packages.

In live development testing on Where Winds Meet Global Lite `r57851-20261231161716` (`wwm.exe`), direct launch without the official launcher, account login, automatic switch to the mobile touch HUD and touch settings, native simultaneous multi-touch (virtual joystick + camera/skills), non-reversion on mouse/keyboard input, and temporary `ntunisdk.cfg` cleanup on exit all passed. Pinch-to-zoom was not observed in the tested prologue scene. CN `yysls.exe` builds and the final release ZIP archives were not separately live-tested; final release packages were verified offline.
