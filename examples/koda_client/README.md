# Koda Client

`koda_client` 是使用 Leaf C++ 组件实现的 macOS、Android 和 iOS 客户端，仅通过
HTTP 和 SSE 访问本机 Koda Server。

## 当前能力

- 读取运行信息、工作区、会话、模型配置和 Prompt Profile。
- 按工作区展示会话，支持新建、切换、重命名、置顶和删除会话。
- 加载会话消息、任务进度和待处理权限/问题。
- 通过 SSE 合并文本、推理、工具调用和运行状态，并在断线后按 `seq` 续传。
- 使用 Leaf Markdown 组件展示助手回复。
- 支持发送 Prompt、回合中断、权限回复和问题回答。
- 支持通过系统图片选择器添加图片附件，并在会话中展示历史图片。
- macOS 支持直接粘贴剪贴板图片；纯文本剪贴板仍按文本粘贴。
- 展示上下文用量、单轮输出预留和压缩状态。
- 支持在设置中维护模型配置、联网参数和图片发送平台。
- 支持通过“智能体”入口维护提示配置。
- 支持添加本机工作区。

## 快捷键

- `Cmd+N`：新建会话
- `Cmd+,`：打开设置
- `Cmd+Shift+I`：选择图片附件
- `Cmd+Shift+M`：打开当前会话操作
- `Cmd+V`：粘贴剪贴板图片或文本
- `Escape`：关闭弹层；回合运行时中断生成

模型配置和提示配置使用 Koda Server 现有接口，设置只由客户端负责展示和提交。

## 启动

客户端和 Koda Server 编译在同一个可执行文件中。使用 `--server` 参数启动时，客户端会在
后台线程中启动 Koda Server，等待服务就绪后连接。退出客户端时，Server 随进程一起结束。

Server 工作目录为：

```text
~/Library/Application Support/Leaf/koda_server
```

配置文件为 `koda_server_config.toml`。如果配置端口被其他服务占用，客户端会改写其中的
`server.port`，并使用第一个可用端口。Koda Server 只允许监听 `127.0.0.1`。

## 构建

`cpp-httplib` 位于 `third_party/cpp-httplib`。macOS Debug 构建：

```bash
./leaf.sh build --target macos --mode debug
```

构建后通过以下方式同时启动客户端和 Server：

```bash
./build/macos/debug/leaf-app-macos-debug-arm64 --server
```

## 分层

- `network/NetworkClient.h` 定义与第三方 HTTP 库无关的请求、响应和流接口。
- `network/HttplibNetworkClient.*` 是当前唯一的 `cpp-httplib` 适配实现。
- `api/KodaServerApi.*` 负责 Koda Server 路由、统一响应信封和 SSE 解码。
- `server/KodaServerBackground.*` 负责 Server 配置、端口选择、后台启动和就绪探测。
- `http_client_plugin/` 按平台提供 Server 出站 HTTP 实现；Android 使用
  `HttpURLConnection`，iOS 使用 `NSURLSession`，macOS 使用默认 `cpp-httplib`。
- `model/` 保存协议对象和 JSON 工具，不包含 UI 或图形 API。
- `state/AgentClientStore.*` 负责后台回调编排、主线程切换、事件去重和重连。
- `ui/AgentClientPage.*` 只组合 Leaf 组件，不直接调用图形绘制 API。
