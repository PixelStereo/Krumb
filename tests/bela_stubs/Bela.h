#pragma once
// Stand-in for Bela's Bela.h: only what Bela/*.cpp uses, with Bela's types, so CI can
// compile and link the export. Nothing here runs on a board.
#include <cstdint>

#define BELA_FLAG_INTERLEAVED (1 << 0)

typedef struct
{
  const float* const audioIn;
  float* const audioOut;
  const uint32_t audioFrames;
  const uint32_t audioInChannels;
  const uint32_t audioOutChannels;
  const float audioSampleRate;
  const uint32_t flags;
} BelaContext;

static inline float audioRead(BelaContext* context, int frame, int channel)
{
  return context->audioIn[frame * context->audioInChannels + channel];
}

static inline float audioReadNI(BelaContext* context, int frame, int channel)
{
  return context->audioIn[channel * context->audioFrames + frame];
}

static inline void audioWriteNI(BelaContext* context, int frame, int channel, float value)
{
  context->audioOut[channel * context->audioFrames + frame] = value;
}

bool setup(BelaContext* context, void* userData);
void render(BelaContext* context, void* userData);
void cleanup(BelaContext* context, void* userData);
