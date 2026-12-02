//
// Created by Chen Tong on 2026/2/15.
//

#ifndef LEAF_LFAPPLAUNCH_H
#define LEAF_LFAPPLAUNCH_H

#include "view/base/LFNode.h"

#if defined(LEAF_APP_IMPLEMENTS_CMD_ARGS)
void cmdArgs(int argc, char** argv);
#else
inline void cmdArgs(int, char**) {
}
#endif
LFNode::Ptr createAppRoot();

#endif // LEAF_LFAPPLAUNCH_H
