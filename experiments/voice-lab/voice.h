#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace voice {
constexpr float rate = 48000.f;
constexpr float pi = 3.14159265f;
constexpr int block = 48;
struct Knobs { float input, output, bass, mid, treble, gate; };

inline float clip(float x, float lim) {
    return std::max(-lim, std::min(x, lim));
}
// Preserve ordinary speech levels and round over peaks before master volume.
inline float limit(float x) {
    const float over = std::fabs(x) - .60f;
    if (over <= 0.f) return x;
    return std::copysign(.60f + .30f * over / (.30f + over), x);
}
inline bool finiteSample(float x) {
    uint32_t bits;
    std::memcpy(&bits, &x, sizeof(bits));
    return (bits & 0x7f800000u) != 0x7f800000u;
}

struct Filter {
    float z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
};
struct Band {
    Filter analysis, detail, synthesis;
    float b, a1, a2, env, comp, air;
    void init(float hz) {
        // Matched constant-peak bandpasses, roughly 1/3 octave apart.
        const float w = 2.f*pi*hz/rate, alpha = sinf(w)/(2.f*3.5f);
        b = alpha/(1.f+alpha);
        a1 = 2.f*cosf(w)/(1.f+alpha);
        a2 = (alpha-1.f)/(1.f+alpha);
        comp = sqrtf(1000.f/hz);
        air = hz > 3200.f ? 1.f : (hz > 1800.f ? .5f : 0.f);
        reset();
    }
    void reset() { env = 0; analysis.reset(); detail.reset(); synthesis.reset(); }
    float bp(Filter& s, float x) const {
        float y = b*x + s.z1;
        s.z1 = s.z2 + a1*y;
        s.z2 = a2*y - b*x;
        return y;
    }
    float run(float x, float carrier, float release) {
        float mag = fabsf(bp(detail, bp(analysis, x)));
        env += (mag > env ? .011f : release)*(mag-env);
        return env * bp(synthesis, carrier);
    }
};

