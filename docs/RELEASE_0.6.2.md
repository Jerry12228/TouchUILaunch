# TouchUILaunch 0.6.2

原神 GI 7.3 适配现作为正式版发布。**用户已于 2026-12-16 确认实机测试支持。**
本版沿用 `0.6.2-pre.1` 的运行实现，更新验收记录和正式版说明；原预发布保留。

## 原神支持

- 适配 7.3 的 UI、输入切换及两个设置页触屏文案入口，共 12 处修改位置。
- 保留 7.1、7.2 的 11 处发现方案；通过指令形态及字段、调用关系定位，不使用版本哈希或固定 RVA 回退。
- 保留状态相同则退出的行为、通知参数、比较标志和原始刷新链路。
- 保留现有 360 DPI 基线、0.2.0 基准摇杆尺寸和原始手势 delta/pinch 参数。

用户确认适用于其实际测试环境；本次未提供地区、设备、触摸／串流来源或逐项手势记录。
验收详情见 [GI 说明](https://github.com/Jerry12228/TouchUILaunch/blob/0.6.2/docs/GI_TOUCH.md#73-revised-instruction-shape)。

## 下载与启动

| 发布包 | 适用场景 |
| --- | --- |
| [Standard 标准包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.6.2/TouchUILaunch-v0.6.2-win-x64-standard.zip) | 原神、其他游戏，以及使用 `--nte-official` 或 `--nte-launcher` 官方启动器方式的异环。 |
| [NTE Login 独立登录包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.6.2/TouchUILaunch-v0.6.2-win-x64-nte-login.zip) | 标准包全部功能，另含完整自包含的异环国服／国际服独立 SDK 登录宿主、运行时和依赖许可证。 |

两个包的原生 EXE／DLL 来自同一次构建并逐字节一致。完整解压并保持同目录；
NTE Login 包须保留整个 `nte-login-host/`。两包均需要完整游戏安装；独立登录仍使用
安装目录的区域 SDK／配置，不负责更新客户端。Standard 缺少宿主时不会自动切换官方中转方式。

在解压目录运行并替换为实际游戏路径：

```powershell
.\TouchUILaunch.exe --GI --game 'C:\Games\Genshin Impact\GenshinImpact.exe'
```

可选 `--log` 启用诊断，功能不依赖该参数。

## 其他游戏与保留问题

- **星布谷地视角晃动保留**：既有 PC 1.0.0、Moonlight／Sunshine 原生触摸开发会话确认 UI 和输入改善；
  鼠标／触控拖动的相近晃动尚无已确认有效的解决方法。
- **异环两项问题保留**：国服 Moonlight／Sunshine 原生触摸下，手机／ESC 菜单首次滑动可能失败，
  可松开再滑；设置列表拖动滚动距离仍过大。国际服串流和实体触屏未单独验收。
- 终末地继续使用 `--EF --game <Endfield.exe>`，可选 `--ef-launcher <Games.exe>` 指定已安装、
  签名有效的官方 GRYPHLINK 父进程；**请保持 TouchUILaunch 运行至游戏退出**。两个包均支持，
  无须 NTE 登录宿主。本版不扩大原有 1.5 静态／开发会话证据至 1.7。
- 明日方舟使用 `--AK --game <Arknights.exe>`，星布谷地使用 `--PP --game <PetitPlanet.exe>`。
  其他游戏的既有开发验收范围保持原记录。

## 验证记录

GI 7.1、7.2、7.3 样本分别通过 11、11、12 处独立地址对照，文件与模拟加载映像方案一致。
此前用户启动日志还确认了 7.3 实际加载映像校验、修改安装及主线程恢复，本次新增用户实机支持确认。

最终发布按规范完成构建、默认 CTest、CLI、生成文件、内存边界、两个 ZIP 的内容／解压检查，
以及 NTE Login 的离线 SDK、资源和托管中转检查。最终正式包没有由助手另行启动真实游戏；
外部 ZZZ／SR 游戏样本本次未重跑。实际结果、完整源码提交和附件身份见 `release.json`，摘要见 `SHA256SUMS.txt`。

## English

Genshin Impact 7.3 support is now stable. The user confirmed successful live testing
on 2026-12-16. Runtime implementation is unchanged from 0.6.2-pre.1; the existing
7.1/7.2 discovery paths, DPI baseline, joystick size and gesture parameters remain.
Client region, device, touch/streaming source and per-gesture results were not specified.

Choose Standard for GI, other games or official-launcher NTE; choose NTE Login
for independent CN/Global NTE login and retain the complete self-contained host.
Both editions share identical native binaries. Existing PP camera wobble and
NTE first-swipe/settings-scroll issues remain. Final archives receive offline
verification; see `release.json` and `SHA256SUMS.txt` for the source, results and hashes.
