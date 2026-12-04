// auditor_score.h Scoring engine OWASP & helper laporan
#pragma once
#include "auditor_types.h"

void   reportReset(); // kosongkan laporan (mulai audit baru)
void   reportApplyFinding(const AuditFinding_t& f); // terapkan 1 temuan ke laporan (thread-safe)
uint8_t reportComputeScore(); // hitung skor akhir dari penalti
const char* riskLabel(uint8_t score); // "SECURE"/"WARNING"/"CRITICAL"
void   reportSnapshot(AuditReport_t& out); // salinan aman untuk UI/cloud
