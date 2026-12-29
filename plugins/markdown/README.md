# Leaf Markdown

`LFMarkdownView` 是使用现有 Leaf UI 组件组合实现的跨平台 Markdown 展示组件。

Markdown 插件分为四个领域：`model/` 保存语法树，`parser/` 从源码构建语法树，`compose/` 把语法树组合成 Leaf 组件树，`view/` 提供应用直接使用的展示门面。

插件不引用或调用 `LFRenderer`、`LFPaint`、NanoVG、OpenGL 或 Metal，也不使用 `LFTexture`。无图片的多样式行内内容由 Core 的 `LFRichText` 统一排版；图片、表格、引用、列表和滚动容器分别由 `LFImage`、`LFText`、`LFBox`、`LFLinear` 与 `LFScrollView` 组合。

## 使用方式

```cpp
#include "LFMarkdown.h"

auto view = LFMarkdownView::create();
view->matchParentWidth();
view->matchParentHeight();
view->setOnLinkTap([](const std::string& destination) {
    LF_LOGI("open: %s", destination.c_str());
});
view->setMarkdown(source);
page->addChild(view);
```

主题通过 `LFMarkdownTheme` 配置。粗体使用 `LFFontWeight` 选择的真实内置字体；默认选择 `LFFontWeight::Bold`。由于当前资源没有 Italic 字体，斜体使用 `LFText` 的组件内倾斜效果。

## 支持范围

- ATX 与 Setext 标题
- 段落、软换行和硬换行
- 独立的粗体与斜体语法
- 链接点击和鼠标悬停下划线
- 行内代码与围栏代码块
- 行内图片与独立图片
- 有序列表、无序列表和嵌套列表
- 表格及左、中、右列对齐
- 多层嵌套引用
- 分隔线与反斜杠转义
- LaTeX 数学公式（行内 `$...$`、`\(...\)`，独立 `$$...$$`、`\[...\]`）

当前不解析 HTML，HTML 标签会作为普通文本显示。

## 数学公式

`math/` 是插件内部的独立公式排版模块，按 `model`、`parser`、`font`、`layout`、`node` 分层。Markdown InlineParser/BlockParser 只识别定界符并保存原始公式，Composer 创建 `math/node` 中的 `LFMathNode`；它只组合 `LFText`、`LFBox` 等上层组件，不访问 `LFRenderer`、`LFPaint`。

当前支持常见数学结构：上下标与撇号、分式/连分式、二项式、根式及根指数、重音与上下划线、`\left...\right` 伸缩定界符、大型运算符上下限、函数名与极限、矩阵及 `pmatrix/bmatrix/Bmatrix/vmatrix/Vmatrix`、`cases`、`aligned`、`gathered`、`\text`、显式数学字母样式和常用间距命令。未识别的命令或结构保留 Markdown 源码显示，不会静默丢失。

数学字体使用 Core 统一登记、字体族名为 `math` 的 Latin Modern Math。字体度量快照位于 `math/font/`，随字体版本更新维护。此实现是面向展示的 LaTeX 数学子集，不执行 `\newcommand` 等 TeX 宏编程，也不解析 `\usepackage`、`\input` 或文档类。
