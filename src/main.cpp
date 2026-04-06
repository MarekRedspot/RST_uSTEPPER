#include <Arduino.h>
#include <NativeEthernet.h>
#include <EEPROM.h>

#include "config.h"
#include "motion.h"
#include "homing.h"
#include "tcp_server.h"
#include "http_server.h"

void setup() {
    Serial.begin(115200);
    delay(1000);
    Serial.println("=== Stepper Controller v1.0 ===");

    // Load configuration from EEPROM
    configLoad();

    Serial.print("[INIT] IP: ");
    Serial.print(settings.ip[0]); Serial.print(".");
    Serial.print(settings.ip[1]); Serial.print(".");
    Serial.print(settings.ip[2]); Serial.print(".");
    Serial.println(settings.ip[3]);

    // Initialize Ethernet
    IPAddress ip(settings.ip[0], settings.ip[1], settings.ip[2], settings.ip[3]);
    IPAddress gateway(settings.gateway[0], settings.gateway[1], settings.gateway[2], settings.gateway[3]);
    IPAddress subnet(settings.subnet[0], settings.subnet[1], settings.subnet[2], settings.subnet[3]);
    uint8_t mac[] = {
        settings.mac[0], settings.mac[1], settings.mac[2],
        settings.mac[3], settings.mac[4], settings.mac[5]
    };

    Ethernet.begin(mac, ip, gateway, gateway, subnet);

    // Check link
    if (Ethernet.linkStatus() == LinkOFF) {
        Serial.println("[INIT] WARNING: Ethernet cable not connected");
    } else {
        Serial.println("[INIT] Ethernet link OK");
    }

    Serial.print("[INIT] Assigned IP: ");
    Serial.println(Ethernet.localIP());

    // Initialize motion
    motionInit();
    Serial.print("[INIT] Pins STEP=");
    Serial.print(settings.stepPin);
    Serial.print(" DIR=");
    Serial.print(settings.dirPin);
    Serial.print(" ENA=");
    Serial.println((int)settings.enablePin);

    // Initialize servers
    tcpServerInit();
    httpServerInit();

    Serial.println("[INIT] Ready");
}

void loop() {
    // 1. Check if movement completed (for TCP blocking responses)
    //    (handled inside tcpServerHandle)

    // 2. Update homing state machine
    homingUpdate();

    // 3. Handle TCP commands
    tcpServerHandle();

    // 4. Handle HTTP requests
    httpServerHandle();
}
