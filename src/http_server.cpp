#include "http_server.h"
#include "web_panel.h"

static EthernetServer httpServer(80);

void httpServerInit() {
    httpServer.begin();
    Serial.println("[HTTP] Server started on port 80");
}

// Simple HTTP request parser
struct HttpRequest {
    char method[8];
    char path[64];
    char body[512];
    int contentLength;
};

static bool parseRequest(EthernetClient& client, HttpRequest& req) {
    memset(&req, 0, sizeof(req));

    // Read request line
    char line[256];
    int lineIdx = 0;
    unsigned long timeout = millis() + 2000;

    while (client.connected() && millis() < timeout) {
        if (client.available()) {
            char c = client.read();
            if (c == '\n') break;
            if (c != '\r' && lineIdx < (int)sizeof(line) - 1) {
                line[lineIdx++] = c;
            }
        }
    }
    line[lineIdx] = '\0';

    // Parse "METHOD /path HTTP/1.x"
    char* space1 = strchr(line, ' ');
    if (!space1) return false;
    int methodLen = space1 - line;
    if (methodLen >= (int)sizeof(req.method)) methodLen = sizeof(req.method) - 1;
    strncpy(req.method, line, methodLen);
    req.method[methodLen] = '\0';

    char* pathStart = space1 + 1;
    char* space2 = strchr(pathStart, ' ');
    if (!space2) return false;
    int pathLen = space2 - pathStart;
    if (pathLen >= (int)sizeof(req.path)) pathLen = sizeof(req.path) - 1;
    strncpy(req.path, pathStart, pathLen);
    req.path[pathLen] = '\0';

    // Read headers, find Content-Length
    req.contentLength = 0;
    while (client.connected() && millis() < timeout) {
        lineIdx = 0;
        while (client.connected() && millis() < timeout) {
            if (client.available()) {
                char c = client.read();
                if (c == '\n') break;
                if (c != '\r' && lineIdx < (int)sizeof(line) - 1) {
                    line[lineIdx++] = c;
                }
            }
        }
        line[lineIdx] = '\0';

        if (lineIdx == 0) break; // Empty line = end of headers

        if (strncasecmp(line, "Content-Length:", 15) == 0) {
            req.contentLength = atoi(line + 15);
        }
    }

    // Read body
    if (req.contentLength > 0) {
        int toRead = req.contentLength;
        if (toRead >= (int)sizeof(req.body)) toRead = sizeof(req.body) - 1;
        int bodyIdx = 0;
        while (bodyIdx < toRead && client.connected() && millis() < timeout) {
            if (client.available()) {
                req.body[bodyIdx++] = client.read();
            }
        }
        req.body[bodyIdx] = '\0';
    }

    return true;
}

static void sendHeaders(EthernetClient& client, int code, const char* contentType, int contentLength) {
    client.print("HTTP/1.1 ");
    client.print(code);
    switch (code) {
        case 200: client.println(" OK"); break;
        case 400: client.println(" Bad Request"); break;
        case 409: client.println(" Conflict"); break;
        default:  client.println(" Error"); break;
    }
    client.print("Content-Type: ");
    client.println(contentType);
    client.println("Connection: close");
    client.println("Access-Control-Allow-Origin: *");
    if (contentLength >= 0) {
        client.print("Content-Length: ");
        client.println(contentLength);
    }
    client.println();
}

static void sendJson(EthernetClient& client, int code, const char* json) {
    sendHeaders(client, code, "application/json", strlen(json));
    client.print(json);
}

// Simple JSON value extractor (no external lib needed)
static bool jsonGetFloat(const char* json, const char* key, float& out) {
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    const char* pos = strstr(json, search);
    if (!pos) return false;
    pos = strchr(pos + strlen(search), ':');
    if (!pos) return false;
    pos++;
    while (*pos == ' ') pos++;
    out = atof(pos);
    return true;
}

static bool jsonGetInt(const char* json, const char* key, int& out) {
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    const char* pos = strstr(json, search);
    if (!pos) return false;
    pos = strchr(pos + strlen(search), ':');
    if (!pos) return false;
    pos++;
    while (*pos == ' ') pos++;
    out = atoi(pos);
    return true;
}

static bool jsonGetBool(const char* json, const char* key, bool& out) {
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    const char* pos = strstr(json, search);
    if (!pos) return false;
    pos = strchr(pos + strlen(search), ':');
    if (!pos) return false;
    pos++;
    while (*pos == ' ') pos++;
    out = (strncmp(pos, "true", 4) == 0);
    return true;
}

