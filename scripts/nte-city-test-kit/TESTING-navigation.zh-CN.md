# 妮夏都市技能 r3：导航模式对照

本轮根据 #8 的 r2 回报，只比较“是否把导航请求强制成 Touch”。
两版均保留 r2 的手机布局判断、原生摆荡按键路径和相同诊断。
这不是两种布局资源，也没有新增摆荡按钮或绕过角色／场景资格。

| 目录 | 导航行为 |
| --- | --- |
| A-forced-touch | 对照：仍将原游戏的每次导航请求改成 Touch=2；行为对应 r2 的 B-native-key |
| B-native-navigation | 实验：把原游戏请求的导航类型原样交给其原 setter；不强制键鼠、手柄或触摸类型 |

`B-native-navigation` 在真实触摸后仍可能自然切换为 Touch。这与工具强制 Touch 是两件事，
日志会分别记录 requested、forwarded、before、after。这个实验只检验导航覆盖的影响，
不预先假定 GeForce NOW 的实现或缺失按钮一定由导航造成。

## 测试顺序

1. 解压到新的可写目录。先测 B-native-navigation，再测 A-forced-touch。
   每次都退出游戏和官方启动器，保留每个目录配套的 EXE/DLL，双击 `Run-Test.cmd`，
   输入实际安装的 `HTGame.exe` 路径，按官方启动链路登录。
2. 进入世界后，先只用键鼠、暂不触摸屏幕，记录 F1/B/ESC/Enter 等提示是否出现，
   普通角色 W／Shift 是否有效。再切妮夏，记录瞄准图标下方是否有独立灰色圆形按钮。
   如果可以，请截一张起跳前、一张起跳后的画面。
3. 起跳后先只按 Left Shift，按住约一秒后松开，重复三次。再触摸屏幕，观察提示是否变化，
   独立圆形按钮是否出现／亮起，尝试按下、持续、释放。没有按钮请填“未显示”，
   不要将闪避按钮或血条旁的 L Shift 提示当作独立摆荡按钮。
4. 分别记录触摸摇杆、W 移动／控制摆荡是否有效；落地重试、切换角色后再试；
   检查基本移动、闪避、镜头、菜单触摸有无回归。ESC 每次打开后的首次滑动仍为已知问题。
5. 每一组操作之间隔约五秒，记下本地时间和时区。尽量在启动后十五分钟内测试，
   填写当前目录 `RESULTS.txt`，退出游戏和官方启动器后运行 `Collect-Logs.cmd`。
6. 换另一版重复。成功、无效、布局变化、启动失败都返回各自日志 ZIP，勿覆盖旧记录。

## 日志与判断

所有日志和 manifest 都有独立 build ID。manifest 另列 `comparison=Navigation`、
`preserve_native_swing=ON` 和 `force_touch_navigation=ON/OFF`，防止与 r1/r2 的 A/B 含义混淆。
源码 ZIP 和 SHA-256 校验文件随包提供。

- launcher／worker／city 日志写明 `force-touch` 或 `preserve-game-request`。
- `nte-city-*.log` 保留 r2 的比较采样、资格判断、原生输入与入口字节观察；新增
  `nav_forwarded`，以及 requested／forwarded 的 0=键鼠、1=手柄、2=Touch、3=其他值的次数。
  `nav_before/after` 是原 setter 前后读回；256 表示未观察／不可读。
  实验版 `requested=forwarded` 才表示请求被原样转发；after 仍可能受原 setter 的锁及游戏逻辑影响。
- city 日志最多一小时／8192 条快照；窗口输入 CSV 最多十五分钟／4096 条，
  仍只增加 Left Shift/W 的 K/R 记录，不记录文本或其他键。此前 CSV 漏掉实际触摸，
  因此本轮也不把 K/R 缺失当作按键未送达的证据。
- 没有独立按钮、采样 mismatch、资格判断未进入和施放失败分别记录。
  A/B 差异需要结合画面与实际操作，不能单凭导航读回值宣布修复。

无需账号资料、SDK 通信帧或整个游戏目录。保留现有第三方组件配置并在结果表注明；
不要在两版之间同时更改其他条件。
