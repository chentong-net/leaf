//
// Created by Chen Tong on 2026/2/2.
//

#ifndef APP_H
#define APP_H

#include "LFEngine.h"

class ReaderApp {
public:
    static std::shared_ptr<ReaderApp> create();

    /**
     * 启动应用，构建 UI 树
     * @return 返回书架页面
     */
    LFNode::Ptr start();
};

#endif // APP_H
