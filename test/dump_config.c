// Writes a config blob made by the firmware's own C code, with some non-default values, for the web page tests (tools/webtest.sh).
#include <stdio.h>
#include <string.h>
#include "config.h"
int main(void){ tdk_config_t c; tdk_config_default(&c); strcpy(c.device_name,"jsxcheck"); c.keymap[1][3].type=TDK_ACT_KEY; c.keymap[1][3].param=0x0205; c.analog[2].target=1; c.analog[2].axis=4; c.analog[2].in_max=3000; c.layout.cols=3; c.layout.rows=4; c.layout.pos[9].col=1; c.layout.pos[9].row=2; strcpy(c.pins[4].name,"Vol"); c.pins[4].role=4; tdk_config_finalize(&c); fwrite(&c,1,sizeof c,stdout); return 0; }
