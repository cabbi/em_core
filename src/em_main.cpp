#include "em_defs.h"

#ifdef  ESP_PLATFORM
// This enables the Arduino style setup() and loop() application 

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include <stdlib.h>

extern void setup();
extern void loop();

void vLoopTask(void *pvParameters) {
    setup();
    while (true) {
        loop();           
        vTaskDelay(1); 
    }
}

extern "C" {
    #ifndef EM_MAIN_TASK_STACK_SIZE
        #define EM_MAIN_TASK_STACK_SIZE 8192    
    #endif        
    void app_main(void) {
    #ifdef EM_MULTICORE
        BaseType_t res = xTaskCreatePinnedToCore(
            vLoopTask,
            "main_loop_task",
            EM_MAIN_TASK_STACK_SIZE,
            nullptr,
            1, // Priority 1
            nullptr,
            static_cast<BaseType_t>(EmCoreId::coreUserTask)
        );
        if (res != pdPASS) {
            // Without the main loop task the application can not run at all:
            // log and abort (i.e. reboot) instead of silently doing nothing.
            ESP_LOGE("em_main", "Failed to create main loop task (stack %d bytes)",
                     static_cast<int>(EM_MAIN_TASK_STACK_SIZE));
            abort();
        }
    #else
        vLoopTask(nullptr);
    #endif
    }
}      

#endif