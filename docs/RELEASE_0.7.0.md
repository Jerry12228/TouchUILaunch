# TouchUILaunch 0.7.0

本版修复了异环的启动和妮夏都市技能触控问题，新增蓝色星原支持，并改进了终末地和明日方舟国服兼容性。以下变化以正式版 0.6.3 为基准。

## 异环

- 修复 [#8](https://github.com/Jerry12228/TouchUILaunch/issues/8) 报告的启动失败。遇到无法识别的手机翻页控件时，保留游戏原有翻页行为，继续初始化触控 UI。国服 1.6.6 可在重试后翻页。
- 妮夏的摆荡按钮在瞄准图标下方独立显示，隐藏血条旁的 L Shift 提示，移除摆荡专用键盘处理。支持的客户端默认启用，无需额外参数。无法识别按钮时保留原有角色界面。
- 修复国服 HD 安装误报缺少 SDK 的问题。用 `--game` 指向要启动的 HD 或 UHD 客户端，独立登录会读取该版本的资源信息。更新国服和国际服 SDK 支持，修复国服官方启动器经过更新器后无法进入游戏的问题。

## 其他游戏

- **蓝色星原** 新增 `--AP`。启动时自动切换到移动界面，修正图集对齐及编队、签到场景显示。
- **明日方舟：终末地** 支持国服鹰角启动器和国际服 GRYPHLINK。找不到启动器或两者共存时，可用 `--ef-launcher` 指定对应的 `Games.exe`。**请保持 TouchUILaunch 运行，直到游戏退出。**
- **明日方舟** 改善国服客户端兼容性。通过 PC 模式识别后，缺少可选的相机陀螺仪方法时仍可初始化触控。
- **原神** 更新触控界面的识别逻辑，启动参数不变。
- Nexus Anima 仍为 [0.7.0-experimental.1](https://github.com/Jerry12228/TouchUILaunch/releases/tag/0.7.0-experimental.1) 的独立实验，本正式版不包含该功能。

## 选包和启动

| Windows x64 下载 | 适用场景 |
| --- | --- |
| [Standard 标准包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.7.0/TouchUILaunch-v0.7.0-win-x64-standard.zip) | 其他游戏，或用官方启动器登录异环。请指定 `--nte-official` 或 `--nte-launcher`，标准包不会自动切换到官方启动器。 |
| [NTE Login 独立登录包](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.7.0/TouchUILaunch-v0.7.0-win-x64-nte-login.zip) | 标准包全部功能，另含完整的异环独立登录宿主、运行时和依赖。请保留整个 `nte-login-host/` 目录。 |

两个包使用相同的原生 EXE 和 DLL。请先用官方渠道安装并更新游戏，独立登录仍需要本机对应地区的 SDK 和配置。
完整解压后阅读 `DISCLAIMER.md`，退出目标游戏和异环官方启动器，按需选择一条命令并替换为实际路径。

```powershell
.\TouchUILaunch.exe --NTE --nte-official --game "D:\NTE\hd\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"
.\TouchUILaunch.exe --NTE --nte-region CN --game "D:\NTE\hd\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"
.\TouchUILaunch.exe --NTE --nte-region Global --game "D:\NTEGlobal\Client\WindowsNoEditor\HT\Binaries\Win64\HTGame.exe"
.\TouchUILaunch.exe --AP --game "D:\AzurPromilia\AzurPromilia.exe"
.\TouchUILaunch.exe --EF --game "D:\Endfield\Endfield.exe" --ef-launcher "D:\Hypergryph Launcher\Games.exe"
.\TouchUILaunch.exe --AK --game "D:\Arknights\Arknights.exe"
```

异环官方模式下，等 TouchUILaunch 提示等待启动时，在官方启动器里点击开始。此模式不能与 `--nte-region` 同用。排查问题时可追加 `--log`。

## 已知问题

- **异环** 国服通过 Moonlight／Sunshine 原生触摸操作时，每次打开手机／ESC 菜单后首次滑动仍会失败。松手再滑一次即可翻页。设置列表按住拖动时，滚动距离仍大于手指移动距离。
- **星布谷地** 国服会不定时将玩家踢出游戏。已知与多指触控修复有关，具体原因尚未查明。PC 1.0.0 串流下使用鼠标或触摸拖动均可能出现视角晃动。这两项暂无已验证的解决办法。

## 验证范围

- 异环国服 1.6.6 HD 官方启动、UI 切换及基础触控已通过开发版实测。国际服 1.6.4 和国服 1.6.6 HD 的独立登录在 12 月 29 日的 r3 登录测试包上通过。UHD 仅验证了模拟安装目录。
- [#8 报告者使用 r4 确认连续摆荡](https://github.com/Jerry12228/TouchUILaunch/issues/8#issuecomment-8104313358)，随后[确认 r5 隐藏了 L Shift，按下与松开计数成对](https://github.com/Jerry12228/TouchUILaunch/issues/8#issuecomment-8161074685)。两区登录复测没有实际操作妮夏。
- 蓝色星原 TC 1.0.0.18 开发版实测确认编队和签到场景显示，未验证队伍保存或串流。终末地开发版已分别确认触控 UI 与基础操作、菜单与剧情点击。明日方舟 PC 37.7.41 开发版通过实测，未逐一覆盖各类输入设备。
- 本次正式包进行离线构建、自动化测试和解压核验，具体结果见 [release.json](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.7.0/release.json)。最终 ZIP 未另行启动游戏或串流复测。可用 [SHA256SUMS.txt](https://github.com/Jerry12228/TouchUILaunch/releases/download/0.7.0/SHA256SUMS.txt) 校验下载文件。

## English summary

0.7.0 adds Azur Promilia (`--AP`), improves CN compatibility for Endfield and Arknights, and updates Genshin Impact detection. Keep TouchUILaunch running until Endfield exits. Use `--ef-launcher` to select the official `Games.exe` if needed.

NTE now handles nested HD/UHD installations and can start even if phone paging is unsupported. On supported layouts, Nitsa gets a separate swing button without the L Shift prompt or special keyboard handling. Choose **NTE Login** for independent CN/Global login. With **Standard**, use `--nte-official` or `--nte-launcher`.

The first swipe after opening NTE's phone menu can still fail. Lift your finger and swipe again. Settings may scroll too far. Petit Planet has intermittent CN server disconnects linked to the multitouch fix and camera wobble with both mouse and touch. Live results above come from development builds. The final archives were checked offline.
