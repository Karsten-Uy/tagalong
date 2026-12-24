/*

Main orchestrator file, should only be for connecting apps and setup, no
real logic should be here

*/

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static TaskHandle_t worker_handle;

static void worker_task(void *arg)
{
    while (1) 
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);  // sleep until notified
        printf("worker on core %d\n", (int)xPortGetCoreID());
    }
}

static void timer_task(void *arg) {
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(500));           // sleep 500 ms
        xTaskNotifyGive(worker_handle);           // wake the worker
    }
}

void app_main(void) {                             // ESP-IDF starts here
    //                      function     name      stack arg   prio handle          core
    xTaskCreatePinnedToCore(worker_task, "worker", 4096, NULL, 5,   &worker_handle, 0);
    xTaskCreatePinnedToCore(timer_task,  "timer",  4096, NULL, 10,  NULL,           1);
}
