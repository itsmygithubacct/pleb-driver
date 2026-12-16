#ifndef PD_TUNE_H
#define PD_TUNE_H
#include "pcmmix_bank.h"

bool tune_init(pcmmix_bank *bank);
void tune_volume(unsigned volume, bool race);
void tune_generate(float *dst, size_t frames, void *user);
#endif
