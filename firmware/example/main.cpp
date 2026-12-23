#include "../installer/bench_uart.h"
#include "../installer/update_slots.h"

int main() {
    daisy::DaisySeed seed;
    seed.Init();
    daisy::UartHandler serial;
    if (!initBenchUart(serial)) {
        for (;;) {
            __WFI();
        }
    }

#ifdef HANG_AT_STARTUP
    sendLine(serial, "APP TEST HANG " BUILD_LABEL "\n");
    for (;;) {
        __WFI();
    }
#endif

    if (!update::confirmTrialBoot(seed.qspi)) {
        sendLine(serial, "APP CONFIRM ERROR\n");
        for (;;) {
            __WFI();
        }
    }

    seed.SetLed(true);
    sendLine(serial, "APP READY " BUILD_LABEL "\n");
    echoBytes(serial);
}
