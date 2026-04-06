#ifndef HTTP_SERVER_H
#define HTTP_SERVER_H

#include <Arduino.h>
#include <NativeEthernet.h>
#include "config.h"
#include "motion.h"
#include "homing.h"

void httpServerInit();
void httpServerHandle();

#endif
