#ifndef PD_CHECKS_H
#define PD_CHECKS_H

int input_test(void);
int selftest(unsigned seed, unsigned ticks);
int render_test(unsigned seed, unsigned w, unsigned h);
int benchmark(unsigned w, unsigned h, unsigned frames);
#endif
