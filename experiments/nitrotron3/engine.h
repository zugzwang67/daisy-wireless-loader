#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#ifdef HOST_RENDER
#define DSY_SDRAM_BSS
struct AudioHandle {
    using InputBuffer = const float* const*;
    using OutputBuffer = float**;
};
#else
#include "daisy_seed.h"
using daisy::AudioHandle;
#endif

struct ModePresetData {
    float knobs[6];
    uint8_t sw1, sw2;
};
static ModePresetData settings;
#include "generated/dsp.inc"

struct Controls {
    float input, output, bass, mid, treble, gate;
};

static void setVoice(int pos, const Controls& k) {
    // K6 is always the Gate pot. The Output pot stays a master level.
    switch (pos) {
        case 0: // Bordun, saw with direct tracking. Fine tune fixed at zero cents.
            settings = {{k.mid,k.bass,.5f,k.treble,k.input,k.gate},0,2};
            break;
        case 1: // Sprawl, glitch texture and harmonic cloud. Center the pitch scan.
            settings = {{.5f,k.bass,k.mid,k.treble,k.input,k.gate},1,1};
            break;
        default: // Schism, octave/fuzz + ladder or tracked synth + Grendel.
            settings = {{k.bass,k.mid,k.treble,k.input,.5f,k.gate},
                        uint8_t(pos==2 ? 1 : 2),uint8_t(pos==2 ? 0 : 1)};
    }
    // Compensate for the upstream Hothouse-specific knob calibration.
    for (auto& value:settings.knobs)
        value = KNOB_MIN + value*(KNOB_MAX-KNOB_MIN);
}

struct Engine {
    int position = 0;
    float level = 0, blend = 0;
    bool fault = false;
    void process(AudioHandle::InputBuffer in, AudioHandle::OutputBuffer out,
                 size_t n, const Controls& knobs, int requested, bool active) {
        // Fade through dry before changing the processor. Keep dry bypass
        // under the master volume, even at startup.
        if (blend == 0) position = requested;
        setVoice(position, knobs);
        if (position==0) ProcessDrone(in,out,n);
        else if (position==1) ProcessGranular(in,out,n);
        else ProcessFreqShift(in,out,n);
        const float step = 1.f/384.f;
        for (size_t i=0;i<n;++i) {
            const float fx = out[0][i];
            uint32_t bits;
            std::memcpy(&bits,&fx,sizeof(bits));
            if ((bits & 0x7f800000u)==0x7f800000u) fault=true;
            blend = active && position==requested && !fault
                   ? std::min(1.f,blend+step) : std::max(0.f,blend-step);
            level += .005f * (knobs.output-level);
            const float dry = in[0][i];
            // Tame occasional peaks before the master, leaving the dry path alone.
            const float magnitude = fabsf(fx);
            const float over = magnitude - .68f;
            const float limited = magnitude <= .68f ? fx :
                copysignf(.68f + .27f * (over / (.27f + over)), fx);
            const float sample = fault ? dry : dry + blend*(limited-dry);
            out[0][i] = out[1][i] = std::max(-.96f,std::min(.96f,level*sample));
        }
    }
};
