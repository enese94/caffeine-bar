#include "app.h"

namespace Power {

bool SetAwake(bool enable) {
    const EXECUTION_STATE flags = enable
        ? (ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED)
        : ES_CONTINUOUS;
    return SetThreadExecutionState(flags) != 0;
}

} // namespace Power