class Voice {
    static constexpr int bands = 18;
    static constexpr unsigned mask = 8191;
    Band bank[bands];
    float line[mask+1] = {};
    unsigned head = 0, filled = 0;
    uint32_t random = 73193;
    float phase = 0, shiftPhase = 0;
    float dc = 0, lo = 0, hi = 0, tone = 0, voiceLevel = 0;
    bool wasActive = false;
    float wet = 0, level = 0, pre = 1;
    float pitchRatio = 1, shiftDepth = 0, slope = .5f;
    float carrierStep = 0, release = 0, lowCoef = 0, highCoef = 0;
    float hiss() {
        random ^= random << 13; random ^= random >> 17; random ^= random << 5;
        return float(random >> 8) * (1.f/8388608.f) - 1.f;
    }
    void push(float x) {
        head = (head+1)&mask;
        line[head] = x;
        if (filled <= mask) ++filled;
    }
    float tap(unsigned d) const {
        return d < filled ? line[(head-d)&mask] : 0.f;
    }
    float at(float d) const {
        unsigned n = unsigned(d);
        float f = d-float(n);
        return tap(n)*(1.f-f) + tap(n+1)*f;
    }
    void select(int next) {
        // Invalidate old audio in O(1) so an earlier utterance cannot reappear.
        filled = 0;
        shiftPhase = 0; phase = 0;
        lo = hi = tone = 0;
        for (auto& band : bank) band.reset();
        mode = next;
    }
    void setBlock(const Knobs& k) {
        if (mode < 2) {
            carrierStep = (72.f/rate)*exp2f(2.f*k.bass);
            release = 1.f/(rate*(.012f + .16f*k.mid*k.mid));
        } else if (mode == 2) {
            float shift = k.bass-.5f;
            shift = copysignf(std::max(0.f, fabsf(shift)-.022f)/.478f, shift);
            pitchRatio = exp2f(shift);
            shiftDepth = std::min(1.f, fabsf(shift)*15.f);
            slope = 1.f-expf(-2.f*pi*(900.f+11500.f*k.treble*k.treble)/rate);
        } else {
            lowCoef = 1.f-expf(-2.f*pi*(200.f+1050.f*k.bass)/rate);
            highCoef = 1.f-expf(-2.f*pi*(4200.f-1800.f*k.bass)/rate);
        }
    }
    float vocode(float x, const Knobs& k) {
        // Internal single saw or noise carrier. Envelopes suppress both at rest.
        phase += carrierStep;
        if (phase >= 1.f) phase -= 1.f;
        float saw = 2.f*phase-1.f;
        float noise = hiss(), y = 0;
        for (auto& band : bank) {
            const float breath = band.air*k.treble;
            float carrier = mode == 0 ? (1.f-breath)*saw + breath*noise : noise;
            float gain = mode == 0 ? 4.2f + 3.f*band.air : 3.6f*band.comp;
            if (mode == 1) gain *= (1.4f-k.bass) + band.air*(2.f*k.bass-.8f);
            y += gain*band.run(x, carrier, release);
        }
        // A high-passed speech path restores consonants, never an open noise source.
        lo += .36f*(x-lo);
        return y + k.treble*(x-lo);
    }
    float shift(float x, const Knobs& k) {
        push(x);
        // Two variable-delay taps crossfade at the wrap of each read head.
        constexpr float window = 1824.f;
        shiftPhase += (1.f-pitchRatio)/window;
        if (shiftPhase >= 1.f) shiftPhase -= 1.f;
        if (shiftPhase < 0.f) shiftPhase += 1.f;
        float b = shiftPhase + .5f;
        if (b >= 1.f) b -= 1.f;
        float a = 1.f-fabsf(2.f*shiftPhase-1.f);
        a = a*a*(3.f-2.f*a);
        float shifted = a*at(4.f+window*shiftPhase)+(1.f-a)*at(4.f+window*b);
        float y = x + shiftDepth*(shifted-x);
        // Fixed 68 ms slap mixed into the shifted voice.
        y += k.mid*.56f*tap(3264);
        tone += slope*(y-tone);
        return tone;
    }
    float radio(float x, const Knobs& k) {
        lo += lowCoef*(x-lo);
        float z = (2.f+36.f*k.mid*k.mid)*(x-lo);
        z = .37f*z/(1.f+fabsf(z));
        hi += highCoef*(z-hi);
        float delayed = tap(5760-1);
        push(hi+.36f*k.treble*delayed);
        return hi+.65f*k.treble*delayed;
    }
public:
    float meterPeak = 0;
    int bars() const {
        return (meterPeak>.004f)+(meterPeak>.04f)+(meterPeak>.16f)+(meterPeak>.85f);
    }
    int mode = 0;
    int overload = 0;
    bool fault = false;
    void init() {
        float center = 115.f;
        for (auto& band : bank) { band.init(center); center *= 1.283f; }
    }
    void process(const float* in, float* out, const Knobs& k, int next, bool active) {
        // Clear delay memory and filter states before bringing effects back in.
        if (wet == 0.f && (next != mode || (active && !wasActive))) select(next);
        wasActive = active;
        setBlock(k);
        if (overload) --overload;
        meterPeak *= .994f;
        const float gain = exp2f(6.f*k.input);  // 1x to 64x, 8x at noon.
        float target = (active && next == mode) ? k.gate : 0.f;
        for (int i=0; i<block; ++i) {
            float raw = in[i];
            if (!finiteSample(raw)) { raw = 0.f; fault = true; }
            dc += .0091f*(raw-dc); // 70 Hz rumble filter
            pre += .004f*(gain-pre);
            float boosted = (raw-dc)*pre;
            meterPeak = std::max(meterPeak, fabsf(boosted));
            if (fabsf(boosted) > .85f || fabsf(raw) > .95f) overload = 140;
            float x = limit(boosted);
            voiceLevel += (fabsf(x) > voiceLevel ? .01f : .0006f)*(fabsf(x)-voiceLevel);
            float fx = mode < 2 ? vocode(x,k) : mode == 2 ? shift(x,k) : radio(x,k);
            if (mode < 2) fx *= std::min(1.f, 800.f*voiceLevel);
            if (!finiteSample(fx)) fault = true;
            wet += clip(target-wet,1.f/384.f);
            level += .004f*(k.output-level);
            float y = fault ? x : x + wet*(fx-x);
            out[i] = level*limit(y);
        }
    }
};
} // namespace voice
