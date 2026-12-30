//
// Created by Chen Tong on 2026/1/31.
// 专门用于长文本分页计算的业务工具类
//

#ifndef TEXTSPLITTER_H
#define TEXTSPLITTER_H

#include <string>
#include <string_view>
#include <vector>
#include "LFEngine.h" // 需要引用引擎以获取当前渲染后端
#include "text/LFFont.h"

/**
 * 分页配置参数
 */
struct SplitConfig {
    float width;            // 内容区域宽度 (px)
    float height;           // 内容区域高度 (px)
    float fontSize;         // 字体大小 (px)
    float lineHeight = 1.6f;// 行高倍数 (默认 1.6 倍)
    std::string fontFamily = kLFDefaultFontFamily; // 字体名称
};

/**
 * 单页切分结果
 * startOffset/endOffset 均为相对于整本内容起始位置的字节偏移
 */
struct SplitPage {
    std::string text;
    size_t startOffset = 0;
    size_t endOffset = 0;
};

struct SplitBatchResult {
    std::vector<SplitPage> pages;
    size_t consumedBytes = 0;
};

struct SplitIterator {
    const char* basePos = nullptr;
    const char* currentPos;
    const char* endPos;
    bool isFinished = false;
};

class TextSplitter {
public:
    /**
     * 核心分页算法
     * 将长字符串切割成适合屏幕显示的页面列表
     *
     * @param fullText 整本书或整章的内容
     * @param config   排版配置
     * @return std::vector<SplitPage> 每一页的文本内容和偏移信息
     */
    static std::vector<SplitPage> split(const std::string& fullText, const SplitConfig& config);

    /**
     * 单步分片切分
     * @param iter 迭代器，保存当前切分进度
     * @param batchSize 本次迭代切出的最大页数
     * @return 本次切出的页面列表
     */
    static std::vector<SplitPage> splitStep(SplitIterator& iter,
                                            const SplitConfig& config,
                                            int batchSize = 10);

    /**
     * 从部分文本中提取已经确认页尾的页面
     * @param text 从 baseOffset 开始的连续文本窗口
     * @param endOfContent 窗口末尾是否为书籍真实末尾
     */
    static SplitBatchResult splitAvailable(std::string_view text,
                                           size_t baseOffset,
                                           const SplitConfig& config,
                                           int maxPages,
                                           bool endOfContent);

    /**
     * 以窗口末尾为页面边界向前组页
     * @param text 从规范行边界开始、末尾位于已知页边界的文本窗口
     */
    static std::vector<SplitPage> splitBackward(std::string_view text,
                                                size_t baseOffset,
                                                const SplitConfig& config,
                                                int maxPages);

private:
    // 禁止实例化，纯工具类
    TextSplitter() = default;
};

#endif //TEXTSPLITTER_H
