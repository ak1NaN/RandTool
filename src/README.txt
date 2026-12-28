RAND Tool 1.7.0    |    ak1NaN    |    Windows x64
FL Studio 原生内部控制器

一、复制安装

1. 退出 FL Studio。解压后只复制整个「RAND Tool」文件夹。
2. 打开 FL64.exe 所在的位置，进入 Plugins\Fruity\Effects，粘贴该文件夹。
   如果 FL 安装在 D:\FL Studio25，完成后应能找到以下文件。

   D:\FL Studio25\Plugins\Fruity\Effects\RAND Tool\RAND Tool_x64.dll

3. 打开一个空白工程，把 RAND Tool 文件夹里的 RAND Tool.fst 拖到混音器空效果槽。
   已能在 FL 效果列表中看到 RAND Tool 时，也可以从列表直接加载。

升级时先把旧的同名文件夹备份到 FL 安装目录之外。请保留原工程副本。
本包使用 FL 的 Fruity 原生接口，只适用于 Windows x64 版 FL Studio。
无需安装程序、MIDI 驱动、额外运行库、脚本或后台服务。请勿放进 VST3 目录。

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
在 4/4 拍下，每个四分音符开始时换一次值。循环第一小节即可重复这四个值。

快速核对。新建 120 BPM、4/4、96 PPQ 的空白工程，采用上面的设置。
保持 Depth 100%、Offset 0%、Min 0%、Max 100%，关闭 Hold，从歌曲起点播放。
观察插件右上方波形区的百分比，前四拍应约为 31.1%、59.4%、52.2%、55.3%。
这里看的是控制器自身的数值，目标旋钮的刻度和映射公式可能不同。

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

五、排查与移除

• 找不到插件时，先确认当前 FL64.exe 与插件在同一个 FL 安装目录中，且没有多套
  一层 RAND Tool 文件夹。可直接拖入随包的 RAND Tool.fst。
• 若希望从 FL 浏览器加载，可把 RAND Tool.fst 另复制到 FL 用户数据目录的
  Presets\Plugin database\Effects\Controller。请保留已有的自定义预设。
• 旋钮不动时，检查 ID、Run、旁路、Hold、Depth 及 Min 和 Max 是否相等。
  控制更新频率受 FL 工程速度及 PPQ 影响。极快速率下可能跳过部分值。
• 本版可读取较早的原生状态。开启 Repeat 后保存的工程请用 1.7.0 或更新版本打开。
  旧 VST3 工程仍需对应 VST3。更新 FL 后可能需要重新复制插件。
• 退出 FL 后，移走 Plugins\Fruity\Effects 下的 RAND Tool 文件夹即可移除插件。
  如果另复制过浏览器预设，只需移走自己添加的那一份。

接口许可见同一文件夹内的 LICENSE-fpsdk.txt。
