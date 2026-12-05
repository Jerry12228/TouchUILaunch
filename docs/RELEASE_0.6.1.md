# TouchUILaunch 0.6.1

本版修复《明日方舟：终末地》触控 UI 下游戏原有的「设置 → 操控 → 按钮布局自定义」
入口不可用的问题。随 `--EF` 触控 UI 自动启用，无需新增参数。开发会话测试已于
2026-12-05 由用户确认通过。

## 修复内容

- 开放游戏原有的布局编辑路径，位置、大小、透明度、保存与载入由游戏组件处理。
- 通过运行时 IL2CPP 元数据解析设置检查，仅在真实触控状态、游戏窗口线程、
  对应设置条目的规则求值期间调整用户平台查询；保留其余规则与自定义验证。
- 布局入口修复独立于现有 Touch UI 就绪流程；缺失接口或发生钩子冲突时记录诊断，
  原有触控 UI 与独立指针处理继续运行。
- 增加真实钩子的规则、线程、嵌套调用、异常及安装冲突回归测试。

本次静态分析使用 1.5 GameAssembly。用户未指定实测客户端版本、触摸来源或逐项
操作记录；1.7 未完成独立静态分析，最终发布包未另行启动真实游戏复测。
实现与证据边界见 [EF 文档](https://github.com/Jerry12228/TouchUILaunch/blob/0.6.1/docs/EF_INTERNALS.md#hud-button-layout-customization)。

## 下载与选择

| 发布包 | 内容与适用场景 |
| --- | --- |
| [Standard 标准包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.6.1/TouchUILaunch-v0.6.1-win-x64-standard.zip) | 启动器、共用 DLL、中英文 README、发布说明与许可证。适合终末地、其他游戏，以及通过 `--nte-official` 或 `--nte-launcher` 启动异环。 |
| [NTE Login 异环独立登录包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.6.1/TouchUILaunch-v0.6.1-win-x64-nte-login.zip) | 标准包全部内容，另附完整自包含的 `nte-login-host/`、运行时和依赖许可证；支持默认的异环国服／国际服独立 SDK 登录，也支持标准包全部场景。 |

两个包的原生 EXE／DLL 来自同一次构建。请完整解压并保持它们在同一目录；独立
登录包须保留完整宿主目录。两个包均需要已安装的游戏；独立登录仍使用安装目录
内的区域 SDK／配置。Standard 缺少宿主时不会自动切换到官方中转方式。

## 终末地启动

正常退出游戏后，在解压目录运行并替换路径：

```powershell
.\TouchUILaunch.exe --EF --game 'C:\Games\Endfield\Endfield.exe'
```

终末地需要已安装且签名有效的官方 GRYPHLINK `Games.exe`，默认自动查找；自定义
位置可使用 `--ef-launcher <Games.exe>`。**请保持 TouchUILaunch 运行至游戏退出。**
终末地无须异环登录宿主。进入游戏后，在「设置 → 操控」打开「按钮布局自定义」。

`--log` 只启用诊断，功能默认生效。启用日志后，可在 `logs/ef-<game-pid>.log`
查看 `HUD button layout: scoped setting rules ready` 与命中条目后的
`scoped UserPlatform=Android`。日志标记本身不等同于界面操作验收。

明日方舟继续使用 `--AK --game <Arknights.exe>`；星布谷地继续使用
`--PP --game <PetitPlanet.exe>`，均与终末地分开。

## 已知问题与验收范围

- **星布谷地视角仍会晃动**：既有 PC 1.0.0、Moonlight／Sunshine 原生触摸开发
  会话确认 UI 切换和输入改善；鼠标与触控拖动仍有相近程度的晃动，原因未定，
  已按用户要求搁置，没有确认有效的临时解决方法。
- **异环仍有两项问题**：国服 Moonlight／Sunshine 原生触摸下，每次打开手机／ESC
  菜单后的首次滑动仍失败，可松开再滑；设置列表按住拖动时滚动距离仍过大。
  国际服串流触摸与实体触屏未单独验收。
- **既有实测范围沿用**：明日方舟沿用 PC 37.7.41 开发会话确认结果；终末地
  菜单／剧情偶发点击问题沿用 2026-11-29 的用户解决确认。本次记录终末地
  按钮布局修复的开发会话通过结果，不扩大到所有客户端、设备和手势。
- 最终发布归档的检查为构建、自动测试及解压后离线验收，没有另行启动真实游戏。

## 发布验证

本次将发布版本号更正为兼容性修复版本 0.6.1，运行源码和构建配置没有变化。
沿用此前从干净源码完成构建并验证的 Windows x64 Release 原生程序与完整自包含
异环登录宿主，保留依赖锁定和审计结果。两个发布目录重新测试，ZIP 重新生成并
核对 CRC、成员路径、逐文件内容和解压结果；解压后再次运行帮助与宿主离线检查。
构建来源、源码一致性及本次实际验证结果见 `release.json`。

原生布局规则测试在开发阶段通过 113 项检查；完整默认 CTest 为 20 项。外部
GI／ZZZ／SR 游戏样本本次未重跑。两个包均排除日志、PDB、测试夹具、游戏文件
及私有研究材料。附件摘要见 `SHA256SUMS.txt`，完整源码提交见 `release.json`。

## English

This patch fixes the unavailable built-in Button Layout Customization entry
under Settings → Controls in Endfield's Touch UI. It is enabled automatically with `--EF`; no new
option is required. The game owns layout editing and persistence. Only the
target item's UserPlatform rule query is adjusted while Touch input is active
on the attached game window thread; other rules and custom validation remain
in effect.

The user confirmed development-session testing passed on 2026-12-05. Static
analysis used 1.5; the exact tested client/input source was not specified, and
1.7 has not received separate analysis. The final release archives were not
separately tested in a live game.

Choose Standard for Endfield, other games, or official-launcher NTE. Choose
NTE Login for independent CN/Global NTE login and retain its entire host.
This version correction changes release documentation only and reuses the
verified binaries; both editions share identical native EXE/DLL files. Endfield requires the
installed GRYPHLINK launcher and TouchUILaunch must stay open until game exit.
Existing Petit Planet camera wobble and NTE first-swipe/settings-scroll issues
remain. See `release.json` for validation and `SHA256SUMS.txt` for hashes.
