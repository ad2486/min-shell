#ifndef INPUT_H
#define INPUT_H
#include <stdbool.h>

void input_init(bool interactive);
const char *input_read(void);
#endif
