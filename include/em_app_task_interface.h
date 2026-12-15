#ifndef __EM_APP_TASK_INTERFACE__H_
#define __EM_APP_TASK_INTERFACE__H_

#include "em_defs.h"

#if defined(EM_MULTITHREAD) 

#include "em_task.h"
#include "em_app_interface.h"

// Starts (or resumes) an interfaces task.
// NOTE: a 'pausing' task (e.g. a pause that timed out) can only be resumed once
//       it is paused, so wait for it (up to 5 seconds).
template<class TaskT>
inline bool emStartInterfaceTask_(TaskT& task) {
    EmTimeout timeout(EmDuration(0, 0, 5));
    while (task.status() == EmTaskStatus::pausing && timeout.isNotExpired()) {
        vTaskDelay(1);
    }
    return task.start();
}

// Stops an interfaces task, killing it only as last resort (i.e. task not
// stopping within 5 seconds) since killing might leave locked mutexes.
template<class TaskT>
inline void emStopInterfaceTask_(TaskT& task) {
    task.stop(EmDuration(0, 0, 5));
    if (!task.isStopped()) {
        task.kill();
    }
}

// This interface runs in its own task/thread.
//
// Assign your own interface and 'EmAppTaskInterface' instance to your 
// application interfaces list.
// By setting 'runSetupOnTask' to true, the owned interface 'setup' 
// method will be called within the task context. 
class EmAppTaskInterface: public EmAppInterface {
public:
    /// @brief Interface constructor
    /// @param name The interface name
    /// @param taskInterface The interface to run within the task 
    /// @param runSetupOnTask Whether to run the setup method within the task context
    /// @param taskCoreId The core ID on which the task will run
    /// @param blockedTimeout The timeout when to consider this interface blocked if not exiting the loop function in time.
    /// @param logLevel The log level of this interface
    EmAppTaskInterface(const char* name, 
                       EmAppInterface& taskInterface,
                       bool runSetupOnTask,
                       EmCoreId taskCoreId = EmCoreId::coreUserTask,
                       const EmDuration& blockedTimeout = EmDuration(0, 1, 0), 
                       EmLogLevel logLevel=EmLogLevel::global) : 
        EmAppTaskInterface(name, taskInterface, runSetupOnTask, 
                           taskCoreId, 8192, 1, blockedTimeout, logLevel) {}

    /// @brief  Interface constructor
    /// @param name The interface name 
    /// @param taskInterface The interface to run within the task 
    /// @param runSetupOnTask Whether to run the setup method within the task context
    /// @param taskCoreId The core ID on which the task will run
    /// @param taskStackSize The stack size of the task
    /// @param taskPriority The priority of the task
    /// @param blockedTimeout The timeout when to consider this interface blocked if not exiting the loop function in time
    /// @param logLevel The log level of this interface
    EmAppTaskInterface(const char* name,
                       EmAppInterface& taskInterface,
                       bool runSetupOnTask,
                       EmCoreId taskCoreId,
                       uint16_t taskStackSize,
                       uint8_t taskPriority,   
                       const EmDuration& blockedTimeout = EmDuration(0, 1, 0), 
                       EmLogLevel logLevel=EmLogLevel::global) : 
       EmAppInterface(name, blockedTimeout, logLevel),
       m_task(this, EmAppTaskInterface::loop_, 
               taskCoreId,
               taskStackSize,
               taskPriority,
               name),
       m_taskInterface(taskInterface),
       m_runSetupOnTask(runSetupOnTask),
       m_taskOperationResult(EmIntOperationResult::canContinue) {}

    /// @brief Interface constructor
    /// @param name The interface name
    /// @param taskInterface The interface to run within the task 
    /// @param appInterfaces Add this instance to the application interfaces 
    /// @param runSetupOnTask Whether to run the setup method within the task context
    /// @param taskCoreId The core ID on which the task will run
    /// @param blockedTimeout The timeout when to consider this interface blocked if not exiting the loop function in time.
    /// @param logLevel The log level of this interface
    EmAppTaskInterface(const char* name,
                       EmAppInterface& taskInterface,
                       bool runSetupOnTask,  
                       EmAppInterfaces& appInterfaces,
                       EmCoreId taskCoreId = EmCoreId::coreUserTask,
                       const EmDuration& blockedTimeout = EmDuration(0, 1, 0), 
                       EmLogLevel logLevel=EmLogLevel::global) : 
        EmAppTaskInterface(name, taskInterface, runSetupOnTask, 
                           taskCoreId, blockedTimeout, logLevel) {
        appInterfaces.appendUnowned(*this);
    }

