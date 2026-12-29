# 妮夏独立触控按钮 r5 复测

r4 已确认能够摆荡。r5 保留瞄准图标下方的独立按钮，隐藏血条旁的 L Shift 提示，
移除摆荡专用键盘处理和键盘采样。无需按 Shift 测试。

1. 退出异环及官方启动器，解压到新的可写目录。在 `Nitsa-button-fix` 中运行 `Run-Test.cmd`，
   输入实际安装的 HTGame.exe 路径，按官方流程登录。
2. 在允许摆荡的非战斗场景选择妮夏。分别在地面和起跳后观察瞄准图标下方的独立按钮，
   确认血条旁没有重复的 L Shift 图标。请各留一张截图。
3. 起跳后按住独立按钮，再松开，重复三次。记录能否起摆、持续、释放和落地重试。
   切换其他角色再切回妮夏，检查按钮和提示，复测一次摆荡。顺带检查普通移动与闪避。
4. 记录测试时间、时区和异常，填写 RESULTS.txt。退出游戏和官方启动器后运行 Collect-Logs.cmd。
   成功、提示仍在、按钮失效或启动异常都请返回生成的 ZIP，并附上截图。

## 如何看日志

- 每份日志带独立构建编号。worker 中的 `Nitsa GSkillPanel display correction installed` 表示已装入独立按钮修正。
- `Nitsa PC swing prompt suppression installed` 表示已装入提示隐藏逻辑。
  如果显示 `Nitsa PC swing prompt unchanged`，请一并提供该行的原因。此时仍可测试触控按钮。
- 城市技能日志分别记录 `nitsa_panel_calls`、`nitsa_prompt_calls`、`nitsa_prompt_original_false`、
  `input_press` 和 `input_release`。这些数字用于定位执行路径，实际显示和操作以测试结果为准。
- 首次打开 ESC 菜单后的第一下滑动仍是已知问题。
