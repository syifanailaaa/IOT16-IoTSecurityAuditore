// auditor_io.h Tombol (ISR), Software Timer, Power Management
#pragma once
#include "auditor_types.h"

void ioInit(); // pin tombol + attach ISR + buat timer
void taskButtonHandler(void* pv); // proses tombol Mode/Mute (Start lewat semaphore)
void startScanTimeout(uint32_t ms); // mulai xScanTimeoutTimer (one-shot) untuk satu fase
void stopScanTimeout();
void kickIdleTimer(); // reset xIdleSleepTimer (one-shot 60s)
void enterLightSleep(); // Modul 8 light sleep + wakeup tombol Start
