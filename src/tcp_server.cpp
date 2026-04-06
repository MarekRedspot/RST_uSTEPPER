#include "tcp_server.h"

static EthernetServer tcpServer(5000);
static EthernetClient tcpClient;
static bool waitingForMove = false;
static bool waitingForHoming = false;
static char cmdBuffer[128];
static int cmdIndex = 0;

void tcpServerInit() {
    tcpServer.begin();
    Serial.println("[TCP] Server started on port 5000");
}

static void sendResponse(const char* msg) {
    if (tcpClient.connected()) {
        tcpClient.println(msg);
    }
    Serial.print("[TCP] TX: ");
    Serial.println(msg);
}

static void processCommand(const char* cmd) {
    Serial.print("[TCP] RX: ");
    Serial.println(cmd);

    // Emergency stop
    if (cmd[0] == '!' && cmd[1] == '\0') {
        motionEmergencyStop();
        char buf[32];
        snprintf(buf, sizeof(buf), "STOPPED %.4f", motionGetPositionMm());
        sendResponse(buf);
        waitingForMove = false;
        waitingForHoming = false;
        return;
    }

    // Status query
    if (cmd[0] == '?' && cmd[1] == '\0') {
        char buf[48];
        snprintf(buf, sizeof(buf), "POS %.4f %s",
                 motionGetPositionMm(),
                 motionGetStatus() == MOTION_IDLE ? "IDLE" : "MOVING");
        sendResponse(buf);
        return;
    }

    // Soft stop
    if (cmd[0] == 'S' && cmd[1] == '\0') {
        motionStop();
        // Wait for deceleration in main loop, but respond immediately
        char buf[32];
        snprintf(buf, sizeof(buf), "STOPPED %.4f", motionGetPositionMm());
        sendResponse(buf);
        waitingForMove = false;
        waitingForHoming = false;
        return;
    }

    // Zero
    if (strcmp(cmd, "ZERO") == 0) {
        motionSetZero();
        sendResponse("ZEROED");
        return;
    }

    // Homing
    if (cmd[0] == 'H' && cmd[1] == '\0') {
        if (motionGetStatus() == MOTION_MOVING) {
            sendResponse("ERR BUSY");
            return;
        }
        if (!homingAvailable()) {
            sendResponse("ERR NO_LIMIT_SWITCH");
            return;
        }
        homingStart();
        waitingForHoming = true;
        waitingForMove = false;
        return;
    }

    // Absolute move: GA <mm>
    if (cmd[0] == 'G' && cmd[1] == 'A' && cmd[2] == ' ') {
        if (motionGetStatus() == MOTION_MOVING) {
            sendResponse("ERR BUSY");
            return;
        }
        float target = atof(cmd + 3);
        if (motionStartAbsolute(target)) {
            waitingForMove = true;
        } else {
            sendResponse("ERR BUSY");
        }
        return;
    }

    // Relative move: G <mm>
    if (cmd[0] == 'G' && cmd[1] == ' ') {
        if (motionGetStatus() == MOTION_MOVING) {
            sendResponse("ERR BUSY");
            return;
        }
        float distance = atof(cmd + 2);
        if (motionStartRelative(distance)) {
            waitingForMove = true;
        } else {
            sendResponse("ERR BUSY");
        }
        return;
    }

    sendResponse("ERR UNKNOWN_CMD");
}

void tcpServerHandle() {
    // Accept new client (disconnect old if any)
    EthernetClient newClient = tcpServer.accept();
    if (newClient) {
        if (tcpClient.connected()) {
            Serial.println("[TCP] Disconnecting old client");
            tcpClient.stop();
        }
        tcpClient = newClient;
        cmdIndex = 0;
        waitingForMove = false;
        waitingForHoming = false;
        Serial.println("[TCP] New client connected");
    }

    if (!tcpClient.connected()) {
        tcpClient.stop();
        waitingForMove = false;
        waitingForHoming = false;
        return;
    }

    // Check if movement completed (blocking response for G/GA)
    if (waitingForMove && motionCheckComplete()) {
        char buf[32];
        snprintf(buf, sizeof(buf), "OK %.4f", motionGetPositionMm());
        sendResponse(buf);
        waitingForMove = false;
    }

    // Check if homing completed
    if (waitingForHoming && !homingInProgress()) {
        HomingResult result = homingGetResult();
        if (result == HOMING_OK) {
            char buf[32];
            snprintf(buf, sizeof(buf), "OK %.4f", motionGetPositionMm());
            sendResponse(buf);
        } else {
            sendResponse("ERR HOMING_FAIL");
        }
        waitingForHoming = false;
    }

    // Read incoming data
    while (tcpClient.available()) {
        char c = tcpClient.read();
        if (c == '\n' || c == '\r') {
            if (cmdIndex > 0) {
                cmdBuffer[cmdIndex] = '\0';
                processCommand(cmdBuffer);
                cmdIndex = 0;
            }
        } else if (cmdIndex < (int)sizeof(cmdBuffer) - 1) {
            cmdBuffer[cmdIndex++] = c;
        }
    }
}
