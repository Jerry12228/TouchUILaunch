# TouchUILaunch 0.7.1

本版修复了星布谷地（`--PP`）国服运行数分钟后被踢出的兼容性问题（[#9](https://github.com/Jerry12228/TouchUILaunch/issues/9)）。以下变化以正式版 0.7.0 为基准。

## 星布谷地

- 修复 [#9](https://github.com/Jerry12228/TouchUILaunch/issues/9)：不再对 `GameAssembly.dll` 安装任何 MinHook 内联钩子，改在已附加的 Unity 窗口线程通过纯 IL2CPP 反射完成全部触控初始化与维护：
  - 通过 `CsInputManagerUtil.ChangeControlModeByGM(TouchScreen)` 与 `UnityEngine.OldInput.set_multiTouchEnabled(true)` 切换触屏模式并开启多点触控，回读校验 `get_curCtrlModeType`、`get_UIControlModeType` 与 `get_multiTouchEnabled`。
  - 通过 `UnityEngine.EventSystems.EventSystem.get_current()` → `get_currentInputModule()` 定位当前 `InputSystemUIInputModule`，调用公开的 `get_pointerBehavior()` / `set_pointerBehavior(AllPointersAsIs)` 启用独立多指 UI 指针，避免原先为获取实例而挂钩 `Process` / `GetPointerStateIndexFor`。
  - 就绪后由 500 ms 窗口线程巡检维持状态，跨场景重建 `EventSystem` / `InputSystemUIInputModule` 或发生模式漂移时自动重新套用，状态一致时零写入，不跨回调保留托管对象指针。
- 携带 `--log` 时仅输出纯反射状态与读回日志，不再安装内联诊断钩子。
- 新增不链接 `MinHook` 的 `PetitPlanetHookless` 离线单元测试（63 项检查）。

## 选包和启动

| Windows x64 下载 | 适用场景 |
| --- | --- |
| [Standard 标准包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.7.1/TouchUILaunch-v0.7.1-win-x64-standard.zip) | 星布谷地及其他支持游戏，或用官方启动器登录异环。使用异环官方模式时请指定 `--nte-official` 或 `--nte-launcher`，标准包不会自动切换到官方启动器。 |
| [NTE Login 独立登录包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.7.1/TouchUILaunch-v0.7.1-win-x64-nte-login.zip) | 标准包全部功能，另含完整的异环独立登录宿主、运行时和依赖。请保留整个 `nte-login-host/` 目录。 |

两个包使用相同的原生 EXE 和 DLL。请先用官方渠道安装并更新游戏，异环独立登录仍需要本机对应地区的 SDK 和配置。
完整解压后阅读 `DISCLAIMER.md`，退出目标游戏和异环官方启动器，按需选择一条命令并替换为实际路径。

```powershell
.\TouchUILaunch.exe --PP --game "D:\PetitPlanet\PetitPlanet.exe" --log
.\TouchUILaunch.exe --NTE --nte-official --game "D:\NTE\hd\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"
.\TouchUILaunch.exe --NTE --nte-region CN --game "D:\NTE\hd\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"
.\TouchUILaunch.exe --NTE --nte-region Global --game "D:\NTEGlobal\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"
.\TouchUILaunch.exe --AP --game "D:\AzurPromilia\AzurPromilia.exe"
.\TouchUILaunch.exe --EF --game "D:\Endfield\Endfield.exe" --ef-launcher "D:\Hypergryph Launcher\Games.exe"
.\TouchUILaunch.exe --AK --game "D:\Arknights\Arknights.exe"
```

使用终末地（`--EF`）时请保持 TouchUILaunch 运行直到游戏退出。异环官方模式下，等 TouchUILaunch 提示等待启动时在官方启动器里点击开始；此模式不能与 `--nte-region` 同用。排查问题时可追加 `--log`。

## 已知问题

- **星布谷地** PC 1.0.0 串流下使用鼠标或触摸拖动仍可能出现相近程度的视角晃动，原因未定，按用户要求搁置不修。本机触屏及最终发布包未另行实机复测；更长期的在线稳定性仍待持续使用观察。
- **异环** 国服通过 Moonlight／Sunshine 原生触摸操作时，每次打开手机／ESC 菜单后首次滑动仍会失败。松手再滑一次即可翻页。设置列表按住拖动时，滚动距离仍大于手指移动距离。

## 验证范围

- **星布谷地实机验证（开发构建）**：2026-12-31 在国服 1.0.0（`PID 196852`）实测通过纯反射切入触屏与多点，并通过 `EventSystem.current` 将 `pointerBehavior` 从 `0` 改为 `2`；用户确认双指摇杆与视角并发可用，进程持续在线并响应超过 1 小时（核对至 `01:02:11`），未再出现以往 4–8 分钟的 `7006` 踢出。
- **其他游戏**：沿用 [0.7.0 发布说明](RELEASE_0.7.0.md) 中的开发版实测边界，本版未改动异环、终末地、明日方舟、蓝色星原、绝区零、原神、星穹铁道或鸣潮的运行时行为。
- **最终发布包离线验证**：本次两个正式包均完成完整离线构建、自动化测试、独立登录宿主校验与解压复核，具体结果见 [release.json](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.7.1/release.json)。最终 ZIP 未另行启动游戏或串流复测。可用 [SHA256SUMS.txt](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.7.1/SHA256SUMS.txt) 校验下载文件。

## English summary

0.7.1 fixes Petit Planet (`--PP`) CN server disconnects ([#9](https://github.com/Jerry12228/TouchUILaunch/issues/9)) by removing all inline MinHook detours from `GameAssembly.dll` and switching to pure IL2CPP reflection on the attached Unity window thread. Touch control mode (`CsInputManagerUtil.ChangeControlModeByGM`), `OldInput.multiTouchEnabled`, and `InputSystemUIInputModule.pointerBehavior` (`AllPointersAsIs`, located via `EventSystem.get_current()` -> `get_currentInputModule()`) are applied and verified without modifying game code bytes, including `--log` sessions.

Choose **NTE Login** for independent CN/Global NTE login. With **Standard**, use `--nte-official` or `--nte-launcher` for NTE; all other supported games including Petit Planet work with both packages.

In a 2026-12-31 CN 1.0.0 live development test, two-finger joystick and camera control worked and the session stayed connected past one hour (`01:02:11`) without the earlier 4–8 minute disconnects. Residual camera wobble in Petit Planet (seen with both mouse and touch) remains deferred, and NTE's first phone-menu swipe and settings-list scroll issues remain unchanged. Final release archives were verified offline.