static void handleApiStatus(EthernetClient& client) {
    char buf[128];
    snprintf(buf, sizeof(buf),
             "{\"pos\":%.4f,\"status\":\"%s\",\"speed\":%.2f}",
             motionGetPositionMm(),
             motionGetStatus() == MOTION_IDLE ? "IDLE" : "MOVING",
             motionGetCurrentSpeedMmS());
    sendJson(client, 200, buf);
}

static void handleApiSettingsGet(EthernetClient& client) {
    char buf[512];
    snprintf(buf, sizeof(buf),
             "{\"stepsPerMm\":%.2f,\"maxSpeedMmS\":%.2f,\"accelerationMmS2\":%.2f,"
             "\"homingSpeedMmS\":%.2f,\"invertDir\":%s,"
             "\"stepPin\":%d,\"dirPin\":%d,\"enablePin\":%d,"
             "\"limitSwitchPin\":%d,\"limitSwitchNC\":%s,"
             "\"ip\":\"%d.%d.%d.%d\",\"gateway\":\"%d.%d.%d.%d\","
             "\"subnet\":\"%d.%d.%d.%d\","
             "\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\"}",
             settings.stepsPerMm, settings.maxSpeedMmS, settings.accelerationMmS2,
             settings.homingSpeedMmS, settings.invertDir ? "true" : "false",
             settings.stepPin, settings.dirPin, (int)settings.enablePin,
             (int)settings.limitSwitchPin, settings.limitSwitchNC ? "true" : "false",
             settings.ip[0], settings.ip[1], settings.ip[2], settings.ip[3],
             settings.gateway[0], settings.gateway[1], settings.gateway[2], settings.gateway[3],
             settings.subnet[0], settings.subnet[1], settings.subnet[2], settings.subnet[3],
             settings.mac[0], settings.mac[1], settings.mac[2],
             settings.mac[3], settings.mac[4], settings.mac[5]);
    sendJson(client, 200, buf);
}

static void handleApiSettingsPost(EthernetClient& client, const char* body) {
    if (motionGetStatus() == MOTION_MOVING) {
        sendJson(client, 409, "{\"ok\":false,\"error\":\"busy\"}");
        return;
    }

    float f;
    int i;
    bool b;
    bool needsRestart = false;

    if (jsonGetFloat(body, "stepsPerMm", f)) settings.stepsPerMm = f;
    if (jsonGetFloat(body, "maxSpeedMmS", f)) settings.maxSpeedMmS = f;
    if (jsonGetFloat(body, "accelerationMmS2", f)) settings.accelerationMmS2 = f;
    if (jsonGetFloat(body, "homingSpeedMmS", f)) settings.homingSpeedMmS = f;
    if (jsonGetBool(body, "invertDir", b)) settings.invertDir = b;
    if (jsonGetBool(body, "limitSwitchNC", b)) settings.limitSwitchNC = b;

    if (jsonGetInt(body, "stepPin", i)) settings.stepPin = (uint8_t)i;
    if (jsonGetInt(body, "dirPin", i)) settings.dirPin = (uint8_t)i;
    if (jsonGetInt(body, "enablePin", i)) settings.enablePin = (int8_t)i;
    if (jsonGetInt(body, "limitSwitchPin", i)) settings.limitSwitchPin = (int8_t)i;

    // Parse IP addresses
    int ip[4];
    const char* ipStr = strstr(body, "\"ip\"");
    if (ipStr) {
        ipStr = strchr(ipStr, ':');
        if (ipStr) {
            ipStr = strchr(ipStr, '"');
            if (ipStr && sscanf(ipStr + 1, "%d.%d.%d.%d", &ip[0], &ip[1], &ip[2], &ip[3]) == 4) {
                for (int j = 0; j < 4; j++) {
                    if (settings.ip[j] != (uint8_t)ip[j]) needsRestart = true;
                    settings.ip[j] = (uint8_t)ip[j];
                }
            }
        }
    }

    const char* gwStr = strstr(body, "\"gateway\"");
    if (gwStr) {
        gwStr = strchr(gwStr, ':');
        if (gwStr) {
            gwStr = strchr(gwStr, '"');
            if (gwStr && sscanf(gwStr + 1, "%d.%d.%d.%d", &ip[0], &ip[1], &ip[2], &ip[3]) == 4) {
                for (int j = 0; j < 4; j++) settings.gateway[j] = (uint8_t)ip[j];
            }
        }
    }

    const char* snStr = strstr(body, "\"subnet\"");
    if (snStr) {
        snStr = strchr(snStr, ':');
        if (snStr) {
            snStr = strchr(snStr, '"');
            if (snStr && sscanf(snStr + 1, "%d.%d.%d.%d", &ip[0], &ip[1], &ip[2], &ip[3]) == 4) {
                for (int j = 0; j < 4; j++) settings.subnet[j] = (uint8_t)ip[j];
            }
        }
    }

    motionUpdatePins();

    if (configSave()) {
        char resp[64];
        snprintf(resp, sizeof(resp), "{\"ok\":true,\"needsRestart\":%s}", needsRestart ? "true" : "false");
        sendJson(client, 200, resp);
        Serial.println("[HTTP] Settings saved");
    } else {
        sendJson(client, 200, "{\"ok\":false,\"error\":\"eeprom_write_failed\"}");
        Serial.println("[HTTP] ERROR: EEPROM write failed");
    }
}

