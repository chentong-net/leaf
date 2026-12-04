//
// Created by Chen Tong on 2026/2/15.
//

#ifndef LEAF_LFAPPLAUNCH_H
#define LEAF_LFAPPLAUNCH_H

#include "view/base/LFNode.h"

#if defined(LEAF_PLATFORM_MACOS) || defined(LEAF_PLATFORM_IOS)
__attribute__((weak, noinline))
#endif
inline void cmdArgs(int, char**) {
}
LFNode::Ptr createAppRoot();

#endif // LEAF_LFAPPLAUNCH_H
