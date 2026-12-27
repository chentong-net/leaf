//
// Component lab demo app.
//

#ifndef COMPONENTLAB_H
#define COMPONENTLAB_H

#include "LFEngine.h"

class ComponentLab {
public:
    static std::shared_ptr<ComponentLab> create();

    LFNode::Ptr start();
};

#endif // COMPONENTLAB_H