    /// @brief Interface constructor     
    /// @param name The interface name
    /// @param taskInterface The interface to run within the task 
    /// @param runSetupOnTask Whether to run the setup method within the task context
    /// @param appInterfaces Add this instance to the application interfaces 
    /// @param taskCoreId The core ID on which the task will run
    /// @param taskStackSize The stack size of the task
    /// @param taskPriority The priority of the task
    /// @param blockedTimeout The timeout when to consider this interface blocked if not exiting the loop function in time
    /// @param logLevel The log level of this interface
    EmAppTaskInterface(const char* name,
                       EmAppInterface& taskInterface,
                       bool runSetupOnTask,  
                       EmAppInterfaces& appInterfaces,
                       EmCoreId taskCoreId,
                       uint16_t taskStackSize,
                       uint8_t taskPriority,   
                       const EmDuration& blockedTimeout = EmDuration(0, 1, 0), 
                       EmLogLevel logLevel=EmLogLevel::global) : 
        EmAppTaskInterface(name, taskInterface, runSetupOnTask, 
                           taskCoreId, taskStackSize, taskPriority, 
                           blockedTimeout, logLevel) {
        appInterfaces.appendUnowned(*this);
    }   

    virtual ~EmAppTaskInterface() {
        emStopInterfaceTask_(m_task);
    }

    virtual const char* name() const {
        return m_taskInterface.name();
    }

    // The task interface is blocked if its 'setup' or 'loop' is not returning in time
    virtual bool isBlocked() const {
        return m_taskInterface.isBlocked();
    }

    // Setup teh task interfaces
    virtual EmIntOperationResult setup() {
        bool failed = false;
        EmIntOperationResult res = EmIntOperationResult::canContinue;
        // Forget any previous result (e.g. the 'restartApp' that restarted the app)
        m_taskOperationResult.store(EmIntOperationResult::canContinue);
        if (!m_runSetupOnTask) {
            res = m_taskInterface.loopStep_(failed);
            if (!failed && res != EmIntOperationResult::canContinue) {
                // Setup requested to stop/restart: do not start the task
                return res;
            }
            res = setFailure(res, failed);
        }
        if (!failed) {
            // Starting (or resuming) the background task if setup was not requested or successful
            emStartInterfaceTask_(m_task);
        }
        return res;
    }

    // Real loop of each task interface is performed in the task.
    // Application calls this loop only to check the overall operation result.
    virtual EmIntOperationResult loop() { 
        return m_taskOperationResult; 
    }

    // Called if interface needs to stop for one of the following reasons
    // 'EmIntOperationResult::stopInterface', 'EmIntOperationResult::restartApp' or 'EmIntOperationResult::stopApp'
    virtual void onStop(EmIntOperationResult reason) {
        // Wait the task interface to exit its current 'loop' call (i.e. it is not
        // stopped while running in the task)
        m_task.pause(EmDuration(0, 0, 5));
        m_taskInterface.onStop(reason);
        // On restart the task interface 'setup' must be called again
        m_taskInterface.setInitialized(false);
    }

protected:
    static EmTaskFuncRes loop_(EmAppTaskInterface* self) {
        bool failed = false;
        // NOTE: run the OWNED interface (the 'self->loopStep_' would just call this
        //       wrapper 'loop', returning the last result without running anything!)
        EmIntOperationResult res = self->m_taskInterface.loopStep_(failed);
        self->m_taskOperationResult = res;
        return res == EmIntOperationResult::canContinue ? 
                        EmTaskFuncRes::continueTask : EmTaskFuncRes::pauseTask;
    }

    // Member vars
    EmTask<EmAppTaskInterface> m_task;
    EmAppInterface& m_taskInterface;
    const bool m_runSetupOnTask;
    std::atomic<EmIntOperationResult> m_taskOperationResult;
};

