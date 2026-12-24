#pragma once

#include "perf_fix_api.h"

const char* GetPerfFixLoaderLabel();
void StartPerfFixInitThread();
int32_t StartPerfFixWithExternalConfig(const PerfFixExternalConfig* cfg);
int32_t UpdatePerfFixRuntimeConfig(const PerfFixExternalConfig* cfg);
int32_t ShutdownPerfFix();
