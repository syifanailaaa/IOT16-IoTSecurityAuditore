// auditor_coordinator.h Orkestrasi fase audit (Core 1)
#pragma once
#include "auditor_types.h"

extern TaskHandle_t hWiFiAudit; // task pekerja audit jaringan (Core 0)
extern TaskHandle_t hBleAudit; // task pekerja audit BLE (Core 0)
extern TaskHandle_t hCoordinator; // task koordinator (Core 1)

void taskAuditCoordinator(void* pv);
void taskWiFiNetAudit(void* pv);
void taskBLEAudit(void* pv);
