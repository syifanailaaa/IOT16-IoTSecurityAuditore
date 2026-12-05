// auditor_cloud.h MQTT publish laporan audit + terima perintah remote
#pragma once
#include "auditor_types.h"

void taskCloudPublisher(void* pv); // jaga koneksi, kirim report, proses command
void cloudPublishReport(); // susun JSON laporan & publish ke Node-RED
bool cloudConnected();
