#include "engine.h"
#include "bench_uart.h"
#include "update_slots.h"

static daisy::DaisySeed seed;
static daisy::Switch foot, rotary[4];
static daisy::GPIO status, leds[4];
static volatile uint32_t goodBlocks = 0;
static Engine engine;
static Controls knobs;
static int requested = 0;
static bool active = false;

static void audio(AudioHandle::InputBuffer in, AudioHandle::OutputBuffer out, size_t n) {
    int selected = -1, count = 0;
    for (int i=0;i<4;++i) {
        rotary[i].Debounce();
        if (rotary[i].Pressed()) { selected=i; ++count; }
    }
    if (count==1) requested=selected;
    foot.Debounce();
    if (foot.FallingEdge()) active=!active;
    auto read = [](int i,float last) {
        return last + .12f*(seed.adc.GetFloat(i)-last);
    };
    knobs = {read(0,knobs.input),read(1,knobs.output),read(2,knobs.bass),
             read(3,knobs.mid),read(4,knobs.treble),read(5,knobs.gate)};
    engine.process(in,out,n,knobs,requested,active);
    status.Write(active && !engine.fault);
    for(int i=0;i<4;++i) leds[i].Write(i==engine.position);
    if (!engine.fault && n==48 && goodBlocks<1000) ++goodBlocks;
}

int main() {
    seed.Init();
    daisy::UartHandler uart;
    if (!initBenchUart(uart)) for (;;) __WFI();
    seed.SetAudioBlockSize(48);
    seed.SetAudioSampleRate(daisy::SaiHandle::Config::SampleRate::SAI_48KHZ);
    InitDsp(seed.AudioSampleRate());
    const daisy::Pin pots[] = {daisy::seed::A0,daisy::seed::A1,daisy::seed::A2,
                               daisy::seed::A3,daisy::seed::A4,daisy::seed::A5};
    daisy::AdcChannelConfig cfg[6];
    for (int i=0;i<6;++i) cfg[i].InitSingle(pots[i]);
    seed.adc.Init(cfg,6);
    foot.Init(seed.GetPin(23));
    status.Init(seed.GetPin(28),daisy::GPIO::Mode::OUTPUT);
    for (int i=0;i<4;++i) {
        rotary[i].Init(seed.GetPin(1+i));
        leds[i].Init(seed.GetPin(24+i),daisy::GPIO::Mode::OUTPUT);
    }
    seed.adc.Start();
    daisy::System::Delay(10);
    knobs={seed.adc.GetFloat(0),seed.adc.GetFloat(1),seed.adc.GetFloat(2),
           seed.adc.GetFloat(3),seed.adc.GetFloat(4),seed.adc.GetFloat(5)};
    seed.StartAudio(audio);
    const uint32_t start = daisy::System::GetNow();
    while(goodBlocks<64 && daisy::System::GetNow()-start<250) daisy::System::Delay(1);
    if (goodBlocks<64 || !update::confirmTrialBoot(seed.qspi)) {
        sendLine(uart,"APP ERROR NitroTron3 startup\n");
        for (;;) __WFI();
    }
    sendLine(uart,"APP READY NitroTron3 T3K Bass\n");
    for (;;) {
        daisy::System::Delay(10);
        tracker.Update();
    }
}
