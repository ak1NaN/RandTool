RE RAND Tool 1.8.1
FL Studio 原生 LFO 调制器
ak1NaN

安装

1. 退出 FL Studio，找到 FL64.exe 所在的文件夹。也可以右击 FL Studio 快捷方式，选择“打开文件所在的位置”。
2. 进入 Plugins\Fruity\Effects，把完整的 RE RAND Tool 文件夹复制进去。
3. 重新打开 FL Studio，在混音器空效果槽选择 RE RAND Tool。如果列表里暂时找不到，直接把文件夹里的 RE RAND Tool.fst 拖到空效果槽，再加入收藏。

复制完成后，主文件相对 FL64.exe 的路径应为

Plugins\Fruity\Effects\RE RAND Tool\RE RAND Tool_x64.dll

适用于 Windows 64 位版 FL Studio。无需设置 MIDI 端口或安装脚本。请勿放进 VST 或 VST3 目录。更新 FL Studio 后可能需要重新复制。

1.7 仍叫 RAND Tool，两个版本可以共存。要打开旧工程，请先保留 1.7。配套源码中的 Upgrade-Project.py 可以为支持的工程生成使用新名称的副本。

连接旋钮

1. 右击目标旋钮，选 Link to controller。第三方插件可以先动一下旋钮，再到 Tools → Last tweaked → Link to controller。
2. 在 Internal controller 里选择与标题栏 ID 对应的 RE RAND Tool，点 Accept。
3. 点 Run 开始调制。点 Stop 暂停输出，链接会保留。左上角圆钮变灰表示旁通。

同一条曲线可以控制多个参数。继续连接时取消勾选 Remove conflicts。要断开当前实例的全部链接，右击 Waveform 下方的波形名，再左击 Clear All 确认。

调节波形

新实例默认使用 Sine。点波形名切换波形。拖动旋钮或数值，按住 Shift 可微调，双击恢复默认。在 Rate 或下方数值上直接上下拖动，就能调节速度。Hz 按秒运行，节拍器按钮切换到工程同步。

运行时，波形从右往左滚动，整屏约 3 秒。勾选 ×10 后，旋钮仍显示基础速率，2.00 Hz 实际按 20 Hz 运行。周期波非常密集时会显示为一条色带。目标参数的更新频率仍取决于 FL Studio 的工程速度和 PPQ。

Shape 调整周期内的曲线形状，在 Square 上改变高低电平的时长。Steps 把输出分成台阶，Off 为连续变化，1 只保留高低两档。灰色项目在当前波形上不可调。Jitter 和 Smooth 会按波形分别记忆。Min、Max 决定输出范围，可以反向。

Random、Bin、Stray 和 Glider 共用一个 Seed，初始值为 67。载入工程或预设时，保留已保存的值。双击 Seed 输入 0 到 65535 的整数，点弯箭头换一个种子。打开 Repeat 后，参数和速度设置相同时，从相同工程位置播放会得到相同的随机序列。

预设和外观

点右上角循环箭头选择预设，Default 恢复默认参数。点磁盘保存 .rertpreset，保存后可以在 User Presets 里找到它。载入预设会保留当前 ID、链接和 Run 状态。

点省略号，用 Load Preset… 打开预设，Choose Preset Folder… 指定目录，Show Preset Folder 打开目录。默认目录是 Windows“文档”下的 ak1NaN\RE RAND Tool\Presets。切换目录时不会移动已有预设。

点右上角的省略号，在 Zoom 里选择窗口大小。共有七档，选 150% 恢复默认大小。

勾选省略号菜单里的 Light Theme 切换到浅色，取消勾选恢复深色。两种外观都已内置，附带的两个 .rertskin 文件可直接拖到面板上，无需安装。预设文件也可以拖入。如果 Windows 阻止拖放，请从省略号菜单选择 Load Skin… 或 Load Preset…。
