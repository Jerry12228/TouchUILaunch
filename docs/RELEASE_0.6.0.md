# TouchUILaunch 0.6.0

本版新增《星布谷地》PC 客户端触控 UI 与独立 UI 指针处理，使用
`--PP --game <PetitPlanet.exe>`。包含开发会话中已验证的 UI 切换和输入改善；
残留视角晃动按用户要求暂时搁置，未标记为修复。

## 主要变化

- 在本次新建的星布谷地进程主线程运行前加载共用 `TouchUILaunch.dll`。
  从自定义 IL2CPP API 表和运行时元数据解析输入接口，调用游戏原有的
  `ApplyControlMode` 链路，保留绑定掩码和 UI 通知，并选择触控 UI 预制体。
- 同时处理两个控制模式重载，避免自动设备探测直接绕过枚举重载切回键鼠。
  在已附着 IL2CPP 的 Unity 窗口线程检查初始化状态、完成真实切换并回读
  TouchScreen 对象／枚举后报告 Ready。
- UI 使用独立指针记录；过滤游戏虚拟触摸设备回流 UI 的事件，保留它向游戏逻辑
  提供的输入以及真实鼠标操作。用户已确认摇杆／视角同时操作和拖动表现改善。
- 增加自定义 API 绑定、TLS 启动时序、字段读写方向、静态方法 ABI、指针隔离与
  回滚测试，以及能定位具体操作和异常 RVA 的载荷日志。
- 修正分发夹具对异步失败事件的等待，避免发布验证中的偶发误报。

不附加到已运行的游戏，不修改安装目录中的游戏文件，也不提供驱动或反作弊绕过。
本版没有继续修改视角 delta 或补帧逻辑。

## 下载与选择

| 发布包 | 内容与适用场景 |
| --- | --- |
| [Standard 标准包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.6.0/TouchUILaunch-v0.6.0-win-x64-standard.zip) | 启动器、共用 DLL、中英文 README、发布说明和许可证。适合星布谷地、明日方舟、终末地等游戏，以及通过 `--nte-official` 或 `--nte-launcher` 启动异环。 |
| [NTE Login 异环独立登录包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.6.0/TouchUILaunch-v0.6.0-win-x64-nte-login.zip) | 标准包全部内容，另附完整的 `nte-login-host/`、自包含运行时及依赖许可证；支持默认的国服／国际服异环独立 SDK 登录，也支持全部标准包场景。 |

请完整解压，保持同一构建的 EXE／DLL 在一起；独立登录包保留整个宿主目录。
两个包都需要已安装的游戏。Standard 缺少异环登录宿主时不会自动切换到官方中转，
必须显式选择 `--nte-official` 或 `--nte-launcher`。发布包不包含游戏或官方启动器文件。

## 星布谷地启动

先通过官方渠道安装／更新完整客户端，再正常退出游戏。在解压目录运行并替换路径：

```powershell
.\TouchUILaunch.exe --PP --game 'C:\Games\PetitPlanet\PetitPlanet.exe' --log
```

同意 Windows 管理员授权后等待触控 UI 就绪。`--log` 只启用诊断，功能默认生效。
日志位于 `logs/launcher-<pid>.log` 和 `logs/pp-<game-pid>.log`。
触摸需由本机设备或串流客户端传递给 Windows；仅模拟鼠标的方式无法提供独立多触点。
星布谷地使用游戏原有的 Input System，没有额外安装 Windows 到 Unity 的触控转换桥。

明日方舟继续使用 `--AK --game <Arknights.exe>`；终末地使用
`--EF --game <Endfield.exe>`，需要已安装且签名有效的 GRYPHLINK `Games.exe`，
位置无法识别时使用 `--ef-launcher <Games.exe>`。
**终末地需保持 TouchUILaunch 运行至游戏退出。** 这三款游戏都不需要异环登录宿主。

## 已知问题与验收范围

- **星布谷地视角仍会晃动**：独立指针与回流过滤后，用户确认双指操作及拖动有所
  改善；最新观察是鼠标与触控拖动的晃动程度相近，原因未定，已按用户要求搁置。
  目前没有确认有效的临时解决方法，也没有证据将其归因于“仍处于键鼠模式”。
- **星布谷地实测边界**：开发会话使用 PC 1.0.0、Moonlight／Sunshine 原生触摸及
  `--log`；UI 切换和输入改善已由用户确认，日志记录了真实状态回读与虚拟触摸
  回流过滤。本机触屏没有单独验收结果，最终发布包未另行启动真实游戏复测。
  Ready 不等于所有页面、手势或设备都已验收。
- **异环仍有两项问题**：国服 Moonlight／Sunshine 原生触摸下，每次打开手机／ESC
  菜单后的首次滑动仍失败，可松开再滑；设置列表按住拖动时滚动距离仍过大。
  实体触屏与国际服串流触摸未单独验收。
- **既有游戏范围不扩大**：明日方舟沿用 PC 37.7.41 开发会话的用户确认结果；
  终末地菜单／剧情偶发点击问题已在 2026-11-29 由用户确认解决。本次没有对这些
  游戏的新客户端或最终发布包另作实机兼容性声明。

反馈问题时请记录客户端版本、触摸来源、操作顺序与失败频率，并保留对应日志。
详细实现与证据见 [PP 文档](https://github.com/Jerry12228/TouchUILaunch/blob/0.6.0/docs/PP_INTERNALS.md)。

## 发布验证

本次重新构建 Windows x64 Release 原生程序和自包含的异环登录宿主，验证锁定依赖、
完整 CTest、CLI、生成文件、产物边界、宿主 SDK／资源与托管中转。
两个发布目录和 ZIP 解压结果分别验证，包含 CRC、逐文件内容、共用 EXE／DLL 摘要、
解压后帮助和宿主离线检查。实际数量和结果记录在附件 `release.json`。

两个包使用同一次构建的原生 EXE／DLL，不包含 PDB、日志、研究材料或游戏文件。
本次未重跑外部 GI／ZZZ／SR 样本，也未为最终发布包启动真实游戏。
开发会话、自动化夹具与发布包离线检查属于不同证据。附件摘要见 `SHA256SUMS.txt`，
完整源码提交见 `release.json`。

## English

This release adds Petit Planet touch UI with `--PP --game <PetitPlanet.exe>`.
It resolves the custom IL2CPP API table and metadata, calls the original game
control-mode path, verifies TouchScreen readback, and keeps UI pointers
independent while preventing the game's virtual touchscreen from feeding back
into UI. Native gameplay input and real mouse operations remain available.

The user confirmed UI switching and improved simultaneous joystick/camera
operation in a PC 1.0.0 development session using Moonlight/Sunshine native
touch. Residual camera wobble now appears similar with mouse and touch; its
cause is unresolved and investigation was deferred at the user's request.
Local touchscreen hardware and the final release archives have not received
separate live-game acceptance. `--log` enables diagnostics only.

Choose Standard for Petit Planet, other games, or official-launcher NTE.
Choose NTE Login for independent CN/Global NTE login and retain its complete
self-contained host. Both editions contain identical native EXE/DLL files.
Endfield still requires the installed GRYPHLINK launcher and the controller
must remain open until game exit. Existing NTE first-phone-swipe and excessive
settings-scroll issues remain. Endfield's prior intermittent menu/story tap
issue remains resolved per the user's 2026-11-29 confirmation.

See `release.json` for build, fixture, package and skipped validation details,
and `SHA256SUMS.txt` for attachment hashes. No game files or diagnostic logs
are included in either archive.
