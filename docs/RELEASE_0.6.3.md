# TouchUILaunch 0.6.3

**原神国服 7.3 兼容性修复正式版。用户已于 2026-12-16 确认国服 7.3 实机测试通过。**
本版修复 0.6.2 对所提供 `YuanShen.exe` 的发现失败，对应 [#5](https://github.com/Jerry12228/TouchUILaunch/issues/5)。
运行实现沿用 0.6.3-pre.1，更新验收记录及正式版说明；原预发布和旧版附件保留。

## 国服 7.3 修复

- 增加提前保存 UI 模式参数的刷新函数形态，保留通知参数、原始比较标志、相等即退出和刷新调用。
- 识别协调函数中偏移 3 字节的输入切换调用，同时验证参数设置及实际调用目标。
- 第二个设置文案沿实际条件分支验证回退块、相邻字符串槽和返回目标。
- 国服共 12 处修改位置；保留原 7.1、7.2、7.3 `GenshinImpact.exe` 的发现方案。
- 按指令形态、字段及调用关系定位，不新增地区开关、版本哈希或固定 RVA 回退。
  360 DPI 基线、0.2.0 基准摇杆尺寸及原始手势参数保持原实现。

## 下载与启动

| 发布包 | 适用场景 |
| --- | --- |
| [Standard 标准包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.6.3/TouchUILaunch-v0.6.3-win-x64-standard.zip) | 原神、其他游戏，以及使用 `--nte-official` 或 `--nte-launcher` 官方启动器方式的异环。 |
| [NTE Login 独立登录包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.6.3/TouchUILaunch-v0.6.3-win-x64-nte-login.zip) | 标准包全部功能，另含完整自包含的异环国服／国际服独立 SDK 登录宿主、运行时和依赖许可证。 |

两包的原生 EXE／DLL 来自同一次构建并逐字节一致。完整解压并保持同目录；
NTE Login 须保留整个 `nte-login-host/`。两包均需要完整游戏安装；独立登录仍使用
安装目录的区域 SDK／配置，不负责更新游戏。Standard 缺少宿主时不会自动切换官方中转方式。

先正常退出原神，在解压目录运行，替换为完整国服安装路径：

```powershell
.\TouchUILaunch.exe --GI --game 'C:\Games\原神\YuanShen.exe' --log
```

可选 `--log` 启用诊断，功能不依赖该参数。其他客户端仍可指定 `GenshinImpact.exe`。

## 验证范围

用户确认国服 7.3 实机测试通过；未提供设备、触摸／串流来源或逐项手势结果，确认适用于其实际测试环境。
运行代码与已测试的 0.6.3-pre.1 一致，最终正式包未由助手另行启动真实游戏。

GI 7.1／7.2／7.3／国服 7.3 样本分别通过 11／11／12／12 处独立地址对照，文件与模拟加载映像一致。
正式发布包完成构建、默认 CTest、CLI、生成文件、内存边界、NTE SDK／资源／托管中转及 ZIP 内容／解压核对。
外部 ZZZ／SR 样本本次未重跑；未提供的设备和逐项手势结果不补写为已通过。
实际结果、完整源码提交及产物摘要见 `release.json`、`SHA256SUMS.txt`。

## 其他游戏与保留问题

- **星布谷地视角晃动保留**：既有 PC 1.0.0、Moonlight／Sunshine 原生触摸开发会话确认 UI 和输入改善；鼠标／触控拖动的相近晃动尚无已确认有效的解决方法。
- **异环两项问题保留**：国服 Moonlight／Sunshine 原生触摸下，手机／ESC 菜单首次滑动可能失败，可松开再滑；设置列表拖动滚动距离仍过大。国际服串流和实体触屏未单独验收。
- 终末地继续使用 `--EF --game <Endfield.exe>`，可选 `--ef-launcher <Games.exe>` 指定已安装、签名有效的官方 GRYPHLINK 父进程；请保持 TouchUILaunch 运行至游戏退出。两包均支持，无须 NTE 登录宿主；本版不扩大原有 1.5 证据至 1.7。
- 明日方舟使用 `--AK --game <Arknights.exe>`，星布谷地使用 `--PP --game <PetitPlanet.exe>`。其他游戏的既有开发验收范围保持原记录。

## English

Genshin Impact CN 7.3 support is now stable. The user confirmed successful
live testing on 2026-12-16. This release addresses the discovery failure in
issue #5 and retains the runtime implementation from 0.6.3-pre.1: the captured
UI mode setter, shifted coordinator call and relocated caption fallback.
Existing discovery paths, DPI, joystick size and gesture parameters remain.

Device, touch/streaming source and per-gesture results were not specified.
The final stable archives receive offline checks without a separate agent-run
game session. Choose Standard for GI; NTE Login adds the complete independent
SDK host. Existing PP and NTE issues remain. See release.json and SHA256SUMS.txt
for the source, validation scope and artifact hashes.
