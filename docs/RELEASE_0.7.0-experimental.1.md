# TouchUILaunch 0.7 实验版

版本与标签：`0.7.0-experimental.1`。本版标记为预发布，不替代稳定版 Latest。

**崩坏：因缘精灵支持属于未经实机验证的实验功能。开发者没有测试服资格，无法进行实机测试。**
仅完成离线夹具、样本代码匹配及发布包检查；触控 UI 是否实际显示、能否登录或进入世界、移动／视角／战斗操作、实体触屏与串流多指输入均未验证，不能保证可以工作。

## 本版变化

- 新增 `--NA --game <NexusAnima.exe>`，尝试通过游戏原有 UI setter 请求候选移动布局键 `1`。
- 仅在游戏窗口线程、UI 对象就绪且状态合法时修改布局选择，覆盖平台重算和后续状态漂移；输入控制模式与原生触摸通路保持原实现。
- 模块匹配限定于用户标注为 **0.75.0 CN** 的所提供样本。客户端实际运行版本未独立核验；其他版本或代码特征不同会被拒绝，不承诺跨版本兼容。
- `READY` 仅表示原 setter 正常返回且布局键读回为 `1`，不代表移动 HUD、摇杆或按钮已经出现，也不代表触摸操作可用。
- 本版基于 `master` 整理，仅加入 NA。**不包含白银之城的实验代码、启动参数或开发提交**；旧开发分支不作为本次发布来源。

## 下载与启动

| 发布包 | 选择方式 |
| --- | --- |
| Standard 标准包 | NA、原神等其他游戏，以及使用 `--nte-official` / `--nte-launcher` 官方中转的异环。 |
| NTE Login 独立登录包 | 标准包全部场景，另含完整自包含的异环国服／国际服独立 SDK 登录宿主、运行时和依赖许可证。 |

NA 使用任一包即可，不需要 NTE 登录宿主。两包的原生 EXE 和共享 DLL 来自同一次构建并逐字节一致。
完整解压并保持 EXE／DLL 同目录，先退出游戏，再替换为实际安装路径运行：

```powershell
.\TouchUILaunch.exe --NA --game 'C:\Games\NexusAnima\NexusAnima.exe' --log
```

`--log` 仅用于诊断，功能不依赖该参数。日志位于工具目录的 `logs/launcher-*.log` 与 `logs/na-<pid>.log`。
不支持附加到已有游戏进程；该实验没有暂停快捷键，对照时退出后不经工具正常启动。
两包均需要完整游戏安装；NTE 独立登录仍依赖已安装区域 SDK／配置，不负责更新游戏。Standard 缺少宿主时不会自动改用官方启动器。

## 验证与限制

本次发布从排除白银之城后的最终源码重新构建，检查默认 CTest、CLI、生成文件、内存边界、NTE SDK／资源／托管中转以及两个 ZIP 的内容、CRC、解压结果、许可和摘要。
实际数量、完整源码提交及附件 SHA-256 以随附 `release.json` 和 `SHA256SUMS.txt` 为准。

NA 的实机测试、真实账号登录、进入世界、布局资源完整性、鼠标／触屏／串流手势均为 **not run**，原因是开发者没有测试服资格。不得将离线测试通过或 `READY` 作为实机成功证据。
NA 样本匹配也不能确定枚举语义、热更新分派效果或移动资源是否齐全。

其他游戏运行实现沿用 master 基线，不扩大既有开发验收范围；最终发布包未另行启动真实游戏。保留以下既有问题：

- 星布谷地：鼠标和触控拖动仍可能出现相近的视角晃动，原因未定。
- 异环：既有国服 Moonlight／Sunshine 原生触摸记录中，手机／ESC 菜单首次滑动可能失败，可松开再滑；设置列表滚动距离仍偏大。国际服串流与实体触屏没有单独验收。
- 终末地：使用 `--EF --game <Endfield.exe>`，可选 `--ef-launcher <Games.exe>` 指定已安装、签名有效的官方 GRYPHLINK 父进程；保持工具运行至游戏退出。本版不扩大原有客户端版本证据。

## English summary

This is the **0.7 experimental prerelease**, tagged `0.7.0-experimental.1`.
Nexus Anima (`--NA`) attempts to select candidate mobile UI key 1 through the
original setter on the game window thread. The developer **does not have
closed-beta access and cannot perform live-game testing**. Only offline
fixtures, read-only sample matching and package verification are available.
Visible touch UI, login, world entry, gameplay input and multitouch remain
unverified. READY confirms setter return and state readback only.

The supplied sample is user-labeled 0.75.0 CN; other builds are not supported
by this narrow profile. This release is based on master plus NA and excludes
the unrelated Silver Palace development code and history. It is not Latest.
Choose Standard for NA; NTE Login adds the complete independent login host.
Existing PP/NTE issues remain. See release.json and SHA256SUMS.txt for the
source commit, actual verification results and artifact hashes.
