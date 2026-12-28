RAND Tool 1.7.0
ak1NaN  ·  FL Studio 2026 for macOS  ·  Apple 芯片与 Intel

RAND Tool 是一个 FL Studio 原生内部控制器。用一条波形带动滤波器截止频率、
混响干湿比等可调参数。插件本身不改变音频，也不需要设置 MIDI、虚拟端口或脚本。

一、安装与打开

1. 保存工程并退出 FL Studio。在访达按 Shift + Command + G，粘贴下面的路径，按回车。

/Applications/FL Studio 2026.app/Contents/Resources/FL/Plugins/Fruity/Effects/

2. 把随附的「RAND Tool」文件夹整个复制进去。
3. 重新打开 FL Studio，把「RAND Tool」里的 RAND Tool.fst 拖到混音器的空效果槽。

二、让第一个旋钮动起来

1. 记住 RAND Tool 标题栏的编号，例如 ID 01。
2. 右击想控制的旋钮，选 Link to controller。在 Internal controller 列表中
   选择编号相同的 RAND Tool，点 Accept。
   第三方插件可先动一下目标旋钮，再选 Tools → Last tweaked → Link to controller。
   目标参数需要支持 FL 的宿主控制。
3. 点 RAND Tool 的 Run。按钮显示 Stop 表示正在运行。初次测试可把 Min、Max
   设为 30% 和 60%，把变化限制在较小的范围内。

一个实例可以控制多个旋钮。添加后续链接时，先取消勾选 Remove conflicts。
需要另一条独立曲线时，再加载一个 RAND Tool，按新的 ID 连接。
解除一个链接，在目标旋钮的 Link to controller 里选中对应链接，点 Reset，再点 Accept。
解除本实例的全部链接，右击左上方的波形名，再左击 Clear All 确认。
再次右击或按 Esc 可取消。清除链接后，目标可能停留在最后的数值。

三、做一段每次都一样的随机变化

选择 Random，点 Sync，把 Rate 设为 1/4，把 Phase、Jitter 和 Smooth 设为 0。
双击 Seed 数字，输入 12345，按回车。点亮旁边的 Repeat，点 Run 后播放工程。
在 4/4 拍下，每个四分音符开始时换一次值。循环第一小节就能听到相同的四步变化。

• Seed 可输入 0 到 65535 的整数。回车确认，Esc 取消，点 ↻ 换一个随机种子。
• Repeat 默认关闭，灰框表示继续生成新值，黄色表示跟随工程位置。
  保持 Seed、调制参数和工程速度设置相同，从头播放、跳到中间、循环或重开工程，
  同一位置都会得到同一控制值。Sync 和 Hz 都支持，Jitter 和 Smooth 也可复现。
• Repeat 适用于 Random、Bin、Stray 和 Glider。开关与 Seed 随每个实例保存。
  FL 停止时仍可试听，再次播放会跟随工程位置。Hold 期间保持当前输出。
• Repeat 固定的是控制值。目标效果器自己的随机性、平滑和延迟仍会影响声音。

四、波形和常用操作

左击当前波形名打开菜单。切换波形保留链接，九种波形分别记忆 Jitter 和 Smooth。

Random      每个周期换一个随机值，保持到下一次变化。
Bin         随机选择高、低两档，连续两次可能相同。
Stray       相邻的随机值有关联，适合较小的阶梯起伏。
Glider      在随机点之间平滑滑动。
Sine        正弦波。用 Alignment 选择上升中点、波峰、下降中点或波谷。
Triangle    三角波。用 Shape 移动峰值的位置。
Square      方波。Pulse Width 调整高电平占比，范围为 4% 到 96%。
Up / Down   上升或下降锯齿波。用 Shape 调整弯曲程度。

• Rate 控制快慢。Sync 跟随节拍，Hz 按每秒周期数运行，×10 只在 Hz 下可用。
  右击 Rate 打开速率菜单。想让正弦波每拍到达峰值，可选 Sine、Sync、1/4、
  Alignment → Peak，保持 Jitter 和 Smooth 为 0，Min 小于 Max。
• Min 和 Max 限制输出范围，对调可反向。Depth 控制变化幅度，Offset 移动中心，
  Phase 调整起点。Jitter 加入细微抖动，Smooth 让突变更平缓。
• 左上角圆钮黄色为启用，灰色为旁路。Stop 暂停输出并保留链接。
  Hold 保持当前数值。R 在 Hz 下重新触发，Repeat 跟随播放时暂不可用。
• 拖动调节，按住 Shift 细调，双击旋钮恢复默认。拖动右下角缩放面板，
  双击右下角恢复默认大小。

五、排查与卸载

• 路径打不开时，在访达右击 FL Studio，选择「显示包内容」，依次打开
  Contents → Resources → FL → Plugins → Fruity → Effects。
• 升级前先把旧的同名文件夹移到应用包外备份。确认没有多套一层 RAND Tool 文件夹。
• 旋钮不动时，检查实例 ID、Run、旁路、Hold、Depth 及 Min 和 Max 是否相等。
  极快速率下可能跳过部分值，控制更新频率受 FL 的速度与 PPQ 影响。
• 1.6.1 及更早的原生工程默认关闭 Repeat。开启 Repeat 后保存的工程请用 1.7.0
  或更新版本打开。早期 VST3 工程仍需原 VST3。更新 FL 后可能需要重新复制插件。
• 本版使用本地临时签名，未经 Apple 公证。其他 Mac 可能阻止加载。
  将插件放入 FL 应用包会影响严格的资源签名校验。请勿关闭系统安全保护。
• 卸载时退出 FL Studio，移走 Effects 下的 RAND Tool 文件夹即可。

接口所用 fpsdk 的许可见 RAND Tool 文件夹内的 LICENSE-fpsdk.txt。
