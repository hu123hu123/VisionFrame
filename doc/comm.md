# 通信集成（全局通信设置 + 收发工具）

> 依赖外部库 `QTCommunication`，已随仓库放在 `Include/QTCommunication/`（`include/` 头、`lib/` 导入库、`bin/` 运行期 DLL），
> 布局与 `Include/opencv4120` 一致。换版本时整目录替换即可，无需改 CMake；
> 也可用 `-DVF_COMM_ROOT=<别的目录>` 覆盖。找不到就整体跳过：其余功能照常构建，界面上的「通信」按钮置灰。

## 1. 程序集划分

| 程序集 | 产物 | 依赖 | 职责 |
|---|---|---|---|
| `FrameComm` | `App/FrameComm.dll` | Qt Core + `QTCommunication.dll` | **全局通道表**（唯一单例）：通道配置、链路打开/关闭、收发队列、工程持久化。无 UI，`--headless` 可用 |
| `FrameCommTools` | `App/Bin/plugins/FrameCommTools.dll` | FarmeToolBase + FrameComm + Qt Core | 两个工具：`CommSendTool` / `CommReceiveTool`，分类「通信」 |
| `FrameCommToolsUI` | `App/Bin/plugins/FrameCommToolsUI.dll` | FrameToolRegistry + FrameComm + Qt Widgets | 两个参数面板（**不链接**工具 DLL，只 include 工具头） |
| 宿主 `VisionFrame.exe` | `Comm/CommDialog.{h,cpp,ui}` | FrameComm + `QTCommunicationCtrl.dll` | 通信设置与测试弹窗（通道表编辑 + 参数页 + 报文监视 + 手动发送） |

为什么必须单独一个 `FrameComm.dll`：通道表要**进程内唯一**——弹窗改配置、工具收发读配置，
只有链接同一份 DLL 才共享同一个单例；放进 exe 里插件就够不着了。

依赖方向单向：`宿主 / 工具 → FrameComm → QTCommunication`，工具侧完全不认识 `QTCommunicationCtrl`。

## 2. 界面：运行栏「通信」按钮

主窗口运行栏（与「运行」同一行）的 **通信** 按钮打开非模态弹窗：

```
┌ 通道 ─────────┬ 参数 ────────────────────────────────────────────┐
│ ● 回显 · tcp-  │ 名称 [回显] 类型 [TCP 客户端▾]  □自动连接         │
│ ○ PLC  · tcp-  │ ┌──────────────────────────────────────────────┐ │
│ ○ 扫码枪·serial│ │ 该链路的参数页（QTCommunicationCtrl 按 typeId）│ │
│ [新建][删除]   │ └──────────────────────────────────────────────┘ │
│                │ [应用] [连接]  已连接      收/发帧数与字节、丢弃   │
├ 报文监视 ──────┴──────────────────────────────────────────────────┤
│ 时间          方向  通道   字节  内容                              │
│ 16:25:55.288  发    回显   4     PING                              │
│ 16:25:55.289  收    回显   4     PING                              │
│ [发送内容____________________] □HEX [发送] [清空]                  │
└───────────────────────────────────────────────────────────────────┘
```

- 一个通道 = 一条链路（TCP 客户端 / TCP 服务端 / UDP / 串口，类型由通信库注册表决定）；
- **自动连接**：工程加载时自动打开（产线开机自启；`--headless` 同样生效）；
- 连接期间参数页自动锁定（`ILinkEditor::setEditable(false)`），断开后才能改；
- 「发送」发到左栏选中的通道；报文表格收发都记，超过 500 行丢最旧。

## 3. 工具

### 通信发送 `CommSendTool`

| 终端 | 方向 | 类型 | 说明 |
|---|---|---|---|
| `Input` | 入 | String | 可选；接了就用上游数据，没接用参数里的固定内容 |
| `SentBytes` | 出 | Int | 本次发出的字节数 |
| `Success` | 出 | Bool | 是否成功 |

参数：通道、固定内容、按十六进制解析（`01 03 00 00`）、同步发送 + 超时。
通道未选/不存在/未打开 → 返回 `ToolError`（节点标红）。

### 通信接收 `CommReceiveTool`

| 终端 | 方向 | 类型 | 说明 |
|---|---|---|---|
| `Output` | 出 | String | 收到的报文 |
| `ByteCount` | 出 | Int | 字节数 |
| `Success` | 出 | Bool | 本次是否收到 |
| `Hex` | 出 | String | 十六进制形式（默认不显示，从终端树加回来） |

参数：通道、等待方式（0 = 不等待；N ms；一直等到有数据）。
**超时不算失败**（返回 `ToolOk` + `Success=false`），否则按节拍跑的任务每轮都红；
只有通道未配置/未打开才 `ToolError`。

每条通道首次收发各记一行 Info 日志（`send first frame` / `receive first frame`），现场排障用。

## 4. 工程文件格式

`.vfproj` 根节点新增 `comm` 段（没配通道时不写）：

```json
"comm": {
  "version": 1,
  "channels": [
    { "id": "ch_a_srv", "name": "自测服务端", "type": "tcp-server",
      "params": "kind=tcp-server;bind=127.0.0.1:19011", "autoOpen": true },
    { "id": "ch_b_cli", "name": "自测客户端", "type": "tcp-client",
      "params": "kind=tcp-client;remote=127.0.0.1:19011;timeout=2000", "autoOpen": true }
  ]
}
```

- `params` 就是 `comm::LinkParams::toText()` 的原文，键名与通信库配置文件完全一致；
- 工具参数里存的是 **通道 id**（`channelId`），名称可改、id 不变；删通道会让引用它的工具报"通道不存在"。

## 5. 线程与回调

- 收数据在通信库的回调线程入队（`std::mutex` + `condition_variable`），`receive()` 在任务线程等待；
- 状态信号经 `QMetaObject::invokeMethod(..., QueuedConnection)` 投递——
  链路可能在 `open()` 内部同步回调 connect handler，直接发信号会重入 `CommManager` 造成死锁；
- 每个通道两把锁，顺序固定 `opMutex → inMutex`（前者管链路生命周期，后者管接收队列），无反向路径。

## 6. 冒烟验证

`deploy/comm-smoke.vfproj`：本机自环（进程内 TCP 服务端 + 客户端，端口 19011），
发送 4 字节、接收 4 字节，`autoOpen` 打开两个通道。

```bash
App/VisionFrame.exe --headless deploy/comm-smoke.vfproj    # 常驻，Ctrl+C 或 taskkill 结束
```

日志应出现：

```
[comm] communication settings loaded, channels=2
[comm] channel opened: ch_a_srv state=Connected
[comm] channel opened: ch_b_cli state=Connected
[comm] send first frame on ch_b_cli, bytes=4
[comm] receive first frame on ch_a_srv, bytes=4, from=127.0.0.1:49765#1
```

## 7. 已知边界

- 串口只验证过"无设备"路径，真实拔插/流控需接硬件复验；
- TCP 服务端的发送退化为广播（`sendToAll`）——服务端没有"整条链路单播"的语义；
- 通道配置改动在**断开状态**下才允许提交，避免参数与在跑的链路不一致；
- 接收队列上限 4096 帧，溢出丢最旧并在界面显示丢弃数。
