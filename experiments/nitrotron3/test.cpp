// Numerical probes only. Exercise the same 48-frame path as the Seed3.
#define HOST_RENDER
#include "engine.h"
#include <cassert>
#include <cstdio>

int main() {
    InitDsp(48000);
    Engine engine;
    float mono[48], left[48], right[48];
    const float* in[] = {mono, mono};
    float* out[] = {left, right};
    const Controls settings[] = {
        {.28f,.68f,.35f,.50f,.40f,.62f},
        {.32f,.68f,.61f,.26f,.56f,.74f},
        {.81f,.68f,.39f,.54f,.76f,.64f},
        {.24f,.68f,.51f,.53f,.90f,.76f},
    };
    for (int pos=0; pos<4; ++pos) {
        double energy=0, delta=0;
        for (int block=0; block<4000; ++block) {
            for (int i=0; i<48; ++i)
                mono[i] = .2f*sinf(6.2831853f*82.f*(48*block+i)/48000.f);
            const auto& k = settings[pos];
            engine.process(in,out,48,k,pos,true);
            if (block%10==9) tracker.Update();
            assert(!engine.fault);
            if (block<50) continue;
            assert(engine.position==pos);
            for (int i=0; i<48; ++i) {
                assert(left[i]==right[i] && std::isfinite(left[i]) && fabsf(left[i])<=.96f);
                energy += left[i]*left[i];
                delta += pow(left[i]-mono[i]*k.output,2);
            }
        }
        assert(energy>0.01 && delta>0.01);
        printf("Position %d processed the input and switched correctly.\n",pos+1);
    }
    for (int pos=0; pos<4; ++pos) {
        for (float v : {0.f, .5f, 1.f}) {
            const Controls k{v,.8f,v,v,v,1.f};
            for (int block=0; block<1100; ++block) {
                engine.process(in,out,48,k,pos,block<1000);
                if (block%10==9) tracker.Update();
                assert(!engine.fault);
                if (block>1020)
                    for (int i=0; i<48; ++i) assert(fabsf(left[i]-mono[i]*k.output)<1e-4);
            }
        }
    }
    puts("Knob extremes and return to bypass passed.");
}
