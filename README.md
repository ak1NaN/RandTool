# RAND Tool

**FL Studio 原生 LFO 调制器** · [下载 1.7.0](https://github.com/ak1NaN/RandTool/releases/tag/v1.7.0) · [快速上手](#连接旋钮)

把 RAND Tool 连到合成器的低通滤波器上，选 **Sine**，让一段贝斯随节拍一明一暗。换成 **Random**，每一拍都能有不同的亮度。打开 **Repeat**，每次循环都能重现同样的起伏。

<p>
  <img src="docs/sine.png" width="49%" alt="正弦波面板，Sync 设为四分音符，波峰对齐每拍开头">
  <img src="docs/random.png" width="49%" alt="随机波面板，Seed 为 12345，Repeat 已开启">
</p>

RAND Tool 提供 [5 种周期波形和 4 种随机波形](#波形一览)，通过 FL Studio 的**内部控制器**驱动参数。一条曲线可以带动多个旋钮，切换波形也会保留链接。插件本身不改变音频，无需设置 MIDI 端口、安装脚本或创建自动化剪辑。

## 下载与安装

| 下载 1.7.0（ZIP） | 使用说明 |
| --- | --- |
| [macOS · Apple 芯片][arm] | [安装说明](src/README-macOS.txt) |
| [macOS · Intel][intel] | [安装说明](src/README-macOS.txt) |
| [Windows · x64][win] | [安装说明](src/README.txt) |

在 Mac 上可以从苹果菜单打开「关于本机」查看芯片型号。如果在 Apple 芯片的 Mac 上通过 Rosetta 运行 FL Studio，请选 Intel 版。

保存工程并退出 FL Studio。解压后，**把整个 `RAND Tool` 文件夹**复制到 FL Studio 的原生效果器目录。

**macOS**　打开访达，按 `⇧⌘G`，粘贴以下路径。如果应用名称不同，请把路径里的 `FL Studio 2026.app` 换成实际名称。

```text
/Applications/FL Studio 2026.app/Contents/Resources/FL/Plugins/Fruity/Effects/
```

**Windows**　打开 `FL64.exe` 所在的文件夹，再进入以下目录。

```text
Plugins\Fruity\Effects\
```

重新打开 FL Studio，把刚复制的文件夹里的 `RAND Tool.fst` 拖到混音器的空效果槽。即使插件列表里还搜不到它，也可以这样加载。

> Mac 版采用本地签名，尚未经过 Apple 公证，部分系统可能阻止加载。复制到应用包内会影响严格的签名校验。更新 FL Studio 后，可能需要重新复制插件。

## 连接旋钮

1. 在 RAND Tool 标题栏看一下实例编号，例如 **ID 01**。第一次试用，建议先把 **Min** 和 **Max** 设为 **30%** 和 **60%**，让旋钮在较小的范围内变化。
2. 右击要控制的旋钮，选择 **Link to controller**。在 **Internal controller** 里找到编号对应的 RAND Tool，点 **Accept**。
3. 在 RAND Tool 上点 **Run**。按钮变成 **Stop**，说明控制器正在运行。

**第三方插件**　先动一下目标旋钮，再选 **Tools → Last tweaked → Link to controller**。如果 FL 没有识别到这次操作，可以在插件菜单里选 **Browse parameters**，从浏览器里右击对应参数进行链接。目标插件需要向 FL 公开这个参数。

**再连一个旋钮**　对新旋钮重复第 2 步，在确认前取消勾选 **Remove conflicts**，就能保留前面的链接。想要另一条独立曲线时，再加载一个 RAND Tool，按新的编号连接。

**解除链接**　只断开一个旋钮时，在它的链接窗口中选中对应链接，点 **Reset → Accept**。要断开当前实例的所有链接，右击左上角的波形名，再左击 **Clear All** 确认。

## 两个四拍示例

在一个 4/4 拍工程里循环第一小节。点左上角的波形名切换模式，选择 **Sync**，右击 **Rate** 选 **1/4**。

### 让滤波器在每拍开头打开

选 **Sine**，把 **Alignment** 设为 **Peak**，**Jitter** 和 **Smooth** 设为 0。正弦波会在每拍开头到达最高点，半拍后降到最低点。把 **Alignment** 换成 **Trough**，就能让滤波器在正拍收住、反拍打开。

### 让四拍随机变化每次都一样

选 **Random**，把 **Phase**、**Jitter** 和 **Smooth** 都设为 **0%**。双击 **Seed** 下方的数字，输入 `12345` 并按回车，再点亮 **Repeat**。从工程开头播放，循环这四拍就能听到相同的变化。

- **Sync** 决定多久换一次值。换成 **Hz**，可以按每秒的周期数设置速度。
- **Seed** 决定使用哪组随机数。可输入 `0–65535`，也可以点旁边的 ↻ 换一组。
- **Repeat** 决定随机序列是否跟随工程位置。默认关闭，每轮循环继续取新值。开启后，只要种子、调制参数和工程速度设置相同，重播、跳转或重新打开工程，同一位置的控制值就相同。**Sync** 和 **Hz** 都支持。

Repeat 固定的是 RAND Tool 发出的控制值。目标插件自身的随机变化、平滑和延迟仍会影响最终听感。

## 波形一览

五种周期波形适合有规律的起伏，四种随机波形都支持 **Seed** 和 **Repeat**。每种波形会分别记住自己的 **Jitter** 和 **Smooth** 设置。

| 波形 | 变化方式 | 可以试试 |
| --- | --- | --- |
| **Sine** | 平滑往返，可从波峰、波谷或中点开始 | 让声像在左右之间来回移动 |
| **Triangle** | 匀速上升和下降，**Shape** 可移动峰值 | 让滤波器缓慢打开、快速收回 |
| **Square** | 在高低两档之间切换，**Pulse Width** 决定高值持续多久 | 让音量按节奏开合 |
| **Up** / **Down** | 逐渐上升或下降，到周期末复位，**Shape** 可调弯曲程度 | 每小节重复一次扫频 |
| **Random** | 每个周期取一个新值，保持到下个周期 | 给重复的贝斯加一点音色变化 |
| **Bin** | 随机选择高、低两档，可能连续几次选中同一档 | 让部分鼓点带上更多延迟 |
| **Stray** | 相邻的随机值彼此关联，起伏更小 | 让合成器的音色逐步变化 |
| **Glider** | 在随机点之间平滑滑动 | 让铺底音色的声像缓慢漂移 |

<details>
<summary>旋钮没有变化时，先检查这几项</summary>

- 确认左上角圆钮是黄色，运行按钮显示 **Stop**，并且 **Hold** 没有开启。
- 检查链接中的编号是否和标题栏一致。**Depth** 要大于 0，**Min** 与 **Max** 不能相同。
- 如果波形在动而旋钮不动，请检查目标参数是否支持宿主控制。可以参考 [FL Studio 内部控制器手册](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/automation_internal.htm)。
- FL 的控制更新频率与工程速度和 PPQ 有关。速率很高时，目标旋钮可能跳过一些中间值。

</details>

## 源码与构建

[下载 macOS 和 Windows 完整源码][source] · [构建与测试](src/BUILD.txt) · [fpsdk 接口许可](src/LICENSE-fpsdk.txt)

两个平台共用调制引擎和面板交互逻辑。进入 `src` 目录后，macOS 运行 `bash Build-Mac.sh test`，Windows 在命令提示符中运行 `Build.cmd test`。

[arm]: https://github.com/ak1NaN/RandTool/releases/download/v1.7.0/RAND-Tool-1.7.0-macOS-Apple-Silicon.zip
[intel]: https://github.com/ak1NaN/RandTool/releases/download/v1.7.0/RAND-Tool-1.7.0-macOS-Intel.zip
[win]: https://github.com/ak1NaN/RandTool/releases/download/v1.7.0/RAND-Tool-1.7.0-Windows-x64.zip
[source]: https://github.com/ak1NaN/RandTool/releases/download/v1.7.0/RAND-Tool-1.7.0-Source-Win-Mac.zip
