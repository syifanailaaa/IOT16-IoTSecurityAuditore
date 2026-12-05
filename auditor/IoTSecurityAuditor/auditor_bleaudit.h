// auditor_bleaudit.h Audit BLE (I6 privasi, I7 GATT tanpa enkripsi)
#pragma once
#include "auditor_types.h"

void auditBle(); // scan + evaluasi perangkat BLE target, kirim temuan I6 & I7
void bleDiscover(); // scan BLE PASIF hanya daftar perangkat ke Discovery (tanpa audit)
