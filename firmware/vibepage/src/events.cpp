#include "events.h"

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "config.h"

namespace events {

static QueueHandle_t s_queue = nullptr;

void begin()
{
    if (!s_queue) s_queue = xQueueCreate(EVENT_QUEUE_LEN, sizeof(Event));
}

bool post(const Event &ev, uint32_t wait_ms)
{
    if (!s_queue) return false;
    return xQueueSend(s_queue, &ev, pdMS_TO_TICKS(wait_ms)) == pdTRUE;
}

bool wait(Event &ev, uint32_t timeout_ms)
{
    if (!s_queue) return false;
    return xQueueReceive(s_queue, &ev, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

} // namespace events
