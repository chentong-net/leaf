//
// Created by Chen Tong on 2026/2/15.
//

#ifndef LEAF_LFAPPLAUNCH_H
#define LEAF_LFAPPLAUNCH_H

#include "view/base/LFNode.h"

void initializeAppFromCommandLine(int argc, char** argv);
LFNode::Ptr createAppRoot();

#endif // LEAF_LFAPPLAUNCH_H
