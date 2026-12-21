// Build the real mixer twice, with the scalar and vector paths. Compare
// audio, fractional playback position, queue ownership and buffer statuses.
#include "../../platform/src/ndsp.cpp"
#include <cassert>
#include <random>
#include <cstdio>
#include <vector>
namespace compat {
bool audioStart(AudioRender) {return false;}
void audioStop() {}
}
int main() {
    std::mt19937 rng(49);
    s16 data[4096];
    for (auto& x:data) x=s16(rng());
    const int rates[]={48000,22050,44100,11025,96000};
    const u16 formats[]={NDSP_FORMAT_PCM16,NDSP_FORMAT_STEREO_PCM16,NDSP_FORMAT_PCM8,NDSP_FORMAT_STEREO_PCM8};
    for (int i=0;i<2048;++i) {
        ndspWaveBuf first{},second{};
        first.data_pcm16=data+1; second.data_pcm16=data+17;
        first.nsamples=1+rng()%1001; second.nsamples=1+rng()%500;
        first.next=&second; second.looping=(i/20)%2;
        auto& ch=g_chn[0];
        ch=Chn{};
        ch.playing=true; ch.head=&first; ch.format=formats[i%4];
        ch.rate=rates[(i/4)%5]; ch.pos=i%7 ? 0 : 0.75;
        ch.mix[0]=1.6f; ch.mix[1]=-0.57f;
        if (i%11==0) ch.interp=NDSP_INTERP_NONE;
        s16 output[2048]{};
        for(int pass=0;pass<2;++pass) {
            int frames=1+rng()%1024;
            render(output,frames,48000);
            fwrite(output,sizeof(s16),frames*2,stdout);
            fwrite(g_mixBuf,sizeof(float),frames*2,stdout);
            fwrite(&ch.pos,sizeof(double),1,stdout);
            printf("%d %d %d %d\n",first.status,second.status,ch.playing,ch.head==&second);
        }
    }
}
