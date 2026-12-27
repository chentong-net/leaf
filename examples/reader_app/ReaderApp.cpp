//
// Created by Chen Tong on 2026/2/2.
//

#include "ReaderApp.h"
#include "BookshelfPage.h"

std::shared_ptr<ReaderApp> ReaderApp::create() {
    return std::make_shared<ReaderApp>();
}

LFNode::Ptr ReaderApp::start() {
    return BookshelfPage::create();
}
