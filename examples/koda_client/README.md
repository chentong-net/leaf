# EasyCode Agent Client

`agent-client` 是使用 Leaf C++ 组件和
[`easycode/server-api.md`](../../easycode/server-api.md) 实现的 macOS 桌面客户端。
它不依赖 EasyCode Desktop 的 TypeScript 渲染层。

## 当前能力

- 读取运行信息、工作区、会话、模型配置和 Prompt Profile。
- 按工作区展示会话，支持新建、切换、重命名、置顶和删除会话。
- 加载会话消息、任务进度和待处理权限/问题。
- 通过 SSE 合并文本、推理、工具调用和运行状态，并在断线后按 `seq` 续传。
- 使用 Leaf Markdown 组件展示助手回复。
- 支持发送 Prompt、回合中断、权限回复和问题回答。
- 展示上下文用量、单轮输出预留和压缩状态。
- 支持配置 Server 地址、访问令牌和添加工作区。

## 快捷键

- `Cmd+N`：新建会话
- `Cmd+,`：打开连接与工作区设置
- `Cmd+Shift+M`：打开当前会话操作
- `Escape`：关闭弹层；回合运行时中断生成

当前界面不包含图片附件选择、模型/Prompt Profile 的完整编辑页面。对应 API
已经在接口层预留扩展位置。

## 构建

`cpp-httplib` 位于 `third_party/cpp-httplib`。macOS Debug 构建：

```bash
./leaf.sh build --target macos --mode debug
```

## 启动

默认连接 `http://127.0.0.1:58984`，启动前可通过环境变量覆盖：

```bash
EASYCODE_BASE_URL="http://127.0.0.1:58984" \
EASYCODE_TOKEN="your-access-token" \
./leaf.sh run --target macos --mode debug
```

也可以在应用内点击“设置”，修改服务地址和访问令牌。

## 分层

- `network/NetworkClient.h` 定义与第三方 HTTP 库无关的请求、响应和流接口。
- `network/HttplibNetworkClient.*` 是当前唯一的 `cpp-httplib` 适配实现。
- `api/EasyCodeApi.*` 负责认证头、路由、统一响应信封和 SSE 解码。
- `model/` 保存协议对象和 JSON 工具，不包含 UI 或图形 API。
- `state/AgentClientStore.*` 负责后台回调编排、主线程切换、事件去重和重连。
- `ui/AgentClientPage.*` 只组合 Leaf 组件，不直接调用图形绘制 API。
