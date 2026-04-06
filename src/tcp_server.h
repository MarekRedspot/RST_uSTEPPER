#ifndef TCP_SERVER_H
#define TCP_SERVER_H

#include <Arduino.h>
#include <NativeEthernet.h>
#include "config.h"
#include "motion.h"
#include "homing.h"

void tcpServerInit();
void tcpServerHandle();

#endif
