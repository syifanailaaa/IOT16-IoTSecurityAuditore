// target_net.h Layanan jaringan SmartNode HTTP API, Telnet, Debug port
#pragma once
#include <Arduino.h>

void taskHttpServer(void* pv); // HTTP API port 80 (I1, I3, I6)
void taskTelnetServer(void* pv); // Telnet port 23 + debug port 8080 (I1, I2)
