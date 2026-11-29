# TouchUILaunch 0.5.0

> **后续验收更新（2026-11-29）：终末地菜单／剧情偶发点击问题已解决，用户已确认。**
> 此为发布后的验收状态更新，已发布附件和构建时的验证记录保持原样。

本版新增《明日方舟》PC 客户端触控 UI 与 Windows 多指输入支持。
《明日方舟》使用 `--AK`，《明日方舟：终末地》继续使用 `--EF`，两者独立选择。

## 主要变化

- 新增 `--AK --game <Arknights.exe>`，在本次新建的游戏进程主线程运行前加载共用
  `TouchUILaunch.dll`，启用游戏移动 UI 并接入 Windows 原生触摸。
- 通过运行时 IL2CPP 元数据定位 UI 判定与 Unity 输入接口，无须随包分发恢复的
  元数据或 IDA 数据库；运行时代码不使用固定游戏 RVA。保留已识别的网络、资源与
  性能路径的 PC 判定，避免将所有调用一律改为移动模式。
- 支持最多十个触点、帧内一致的触点快照、快速点击及失焦取消，去重并行送达的
  `WM_TOUCH`／`WM_POINTER`，过滤由触摸提升的重复鼠标消息并保留普通鼠标操作。
- UI 与触摸接口完成安装后，在已附加的 Unity 窗口线程验证移动模式，再报告 Ready。
  初始化失败时清理本次创建的子进程，不附加或接管已经运行的游戏。
- 补齐明日方舟实现、验收和故障排查文档，并统一 README 中的第三方项目致谢。
  本版未修改终末地游戏模块，继续保留其独立的启动与指针策略。

## 下载与选择

| 发布包 | 内容与适用场景 |
| --- | --- |
| [Standard 标准包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.5.0/TouchUILaunch-v0.5.0-win-x64-standard.zip) | EXE、共用 DLL、中英文 README、发布说明和许可证。适合明日方舟、终末地等游戏，以及通过 `--nte-official` 或 `--nte-launcher` 使用官方启动器启动异环。 |
| [NTE Login 异环独立登录包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.5.0/TouchUILaunch-v0.5.0-win-x64-nte-login.zip) | 标准包全部内容，另附完整的 `nte-login-host/`、自包含运行时及依赖许可证；支持默认的国服／国际服异环独立 SDK 登录，也支持明日方舟和其他标准包场景。 |

请完整解压，保持同一构建的 EXE／DLL 在一起；使用独立登录包时保留整个
`nte-login-host/`。两个包均需已安装的游戏。标准包没有异环独立登录宿主，启动异环
时必须选择官方中转方式，不会自动切换。发布包不包含官方游戏或启动器文件。

## 明日方舟启动

先通过官方渠道安装／更新游戏，再正常退出游戏。在解压目录运行，替换示例路径：

```powershell
.\TouchUILaunch.exe --AK --game 'C:\Games\Arknights\Arknights.exe' --log
```

同意 Windows 管理员授权后等待移动 UI 与 Windows 多指输入就绪。
`--log` 仅启用诊断，UI／输入功能默认生效。新 DLL 只在下次正常启动时加载。
多指输入需要触摸屏或串流客户端向 Windows 传递原生触摸；仅传鼠标的串流模式无法
提供独立多触点。遇到客户端分析工具检测提示时，保存并关闭分析工具后重试。

终末地仍使用 `--EF --game <Endfield.exe>`，需要已安装且签名有效的官方 GRYPHLINK
`Games.exe`；位置无法自动识别时携带 `--ef-launcher <Games.exe>`。
**终末地需保持 TouchUILaunch 运行至游戏退出。** 两款游戏均不需要异环登录宿主。

## 已知问题与验收范围

- **明日方舟实测范围**：用户已确认 PC 37.7.41 开发会话的触控 UI／输入测试通过。
  日志确认移动模式 Ready 和 Windows 触摸消息送达；设备、串流模式及逐项手势结果
  未记录，不能据此保证其他版本、所有设备或每种多指手势均已验收。最终发布包未
  另行启动真实游戏，详细证据见 [AK 实现文档](https://github.com/Jerry12228/TouchUILaunch/blob/0.5.0/docs/AK_INTERNALS.md#live-acceptance--2026-11-29)。
- **终末地菜单／剧情偶发点击已解决（2026-11-29 用户确认）**：此前仅显示悬浮
  反馈的偶发点击问题现已标记为解决。实体／串流触摸、多指、键鼠混用及广泛
  场景的逐项覆盖仍保留原有验收范围。
- **异环保留两项问题**：国服 Moonlight + Sunshine 原生触摸下，每次打开手机／ESC
  菜单后的首次滑动仍失败，松开再滑可翻页；设置列表按住拖动时滚动距离仍过大。
  实体触摸屏与国际服串流触摸未单独验收。

问题反馈请保留 `logs/launcher-<pid>.log` 及对应游戏载荷日志，记录客户端版本、
触摸设备／串流软件、页面控件、操作顺序与失败频率。

## 发布验证

原生 Windows x64 Release 构建、完整 CTest／CLI、生成文件与内存边界检查，
异环登录宿主的锁定依赖恢复、离线 SDK／资源与托管中转检查，以及两个 ZIP 的
CRC、逐文件内容、解压和启动帮助／宿主检查，均在附件 `release.json` 中记录
本次实际结果与数量。两个包使用同一组原生 EXE／DLL，不含 PDB、运行日志或游戏文件。

本版未重跑外部 GI／ZZZ／SR 样本，也未新建真实游戏会话。自动化夹具与解压后检查
不代表所有客户端及触摸设备的实机兼容性。附件摘要见 `SHA256SUMS.txt`，
完整源码提交见 `release.json`。

## English

This release adds Arknights PC mobile UI and native Windows multitouch with
`--AK --game <Arknights.exe>`. Arknights and Arknights: Endfield remain separate:
Endfield uses `--EF --game <Endfield.exe>`. Both editions include the same shared
`TouchUILaunch.dll`; neither game needs the optional NTE login host.

AK resolves IL2CPP contracts at runtime without fixed game RVAs or distributed
metadata dumps. It preserves identified native PC callers and bridges up to ten
Windows touch contacts with stable frame snapshots, source deduplication, quick
taps and focus-loss cancellation. `--log` only enables diagnostics. Native touch
delivery is required; mouse-only streaming cannot supply independent contacts.

The user confirmed AK UI/input testing passed in a PC 37.7.41 development
session. Runtime logs separately confirm readiness and touch delivery. Device,
streaming mode and individual gesture results were not recorded. No new live
game session was started for the final packages.

Endfield still requires the installed, signed GRYPHLINK launcher, optionally
selected with `--ef-launcher <Games.exe>`. **Keep TouchUILaunch running until
Endfield exits.** Its intermittent menu/story tap issue is **resolved per user
confirmation on 2026-11-29**. This is a post-release acceptance update; published
assets and build-time verification records are unchanged. Existing NTE CN
Moonlight/Sunshine issues remain: the first phone/ESC
swipe needs release/retry, and settings dragging scrolls too far.

Choose Standard for AK, Endfield, other games or official-launcher NTE; choose
NTE Login for independent CN/Global NTE login and retain its complete host.
Both require installed games. See `release.json` for actual automated/package
verification and skipped coverage, and `SHA256SUMS.txt` for attachment hashes.