static void handleApiMove(EthernetClient& client, const char* body) {
    if (motionGetStatus() == MOTION_MOVING) {
        sendJson(client, 409, "{\"ok\":false,\"error\":\"busy\"}");
        return;
    }

    float val;
    if (jsonGetFloat(body, "relative", val)) {
        motionStartRelative(val);
        sendJson(client, 200, "{\"ok\":true}");
    } else if (jsonGetFloat(body, "absolute", val)) {
        motionStartAbsolute(val);
        sendJson(client, 200, "{\"ok\":true}");
    } else {
        sendJson(client, 400, "{\"ok\":false,\"error\":\"invalid_request\"}");
    }
}

static void handleApiStop(EthernetClient& client) {
    motionStop();
    sendJson(client, 200, "{\"ok\":true}");
}

static void handleApiZero(EthernetClient& client) {
    motionSetZero();
    sendJson(client, 200, "{\"ok\":true}");
}

static void handleApiHome(EthernetClient& client) {
    if (motionGetStatus() == MOTION_MOVING) {
        sendJson(client, 409, "{\"ok\":false,\"error\":\"busy\"}");
        return;
    }
    if (!homingAvailable()) {
        sendJson(client, 400, "{\"ok\":false,\"error\":\"no_limit_switch\"}");
        return;
    }
    homingStart();
    sendJson(client, 200, "{\"ok\":true}");
}

void httpServerHandle() {
    EthernetClient client = httpServer.available();
    if (!client) return;

    HttpRequest req;
    if (!parseRequest(client, req)) {
        client.stop();
        return;
    }

    Serial.print("[HTTP] ");
    Serial.print(req.method);
    Serial.print(" ");
    Serial.println(req.path);

    // Handle CORS preflight
    if (strcmp(req.method, "OPTIONS") == 0) {
        client.println("HTTP/1.1 204 No Content");
        client.println("Access-Control-Allow-Origin: *");
        client.println("Access-Control-Allow-Methods: GET, POST, OPTIONS");
        client.println("Access-Control-Allow-Headers: Content-Type");
        client.println("Connection: close");
        client.println();
        client.stop();
        return;
    }

    if (strcmp(req.path, "/") == 0 && strcmp(req.method, "GET") == 0) {
        sendHeaders(client, 200, "text/html", strlen_P(WEB_PANEL_HTML));
        // Send PROGMEM string in chunks
        const char* ptr = WEB_PANEL_HTML;
        int remaining = strlen_P(WEB_PANEL_HTML);
        char chunk[512];
        while (remaining > 0) {
            int toSend = remaining > (int)sizeof(chunk) ? (int)sizeof(chunk) : remaining;
            memcpy_P(chunk, ptr, toSend);
            client.write(chunk, toSend);
            ptr += toSend;
            remaining -= toSend;
        }
    } else if (strcmp(req.path, "/api/status") == 0 && strcmp(req.method, "GET") == 0) {
        handleApiStatus(client);
    } else if (strcmp(req.path, "/api/settings") == 0 && strcmp(req.method, "GET") == 0) {
        handleApiSettingsGet(client);
    } else if (strcmp(req.path, "/api/settings") == 0 && strcmp(req.method, "POST") == 0) {
        handleApiSettingsPost(client, req.body);
    } else if (strcmp(req.path, "/api/move") == 0 && strcmp(req.method, "POST") == 0) {
        handleApiMove(client, req.body);
    } else if (strcmp(req.path, "/api/stop") == 0 && strcmp(req.method, "POST") == 0) {
        handleApiStop(client);
    } else if (strcmp(req.path, "/api/zero") == 0 && strcmp(req.method, "POST") == 0) {
        handleApiZero(client);
    } else if (strcmp(req.path, "/api/home") == 0 && strcmp(req.method, "POST") == 0) {
        handleApiHome(client);
    } else {
        sendJson(client, 400, "{\"error\":\"not_found\"}");
    }

    client.stop();
}
