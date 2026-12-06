---
title: Markdown 全套教程
author: mTools
---

# Markdown 全套教程

欢迎使用 mTools 的内置 Markdown 教程。这份文档本身就是一篇 Markdown，你可以直接编辑、切换阅读模式，或者另存为一份自己的笔记。

> [!TIP]
> 左侧是源码，右侧是实时预览。工具栏的“眼睛”按钮可以切换阅读模式，`Ctrl+F` 可以查找，`Ctrl+H` 可以替换。

[回到顶部](#markdown-全套教程)

[TOC]

## 1. 基础语法

### 1.1 标题

使用 1 到 6 个 `#` 表示不同级别的标题：

```markdown
# 一级标题
## 二级标题
### 三级标题
```

### 1.2 段落与换行

段落之间空一行。普通换行会把两行合并成同一段；如果需要强制换行，可以在行尾加两个空格，或者直接使用 `<br>`。

这是第一行。  
这是强制换行后的第二行。

### 1.3 强调

- **粗体**：`**粗体**`
- *斜体*：`*斜体*`
- ***粗斜体***：`***粗斜体***`
- ~~删除线~~：`~~删除线~~`
- ==高亮==：`==高亮==`
- `行内代码`：反引号
- H~2~O：`H~2~O` 下标
- x^2^：`x^2^` 上标
- Emoji：`:smile:` :smile:、`:rocket:` :rocket:

### 1.4 列表

无序列表：

- 苹果
- 香蕉
- 橙子

有序列表：

1. 打开文件
2. 编辑内容
3. 保存文件

嵌套列表：

- 前端
  - HTML
  - CSS
  - JavaScript
- 后端
  - C++
  - Python

### 1.5 链接

- 外部链接：[OpenCode](https://opencode.ai)
- 页内链接：[跳到 Mermaid 图](#8-mermaid-图)
- 自动链接：https://example.com

### 1.6 图片

图片语法如下。相对路径会按当前 Markdown 文件所在目录解析：

```markdown
![替代文字](images/example.png)
![远程图片](https://example.com/image.png)
```

### 1.7 引用

> 这是一段引用。
>
> 引用里也可以使用 **粗体**、`代码` 和列表：
>
> - 第一项
> - 第二项

### 1.8 代码

行内代码：`const value = 42;`

围栏代码块可以指定语言，预览中会显示语言标签、行号和复制按钮：

```cpp
#include <iostream>

int main() {
    std::cout << "Hello, Markdown!" << std::endl;
    return 0;
}
```

```json
{
  "name": "mTools",
  "markdown": true,
  "features": ["preview", "math", "mermaid"]
}
```

```bash
cmake --build build
```

### 1.9 分隔线

---

## 2. GFM 扩展

### 2.1 表格

| 功能 | 状态 | 说明 |
| :--- | :---: | ---: |
| 实时预览 | 支持 | WebView2 |
| 代码高亮 | 支持 | highlight.js |
| 任务列表 | 支持 | 可勾选回写 |
| 数学公式 | 支持 | MathJax |
| Mermaid | 支持 | 暗色主题 |

### 2.2 任务列表

- [x] 支持 GFM 任务列表
- [x] 勾选后回写源码
- [ ] 你可以点击这个复选框试试
- [x] 支持在引用块中使用

> - [x] 引用块里的任务
> - [ ] 也可以勾选

### 2.3 删除线与自动链接

~~这段文字带删除线。~~

访问 https://example.com 会自动变成链接。

## 3. 扩展语法

### 3.1 脚注

Markdown 适合写技术文档[^why]，也适合记录日常笔记[^note]。

[^why]: 因为它纯文本、可版本控制、渲染结果稳定。
[^note]: 脚注会自动收集到页面底部。

### 3.2 定义列表

Markdown
: 一种轻量级标记语言。

Mermaid
: 用文本描述流程图、时序图等图表。

### 3.3 缩写

The HTML specification is maintained by the W3C.

*[HTML]: HyperText Markup Language
*[W3C]: World Wide Web Consortium

### 3.4 更多行内语法

- 高亮：==重点内容==
- 上标：E = mc^2^
- 下标：H~2~O
- Emoji：:tada: :fire: :100:

## 4. 数学公式

行内公式：$E = mc^2$，以及 $\sqrt{a^2 + b^2}$。

块级公式：

$$
\int_{-\infty}^{\infty} e^{-x^2} \, dx = \sqrt{\pi}
$$

$$
\begin{aligned}
f(x) &= (x + 1)^2 \\
     &= x^2 + 2x + 1
\end{aligned}
$$

矩阵：

$$
\begin{bmatrix}
1 & 2 \\
3 & 4
\end{bmatrix}
\begin{bmatrix}
x \\
y
\end{bmatrix}
=
\begin{bmatrix}
5 \\
6
\end{bmatrix}
$$

## 5. 流程图

```mermaid
graph TD
    A[打开 Markdown] --> B{有未保存修改?}
    B -->|是| C[提示保存]
    B -->|否| D[切换模式]
    C --> D
    D --> E[渲染预览]
    E --> F[阅读 / 编辑]
```

时序图：

```mermaid
sequenceDiagram
    participant U as 用户
    participant M as mTools
    participant P as 预览
    U->>M: 输入 Markdown
    M->>P: 180ms 防抖后渲染
    P-->>U: 实时预览
```

## 6. GitHub 提示块

> [!NOTE]
> 这是一条 NOTE 提示，适合补充说明。

> [!TIP]
> 这是一条 TIP 提示，适合给出建议。

> [!IMPORTANT]
> 这是一条 IMPORTANT 提示，适合强调关键信息。

> [!WARNING]
> 这是一条 WARNING 提示，适合提醒风险。

> [!CAUTION]
> 这是一条 CAUTION 提示，适合标注危险操作。

容器写法：

::: tip 自定义标题
容器语法也支持，标题可以自己写。
:::

::: warning
容器里同样可以使用 **Markdown**、列表和代码。
:::

## 7. 内嵌 HTML

Markdown 支持一部分安全的 HTML：

<details>
<summary>点击展开更多内容</summary>

这里是 `<details>` 内部的内容，支持 **Markdown**、`代码` 和列表。

- 第一项
- 第二项

</details>

也可以使用 `<kbd>` 表示按键：<kbd>Ctrl</kbd> + <kbd>S</kbd> 保存。

> 出于安全考虑，`script`、`iframe`、`form`、`style` 等标签会被过滤。

## 8. Mermaid 图

上面的流程图和时序图已经演示了 Mermaid。你还可以画状态图：

```mermaid
stateDiagram-v2
    [*] --> 编辑
    编辑 --> 预览: 输入
    预览 --> 阅读: 切换
    阅读 --> 编辑: 返回
    编辑 --> [*]: 关闭
```

## 9. 标题锚点与目录

- 在任意位置单独写一行 `[TOC]`，预览会自动生成目录。
- 标题会自动生成锚点，可以使用 `[文字](#标题-id)` 跳转。
- 点击预览中的页内链接会在当前页面滚动，不会打开新窗口。

## 10. 工具功能

### 10.1 文件

- 新建：`Ctrl+N`
- 打开：`Ctrl+O`
- 保存：`Ctrl+S`
- 另存为：`Ctrl+Shift+S`
- 直接把 `.md` 文件拖进编辑器也可以打开
- “更多 → 最近文件”可以快速打开最近 10 个文档

### 10.2 编辑与阅读

- `Ctrl+E` 切换编辑/阅读模式
- 阅读模式下预览会自动占满内容区域
- 编辑器和预览默认双向同步滚动
- “更多 → 同步滚动”可以关闭同步

### 10.3 查找与替换

- `Ctrl+F` 查找
- `Ctrl+H` 替换
- `F3` 下一个，`Shift+F3` 上一个
- `Esc` 关闭查找栏
- 所有匹配项会在编辑器中高亮

### 10.4 导出与打印

- 导出 HTML：`Ctrl+Shift+E`
- 导出 PDF：`Ctrl+Shift+D`
- 打印：`Ctrl+P`
- 导出的 HTML 会保留目录、数学公式、Mermaid 图和代码高亮

### 10.5 代码块

- 预览中的代码块带语言标签和行号
- 点击“复制”按钮可以复制代码
- 打印和 PDF 会隐藏复制按钮

### 10.6 任务列表

- 预览中的复选框可以直接点击
- 勾选结果会立即写回左侧源码
- 支持 Front Matter 偏移和引用块中的任务列表

### 10.7 本地图片与链接

- 打开真实文件后，相对图片会按文件目录解析
- 相对 `.md` 链接会在当前 Markdown 工具中打开
- 其他本地文件会交给系统默认程序
- 外部 `http(s)` 链接仍由系统浏览器打开

### 10.8 自动保存与恢复

- “更多 → 自动保存”可以开启自动保存，默认关闭
- 停止输入约 1.5 秒后保存已有路径的文件
- 编辑中的内容会定期写入草稿文件
- 如果应用异常退出，下次启动会提示恢复草稿
- 默认按钮是“恢复”，按 `Esc` 则丢弃

### 10.9 阅读设置

“更多 → 阅读设置”支持：

- 浅色预览
- 预览字号 12 / 14 / 16 / 18 / 20 px
- 阅读宽度 760 / 860 / 940 / 1100 / 全宽

### 10.10 Front Matter

文件开头的 YAML Front Matter 会在预览中隐藏：

```markdown
---
title: 文档标题
author: 作者
---
```

## 11. 快捷键速查

| 快捷键 | 功能 |
| :--- | :--- |
| `Ctrl+N` | 新建 |
| `Ctrl+O` | 打开 |
| `Ctrl+S` | 保存 |
| `Ctrl+Shift+S` | 另存为 |
| `Ctrl+E` | 编辑 / 阅读模式 |
| `Ctrl+F` | 查找 |
| `Ctrl+H` | 替换 |
| `F3` | 下一个匹配 |
| `Shift+F3` | 上一个匹配 |
| `Esc` | 关闭查找栏 |
| `Ctrl+Shift+E` | 导出 HTML |
| `Ctrl+Shift+D` | 导出 PDF |
| `Ctrl+P` | 打印 |

## 12. 注意事项

1. 数学公式推荐使用 `$...$` 和 `$$...$$`。
2. Markdown 内嵌 HTML 会经过安全过滤，不是所有标签都能用。
3. 任务列表勾选会修改当前文档，注意保存。
4. 导出的 HTML 默认引用原 Markdown 目录下的本地图片。
5. 草稿恢复目前保留最近一份未保存内容。

---

希望这份教程能帮你快速上手。现在可以试着修改上面的任意内容，右侧预览会实时更新。
