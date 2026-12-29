# RAND Tool

**FL Studio 原生 LFO 调制器** by ak1NaN [下载 1.7.0](https://github.com/ak1NaN/RandTool/releases/tag/v1.7.0) 



<p>
  <img src="docs/sine.png" width="49%" alt="67">
  <img src="docs/random.png" width="49%" alt="325">
</p>

RAND Tool 提供 [5 种周期波形和 4 种随机波形](#波形一览)，通过 FL Studio 的**内部控制器**驱动参数。一条曲线可以带动多个旋钮，切换波形也会保留链接。插件本身不改变音频，无需设置 MIDI 端口、安装脚本或创建自动化剪辑。其使用方式类似peak controller，但面板操作更像live的lfo。

## 下载与安装

| 下载 1.7.0（ZIP） |
| --- |
| [macOS · Apple 芯片][arm] |
| [macOS · Intel][intel] |
| [Windows · x64][win] |

由于使用了FL的原生SDK，不能像普通vst插件一样放到一般路径。解压后，需要**把整个 `RAND Tool` 文件夹**复制到 FL Studio 的原生效果器目录才可识别使用。

**macOS**　打开访达，按 `⇧⌘G`，粘贴以下路径。如果FL版本不同，请把路径里的 `FL Studio 2026.app` 换成实际名称。

```text
/Applications/FL Studio 2026.app/Contents/Resources/FL/Plugins/Fruity/Effects/
```

**Windows**　打开 `FL64.exe` 所在的文件夹或右键FL快捷方式定位其exe，再进入以下目录。

```text
Plugins\Fruity\Effects\
```

重新打开 FL Studio，使用plugin manager识别就行，和一般插件使用没有区别，但需注意若更新FL，可能要重新安装插件
## 连接旋钮（或其他可控位置）

1. 在 RAND Tool 标题栏看一下实例编号，例如 **ID 01**
2. 右击要控制的旋钮，选择 **Link to controller**。在 **Internal controller** 里找到编号对应的 RAND Tool，点 **Accept**。
3. 在 RAND Tool 上点 **Run**。按钮变成 **Stop**，说明控制器正在运行。

**第三方插件**　先动一下目标旋钮，再选 **Tools → Last tweaked → Link to controller**。

**再连一个旋钮**　对新旋钮重复第 2 步，在确认前取消勾选 **Remove conflicts**，就能保留前面的链接。想要另一条独立曲线时，再加载一个 RAND Tool，按新的编号连接。

**解除链接**　只断开一个旋钮时，在它的链接窗口中选中对应链接，点 **Reset → Accept**。要断开当前实例的所有链接，右击左上角的波形名，再左击 **Clear All** 确认。

## 波形一览

五种周期波形适合有规律的起伏，四种随机波形都支持 **Seed** 和 **Repeat**。每种波形会分别记住自己的 **Jitter** 和 **Smooth** 设置。

| 波形 | 变化方式 |
| --- | --- |
| **Sine** | 平滑往返，可从波峰、波谷或中点开始 |
| **Triangle** | 匀速上升和下降，**Shape** 可移动峰值 |
| **Square** | 在高低两档之间切换，**Pulse Width** 决定高值持续多久 |
| **Up** / **Down** | 逐渐上升或下降，到周期末复位，**Shape** 可调弯曲程度 |
| **Random** | 每个周期取一个新值，保持到下个周期 |
| **Bin** | 随机选择高、低两档，可能连续几次选中同一档 |
| **Stray** | 相邻的随机值彼此关联，起伏更小 |
| **Glider** | 在随机点之间平滑滑动 |

<details>
<summary>旋钮没有变化时，先检查这几项</summary>

- 确认左上角圆钮是黄色，运行按钮显示 **Stop**，并且 **Hold** 没有开启。
- 检查链接中的编号是否和标题栏一致。**Depth** 要大于 0，**Min** 与 **Max** 不能相同。
- 如果波形在动而旋钮不动，请检查目标参数是否支持宿主控制。可以参考 [FL Studio 内部控制器手册](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/automation_internal.htm)。
- FL 的控制更新频率与工程速度和 PPQ 有关。速率很高时，目标旋钮可能跳过一些中间值。

</details>

## 性能表现

RAND Tool 的音频直通延迟为 **0 ms（0 个采样）**。关闭面板后，调制仍会继续。

| 单核 CPU 额外占用 | RAND Tool 1.7.0 | Ableton Live LFO |
| --- | ---: | ---: |
| 关闭面板（相对空工程） | 0.96% | 2.23% |
| 打开面板（相对空工程） | 11.36% | 12.45% |
| 界面开销（打开与关闭之差） | 10.40% | 10.22% |

**测试环境**　Apple M2，macOS，采样率 44.1 kHz，缓冲区 512 个采样，120 BPM。

测试时，每个宿主只加载一个调制器实例，使用 **Random** 波形控制一个声像旋钮，**Sync** 设为 1/4。RAND Tool 在 FL Studio 2026 中测了六轮，表中列出平均值。LFO 的数据来自同一台 Mac 上 Ableton Live 12.4.6 的一次测试。

| 延迟实测 | 计时区间 | 采样数 | 时间 |
| --- | --- | ---: | ---: |
| RAND Tool 1.7.0 | 整拍到 FL 原生参数更新 | 0 | 0 ms |
| Ableton Live LFO | 整拍到 VST3 参数更新 | 0–1 | 0–0.023 ms |
| RAND Tool → A1StereoControl | 收到控制值到输出增益变化 | 0 | 0 ms |
| RAND Tool → Fruity Balance | 收到控制值到音量开始变化 | 1 | 0.023 ms |
| Fruity Balance（96 PPQ） | 收到控制值到音量稳定 | 10–230 | 0.227–5.215 ms |
| Fruity Balance（192 PPQ） | 收到控制值到音量稳定 | 10–115 | 0.227–2.608 ms |
| Fruity Balance（384 PPQ） | 收到控制值到音量稳定 | 10–57 | 0.227–1.293 ms |

## 源码与构建

[下载 macOS 和 Windows 完整源码][source] · [构建与测试](src/BUILD.txt) · [fpsdk 接口许可](src/LICENSE-fpsdk.txt)

两个平台共用调制引擎和面板交互逻辑。进入 `src` 目录后，macOS 运行 `bash Build-Mac.sh test`，Windows 在命令提示符中运行 `Build.cmd test`。

[arm]: https://github.com/ak1NaN/RandTool/releases/download/v1.7.0/RAND-Tool-1.7.0-macOS-Apple-Silicon.zip
[intel]: https://github.com/ak1NaN/RandTool/releases/download/v1.7.0/RAND-Tool-1.7.0-macOS-Intel.zip
[win]: https://github.com/ak1NaN/RandTool/releases/download/v1.7.0/RAND-Tool-1.7.0-Windows-x64.zip
[source]: https://github.com/ak1NaN/RandTool/releases/download/v1.7.0/RAND-Tool-1.7.0-Source-Win-Mac.zip
