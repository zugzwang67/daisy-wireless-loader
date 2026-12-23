#pragma once

#include "daisy_seed.h"
#include <cstring>

inline bool initBenchUart(daisy::UartHandler& serial) {
    daisy::UartHandler::Config config;
    config.periph = daisy::UartHandler::Config::Peripheral::USART_1;
    config.pin_config.tx = daisy::seed::D13;
    config.pin_config.rx = daisy::seed::D14;
    config.mode = daisy::UartHandler::Config::Mode::TX_RX;
    config.baudrate = 115200;
    config.parity = daisy::UartHandler::Config::Parity::NONE;
    config.stopbits = daisy::UartHandler::Config::StopBits::BITS_1;
    config.wordlength = daisy::UartHandler::Config::WordLength::BITS_8;
    return serial.Init(config) == daisy::UartHandler::Result::OK;
}

inline void sendLine(daisy::UartHandler& serial, const char* line) {
    serial.BlockingTransmit(reinterpret_cast<uint8_t*>(const_cast<char*>(line)),
                            std::strlen(line), 50);
}

[[noreturn]] inline void echoBytes(daisy::UartHandler& serial) {
    uint8_t byte;
    for (;;) {
        if (serial.BlockingReceive(&byte, 1, 100) == daisy::UartHandler::Result::OK) {
            serial.BlockingTransmit(&byte, 1, 10);
        }
    }
}
