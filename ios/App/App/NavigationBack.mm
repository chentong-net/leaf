#include "LFEngine.h"

extern "C" void LeafPopPage(void) {
    auto navigator = std::dynamic_pointer_cast<LFNavigator>(
            LFEngine::getInstance().getRoot());
    if (navigator) {
        navigator->pop(true);
    }
}
