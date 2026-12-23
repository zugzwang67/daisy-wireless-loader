// Numerical DSP tests only. No files or playback.
#include "voice.h"
#include <cassert>
#include <cstdio>
#include <limits>

using namespace voice;
using namespace std;
struct Test {
    Voice dsp;
    float x[block]={}, y[block]={}, peak=0;
    Knobs k{0,1,.5,.5,.5,1};
    Test(){dsp.init();}
    void run(int pos, bool active=true) {
        dsp.process(x,y,k,pos,active);
        assert(!dsp.fault);
        for(float v:y) {
            assert(isfinite(v) && fabsf(v)<=.90001f);
            peak=max(peak,fabsf(v));
        }
    }
    void probe(int time, float hz, float amp) {
        for(int i=0;i<block;i++) x[i]=amp*sinf(2.f*pi*hz*(time*block+i)/rate);
    }
    double power() const {
        double sum=0;
        for(float v:y) sum+=v*v;
        return sum/block;
    }
};
static double response(int mode, float hz, float amp, float bass=.5f) {
    Test t; t.k.bass=bass;
    if(mode==2) t.k.mid=0;
    double sum=0;
    for(int m=0; m<400; ++m) {
        t.probe(m,hz,amp);
        t.run(mode);
        if(m>=200) sum+=t.power();
    }
    return sqrt(sum/200);
}
static void pitch(float knob, float ratio) {
    Test t; t.k.bass=knob; t.k.mid=0;
    // Integer periods in the 38 ms window ensure agreement of both taps.
    float hz=16.f/.038f;
    int crossings=0;
    float last=0;
    for(int i=0;i<1200;i++){
        t.probe(i,hz,.1f);
        t.run(2);
        for(float v:t.y) {
            if(i>=200 && last<0 && v>=0) ++crossings;
            last=v;
        }
    }
    printf("Pitch ratio %.2f, measured %.3f\n",ratio,crossings/hz);
    assert(fabsf(crossings/hz-ratio)<.01f);
}
int main(){
    for(int mode=0;mode<4;++mode){
        Test t, ref;
        for(int i=0;i<500;i++) t.run(mode);
        assert(t.peak==0.f && t.dsp.bars()==0);
        for(int i=0;i<200;i++){
            t.probe(i,617,.1f); ref.probe(i,617,.1f);
            t.run(mode,i<160); ref.run(mode,false);
            if(i>180) assert(!memcmp(t.y,ref.y,sizeof(t.y)));
        }
        assert(t.dsp.mode==mode);
        printf("Mode %d RMS for 0.10 peak probes, 165/410/930/2280/5100 Hz:",mode+1);
        for(float f:{165,410,930,2280,5100}) {
            double rms=response(mode,f,.1f,mode==2?.22f:.5f);
            printf(" %.4f",rms);
            assert(rms>.0005 && rms<.4);
        }
        puts("");
        t.k.gate=1; t.k.input=1; t.k.treble=1;
        for(int i=0;i<600;i++){ t.probe(i,749,.98f); t.run(mode); }
        assert(t.dsp.overload>0 && t.dsp.bars()==4);
        for(float& v:t.x) v=0;
        for(int i=0;i<3000;i++) t.run(mode);
        assert(t.power()<1.e-12 && t.dsp.bars()==0);
    }
    // A bypassed transient must not play back on the radio delay after enable.
    Test hidden;
    hidden.k.treble=1;
    hidden.x[0]=.4f;
    hidden.run(3,false);
    hidden.x[0]=0;
    for(int i=0;i<90;i++) hidden.run(3,false);
    for(int i=0;i<160;i++){ hidden.run(3); assert(hidden.power()<1.e-12); }
    pitch(0,.5f); pitch(.5,1.f); pitch(1,2.f);
    Test a; uint32_t seed=42;
    auto rand01 = [&](){seed=1664525u*seed+1013904223u;return (seed>>8)/16777216.f;};
    for(int m=0;m<10000;m++){
        for(float& v:a.x) v=2.f*rand01()-1.f;
        if (m%17==0) a.k={rand01(),rand01(),rand01(),rand01(),rand01(),rand01()};
        a.run((m/29)%4, m%101>13);
    }
    a.k.output=0;
    for(int i=0;i<180;i++) a.run(0);
    assert(a.power()<1.e-15);
    a.x[12]=numeric_limits<float>::quiet_NaN();
    a.dsp.process(a.x,a.y,a.k,1,true);
    assert(a.dsp.fault);
    for(float v:a.y) assert(isfinite(v));
    puts("Silence, bypass, loud input, decay, switching, mute and non-finite tests passed.");
}
