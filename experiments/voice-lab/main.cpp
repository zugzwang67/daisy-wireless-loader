#include "voice.h"
#include "bench_uart.h"
#include "update_slots.h"

static daisy::DaisySeed seed;
static daisy::Switch foot, rotary[4];
static daisy::GPIO status, leds[4];
static voice::Voice engine;
static voice::Knobs knobs;
static volatile uint32_t goodBlocks = 0;
static volatile bool badBlock = false;
static int requested = 0;
static bool active = false;

static void audio(daisy::AudioHandle::InputBuffer in,
                  daisy::AudioHandle::OutputBuffer out, size_t n) {
    if (n != voice::block) {
        badBlock = true;
        for (size_t i=0; i<n; ++i) out[0][i] = out[1][i] = 0;
        return;
    }
    int selected = 0, count = 0;
    for (int i=0; i<4; ++i) {
        rotary[i].Debounce();
        if (rotary[i].Pressed()) { selected=i; ++count; }
    }
    if (count==1) requested=selected;
    foot.Debounce();
    static bool meter = false;
    if (foot.TimeHeldMs() >= 500.f) meter = true;
    if (foot.FallingEdge()) {
        if (!meter) active = !active;
        meter = false;
    }
    auto read = [](int i,float last) {
        return last + .09f*(seed.adc.GetFloat(i)-last);
    };
    knobs = {read(0,knobs.input),read(1,knobs.output),read(2,knobs.bass),
             read(3,knobs.mid),read(4,knobs.treble),read(5,knobs.gate)};
    engine.process(in[0],out[0],knobs,requested,active);
    for (size_t i=0; i<n; ++i) out[1][i] = out[0][i];
    if (engine.fault) badBlock=true;
    status.Write(engine.overload ? ((daisy::System::GetNow()/65)&1) : (active && !badBlock));
    for(int i=0; i<4; ++i) leds[i].Write(meter ? i<engine.bars() : i==engine.mode);
    if (!badBlock && goodBlocks<1000) ++goodBlocks;
}

int main() {
    seed.Init();
    daisy::UartHandler uart;
    if (!initBenchUart(uart)) for (;;) __WFI();
    seed.SetAudioBlockSize(voice::block);
    seed.SetAudioSampleRate(daisy::SaiHandle::Config::SampleRate::SAI_48KHZ);
    engine.init();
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
    while(goodBlocks<128 && !badBlock && daisy::System::GetNow()-start<210)
        daisy::System::Delay(1);
    if (badBlock || goodBlocks<128 || !update::confirmTrialBoot(seed.qspi)) {
        sendLine(uart,"APP ERROR Voice Lab startup\n");
        for (;;) __WFI();
    }
    sendLine(uart,"APP READY Voice Lab v1\n");
    for (;;) __WFI();
}