// This interface runs in its own task/thread and can contain more interfaces running within the same task. 
//
// Assign your own interfaces and 'EmAppTaskInterface' instance to your 
// application interfaces list.
// By setting 'runSetupOnTask' to true, the owned interfaces 'setup' 
// method will be called within the task context. 
class EmAppTaskInterfaces: public EmAppInterface, 
                           public EmAppInterfaces {
public:

    /// @brief Interface constructor
    /// @param name The interface name
    /// @param runSetupOnTask Whether to run the setup method within the task context
    /// @param coreId The core ID on which the task will run
    /// @param blockedTimeout The timeout when to consider this interface blocked if not exiting the loop function in time
    /// @param logLevel The log level of this interface
    EmAppTaskInterfaces(const char* name,
                        bool runSetupOnTask = false,
                        EmCoreId coreId = EmCoreId::coreUserTask,
                        const EmDuration& blockedTimeout = EmDuration(0, 1, 0), 
                        EmLogLevel logLevel=EmLogLevel::global) : 
        EmAppTaskInterfaces(name, runSetupOnTask, coreId, 8192, 1, blockedTimeout, logLevel) {}

    /// @brief Interface constructor
    /// @param name The interface name
    /// @param runSetupOnTask Whether to run the setup method within the task context
    /// @param coreId The core ID on which the task will run
    /// @param taskStackSize The stack size of the task
    /// @param taskPriority The priority of the task
    /// @param blockedTimeout The timeout when to consider this interface blocked if not exiting the loop function in time
    /// @param logLevel The log level of this interface                            
    EmAppTaskInterfaces(const char* name,
                        bool runSetupOnTask,
                        EmCoreId taskCoreId,
                        uint16_t taskStackSize,
                        uint8_t taskPriority,   
                        const EmDuration& blockedTimeout = EmDuration(0, 1, 0), 
                        EmLogLevel logLevel=EmLogLevel::global) : 
        EmAppInterface(name, blockedTimeout, logLevel),
        EmAppInterfaces(),
        m_task(this, EmAppTaskInterfaces::loop_, 
               taskCoreId,
               taskStackSize,
               taskPriority,
               name),
        m_runSetupOnTask(runSetupOnTask),
        m_taskOperationResult(EmIntOperationResult::canContinue) {}

    /// @brief Interface constructor  
    /// @param name The interface name 
    /// @param runSetupOnTask Whether to run the setup method within the task context
    /// @param appInterfaces Add this instance to the application interfaces
    /// @param coreId The core ID on which the task will run
    /// @param blockedTimeout The timeout when to consider this interface blocked if not exiting the loop function in time
    /// @param logLevel The log level of this interface
    EmAppTaskInterfaces(const char* name,
                        bool runSetupOnTask,
                        EmAppInterfaces& appInterfaces,
                        EmCoreId coreId = EmCoreId::coreUserTask,
                        const EmDuration& blockedTimeout = EmDuration(0, 1, 0), 
                        EmLogLevel logLevel=EmLogLevel::global) : 
        EmAppTaskInterfaces(name, runSetupOnTask, appInterfaces, 
                            coreId, 8192, 1, blockedTimeout, logLevel) {}

    /// @brief Interface constructor     
    /// @param name The interface name
    /// @param runSetupOnTask Whether to run the setup method within the task context
    /// @param appInterfaces Add this instance to the application interfaces
    /// @param coreId The core ID on which the task will run
    /// @param taskStackSize The stack size of the task
    /// @param taskPriority The priority of the task
    /// @param blockedTimeout The timeout when to consider this interface blocked if not exiting the loop function in time
    /// @param logLevel The log level of this interface
    EmAppTaskInterfaces(const char* name,
                        bool runSetupOnTask,
                        EmAppInterfaces& appInterfaces,
                        EmCoreId taskCoreId,
                        uint16_t taskStackSize,
                        uint8_t taskPriority,   
                        const EmDuration& blockedTimeout = EmDuration(0, 1, 0), 
                        EmLogLevel logLevel=EmLogLevel::global) : 
        EmAppTaskInterfaces(name, runSetupOnTask, taskCoreId, taskStackSize, 
                            taskPriority, blockedTimeout, logLevel) {
        // As documented: this instance is added to the application interfaces
        appInterfaces.appendUnowned(*this); 
    }

    virtual ~EmAppTaskInterfaces() {
        // The task must not use the interfaces lists anymore
        emStopInterfaceTask_(m_task);
        EmMutexLock lock(m_runningLock);
        m_runningInterfaces.clear();
        clear();
    }

    // Add an interface to the task
    // NOTE: interfaces added after 'setup' will run after next app restart.
    virtual void addInterface(EmAppInterface& interface) {
        appendUnowned(interface);
    }

    // Add multiple interfaces to the task using a variable argument list. 
    // NOTE: last argument MUST be a nullptr.
    virtual void addInterfaces(EmAppInterface* interface, ...) {
        va_list args;
        va_start(args, interface);
        vextend(false, interface, args);
        va_end(args);
    }

    // True if any running task interface is not returning in time from its 'setup' or 'loop'
    virtual bool isBlocked() const {
        EmMutexLock lock(m_runningLock);
        for (const EmAppInterface& interface : m_runningInterfaces) {
            if (interface.isBlocked()) {
                return true;
            }
        }
        return false;
    }

    virtual EmIntOperationResult setup() {
        EmIntOperationResult res = EmIntOperationResult::canContinue;
        {
            EmMutexLock lock(m_runningLock);
            m_runningInterfaces.set(*this, false);
        }
        // Forget any previous result (e.g. the 'restartApp' that restarted the app)
        m_taskOperationResult.store(EmIntOperationResult::canContinue);
        if (!m_runSetupOnTask) {
            // Setup by calling the task loop function the first time
            loop_(this);
            res = m_taskOperationResult;
        } 
        // Starting (or resuming) the background task in any case, even if some interfaces failed setup
        emStartInterfaceTask_(m_task);
        return res;
    }

    // Real loop of each task interface is performed in the task.
    // Application calls this loop only to check the overall operation result.
    virtual EmIntOperationResult loop() { 
        return m_taskOperationResult; 
    }

    // Called if interface needs to stop for one of the following reasons
    // 'EmIntOperationResult::stopInterface', 'EmIntOperationResult::restartApp' or 'EmIntOperationResult::stopApp'
    virtual void onStop(EmIntOperationResult reason) { 
        // Stop all running task interfaces
        // NOTE: the lock waits for the task to complete its current loop over the interfaces
        EmMutexLock lock(m_runningLock);
        m_runningInterfaces.forEach<EmIntOperationResult>(
            [](EmAppInterface& interface, bool, bool, EmIntOperationResult* pReason) -> EmIterResult {
                interface.onStop(*pReason);
                // On restart the interface 'setup' must be called again
                interface.setInitialized(false);
                return EmIterResult::removeMoveNext;
            }, &reason);
    }

protected:
    static EmTaskFuncRes loop_(EmAppTaskInterfaces* self) {
        EmIntOperationResult opRes = EmIntOperationResult::canContinue;
        {
            // Loop each running task interface
            EmMutexLock lock(self->m_runningLock);
            self->m_runningInterfaces.forEach<EmIntOperationResult>(
                [](EmAppInterface& interface, bool, bool, EmIntOperationResult* pOpRes) -> EmIterResult {
                    bool failed = false;
                    EmIntOperationResult res = interface.loopStep_(failed);
                    tDelay(1, true); // Signal the task watchdog to avoid device reboot
                    if (res == EmIntOperationResult::stopInterface) {
                        // Only this interface stops (i.e. not the whole task interfaces)
                        interface.onStop(res);
                        interface.setInitialized(false);
                        return EmIterResult::removeMoveNext;
                    } else if (res != EmIntOperationResult::canContinue) {
                        // Restart or stop the app
                        *pOpRes = res;
                        return failed ? EmIterResult::stopFailed : EmIterResult::stopSucceed;
                    }
                    return EmIterResult::moveNext;
                }, &opRes);
        }
        self->m_taskOperationResult.store(opRes);
        tDelay(1, true); // Signal the task watchdog to avoid device reboot
        return opRes == EmIntOperationResult::canContinue ? 
                        EmTaskFuncRes::continueTask : EmTaskFuncRes::pauseTask;
    }

    // Member vars
    EmTask<EmAppTaskInterfaces> m_task;
    bool m_runSetupOnTask;
    // Guards 'm_runningInterfaces' (used by both the task and the application)
    mutable EmMutex m_runningLock;
    EmAppInterfaces m_runningInterfaces;
    std::atomic<EmIntOperationResult> m_taskOperationResult;
};

#endif // EM_MULTITHREAD
#endif // __EM_APP_TASK_INTERFACE__H_
