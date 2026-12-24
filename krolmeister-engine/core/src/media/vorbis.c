/* Part of the Krolmeister Project (2019-2026). */

/* Builds the vendored Ogg Vorbis decoder. It lives in its own C file because
   stb_vorbis is C and defines many short, unprefixed names. */
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "../../third_party/stb/stb_vorbis.c"

/* A decoded sample as a 16-bit one: the value times 32768, rounded to the nearest whole number (halves upward) in
   single precision, held to -32768..32767. (stb_vorbis's own 16-bit output scales by 32767 instead.) */
static short krol_vorbis_sample(float x)
{
   union { float f; int i; } temp;
   int v;
   temp.f = x + (1.5f * (1 << 8) + 0.5f / (1 << 15));
   v = temp.i - (((150 - 15) << 23) + (1 << 22));
   if ((unsigned int) (v + 32768) > 65535)
      v = v < 0 ? -32768 : 32767;
   return (short) v;
}

/* A whole Ogg Vorbis file in memory decoded to 16-bit samples, interleaved, in a malloc()ed buffer: the number of
   frames (samples per channel), or -1 when the file cannot be opened and -2 when memory runs out. */
int krol_vorbis_decode_memory(const unsigned char *mem, int len, int *channels, int *sample_rate, short **output)
{
   int error = 0, frames = 0, total, used = 0;
   short *data;
   stb_vorbis *v = stb_vorbis_open_memory(mem, len, &error, NULL);
   if (v == NULL) return -1;
   *channels = v->channels;
   if (sample_rate) *sample_rate = v->sample_rate;
   total = v->channels * 4096;
   data = (short *) malloc(total * sizeof(*data));
   if (data == NULL) {
      stb_vorbis_close(v);
      return -2;
   }
   for (;;) {
      float **out;
      int n = stb_vorbis_get_frame_float(v, NULL, &out), i, c;
      if (n == 0) break;
      if (used + n * v->channels > total) {
         short *bigger;
         while (used + n * v->channels > total) total *= 2;
         bigger = (short *) realloc(data, total * sizeof(*data));
         if (bigger == NULL) {
            free(data);
            stb_vorbis_close(v);
            return -2;
         }
         data = bigger;
      }
      for (i = 0; i < n; ++i)
         for (c = 0; c < v->channels; ++c)
            data[used++] = krol_vorbis_sample(out[c][i]);
      frames += n;
   }
   *output = data;
   stb_vorbis_close(v);
   return frames;
}
