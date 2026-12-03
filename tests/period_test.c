#include "pa_process.h"
#include <stdio.h>

static int callback(const void *in, void *out, unsigned long frames,
        const PaStreamCallbackTimeInfo *time, PaStreamCallbackFlags flags, void *ctx)
{
    return paContinue;
}

static long adapter_frames(unsigned long requested, unsigned long actual)
{
    PaUtilBufferProcessor bp;
    if (PaUtil_InitializeBufferProcessor(&bp, 1, paFloat32, paFloat32, 2, paFloat32,
            paFloat32, 44100, paClipOff, requested, actual, paUtilFixedHostBufferSize,
            callback, NULL) != paNoError) return -1;
    long frames = PaUtil_GetBufferProcessorInputLatencyFrames(&bp)
                + PaUtil_GetBufferProcessorOutputLatencyFrames(&bp);
    PaUtil_TerminateBufferProcessor(&bp);
    return frames;
}

int main(void)
{
    long fixed = adapter_frames(64, 96), native = adapter_frames(0, 96);
    printf("64 requested / 96 delivered: fixed %ld, native %ld extra frames\n", fixed, native);
    return !(fixed > 0 && native == 0 && adapter_frames(0,32)==0 && adapter_frames(64,64)==0);
}
