#pragma once

#include <IPAddress.h>

class PingClass {
public:
    bool ping(IPAddress addr, uint8_t tries = 1) {
        (void)addr;
        (void)tries;
        return false;
    }
};

static PingClass Ping;
