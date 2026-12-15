#include <string.h>
#include "em_app_interface.h"

// Returns true if 'flag' and 'msg' match the current status flag and message
// (NOTE: 'msg' nullptr is the same as an empty message).
static bool isSameStatus_(bool flag, bool currFlag, const char* msg, const char* currMsg) {
    if (msg == nullptr) {
        msg = "";
    }
    return flag == currFlag && 0 == strcmp(msg, currMsg);
}

void EmAppInterface::setWarning(bool value, const char* msg)
{
    // Any change? (avoid log same stuff many times)
    if (isSameStatus_(value, getStatusFlag_(EmInterfaceStatusFlag::hasWarning), msg, m_warningMsg)) {
        return;
    }
    // Set new status
    setStatusFlag_(EmInterfaceStatusFlag::hasWarning, value); 
    memset(m_warningMsg, 0, sizeof(m_warningMsg));
    if (msg != nullptr) {
        strncpy(m_warningMsg, msg, MAX_INTERFACE_MSG_LEN); 
    }
}
    
void EmAppInterface::setError(bool value, const char* msg) 
{
    // Any change? (avoid log same stuff many times)
    if (isSameStatus_(value, getStatusFlag_(EmInterfaceStatusFlag::hasError), msg, m_errorMsg)) {
        return;
    }
    // Set new status
    setStatusFlag_(EmInterfaceStatusFlag::hasError, value); 
    memset(m_errorMsg, 0, sizeof(m_errorMsg));
    if (msg != nullptr) {
        strncpy(m_errorMsg, msg, MAX_INTERFACE_MSG_LEN); 
    }
}
