/*
 * msvfw32.cpp:  msvfw32's video codec interface (ICOpen, ICSendMessage,
 *   ICDecompress) with the one codec the client's animations use: Microsoft
 *   RLE ('mrle', 'RLE '), 8- and 4-bit run-length DIBs decoded to plain DIBs of
 *   the same depth and color table.  The animation control finds these by
 *   GetProcAddress on LoadLibrary("msvfw32.dll"), a built-in module.
 */

#include "domain/handles.h"
#include "domain/gdi32/rle.h"

#include <mmsystem.h>
#include <vfw.h>

#include <cstring>

using namespace w32;

namespace {

struct Codec
{
   DWORD handler;
   bool begun = false;
};

HandleTable<Codec, HIC> &Codecs()
{
   static HandleTable<Codec, HIC> codecs(kMiscHandleBase + 0x5000000);
   return codecs;
}

DWORD Lower(DWORD fourcc)
{
   DWORD out = 0;
   for (int i = 0; i < 4; i++)
      out |= (DWORD) tolower((int) ((fourcc >> (8 * i)) & 0xFF)) << (8 * i);
   return out;
}

bool IsRle(DWORD handler)
{
   DWORD h = Lower(handler);
   return h == mmioFOURCC('m', 'r', 'l', 'e') || h == mmioFOURCC('r', 'l', 'e', ' ');
}

}  // namespace

extern "C" {

W32_EXPORT HIC VFWAPI ICOpen(DWORD type, DWORD handler, UINT mode)
{
   if ((type != ICTYPE_VIDEO && type != 0) || mode != ICMODE_DECOMPRESS || !IsRle(handler))
      return nullptr;
   return Codecs().Add(new Codec{handler});
}

W32_EXPORT LRESULT VFWAPI ICClose(HIC hic)
{
   Codec *c = Codecs().Remove(hic);
   if (c == nullptr)
      return ICERR_BADHANDLE;
   delete c;
   return ICERR_OK;
}

W32_EXPORT LRESULT VFWAPI ICSendMessage(HIC hic, UINT msg, DWORD_PTR param1, DWORD_PTR param2)
{
   Codec *c = Codecs().Get(hic);
   if (c == nullptr)
      return ICERR_BADHANDLE;
   auto *in = (const BITMAPINFOHEADER *) param1;
   auto *out = (BITMAPINFOHEADER *) param2;
   switch (msg)
   {
   case ICM_DECOMPRESS_GET_FORMAT:
   {
      if (!RleSupported(in))
         return ICERR_BADFORMAT;
      DWORD colors = DibColorCount(in);
      LRESULT need = sizeof(BITMAPINFOHEADER) + colors * sizeof(RGBQUAD);
      if (out == nullptr)
         return need;
      memcpy(out, in, need < (LRESULT) (in->biSize + colors * sizeof(RGBQUAD)) ? need : in->biSize);
      out->biSize = sizeof(BITMAPINFOHEADER);
      out->biCompression = BI_RGB;
      out->biSizeImage = DibStride(in) * in->biHeight;
      out->biClrUsed = colors;
      memcpy((BYTE *) out + sizeof(BITMAPINFOHEADER), (const BYTE *) in + in->biSize, colors * sizeof(RGBQUAD));
      return ICERR_OK;
   }
   case ICM_DECOMPRESS_QUERY: return RleSupported(in) ? ICERR_OK : ICERR_BADFORMAT;
   case ICM_DECOMPRESS_BEGIN:
      if (!RleSupported(in) || out == nullptr || out->biBitCount != in->biBitCount || out->biCompression != BI_RGB)
         return ICERR_BADFORMAT;
      c->begun = true;
      return ICERR_OK;
   case ICM_DECOMPRESS_END: c->begun = false; return ICERR_OK;
   case ICM_DECOMPRESS:
   {
      auto *d = (ICDECOMPRESS *) param1;
      if (d == nullptr || !RleSupported(d->lpbiInput) || d->lpOutput == nullptr || d->lpbiOutput == nullptr)
         return ICERR_BADFORMAT;
      DecodeRle(d->lpbiInput, (const BYTE *) d->lpInput, d->lpbiInput->biSizeImage, (BYTE *) d->lpOutput,
                DibStride(d->lpbiOutput));
      return ICERR_OK;
   }
   default: break;
   }
   return ICERR_UNSUPPORTED;
}

W32_EXPORT DWORD VFWAPIV ICDecompress(HIC hic, DWORD flags, LPBITMAPINFOHEADER in, LPVOID data, LPBITMAPINFOHEADER out,
                                      LPVOID bits)
{
   ICDECOMPRESS d = {};
   d.dwFlags = flags;
   d.lpbiInput = in;
   d.lpInput = data;
   d.lpbiOutput = out;
   d.lpOutput = bits;
   return (DWORD) ICSendMessage(hic, ICM_DECOMPRESS, (DWORD_PTR) &d, sizeof(d));
}

}  // extern "C"
