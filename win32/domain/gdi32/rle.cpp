/*
 * rle.cpp:  Run-length encoded DIBs (BI_RLE8, BI_RLE4) decoded to plain DIBs.
 */

#include "domain/gdi32/rle.h"

namespace w32 {

// RLE8 or RLE4, bottom-up: what DecodeRle takes.
bool RleSupported(const BITMAPINFOHEADER *in)
{
   return in && in->biHeight > 0 && in->biWidth > 0 &&
          ((in->biCompression == BI_RLE8 && in->biBitCount == 8) ||
           (in->biCompression == BI_RLE4 && in->biBitCount == 4));
}

DWORD DibColorCount(const BITMAPINFOHEADER *bih)
{
   if (bih->biBitCount > 8)
      return 0;
   return bih->biClrUsed ? bih->biClrUsed : 1u << bih->biBitCount;
}

DWORD DibStride(const BITMAPINFOHEADER *bih)
{
   return ((bih->biWidth * bih->biBitCount + 31) / 32) * 4;
}

namespace {

void PutPixel(BYTE *row, int x, int bpp, BYTE value)
{
   if (bpp == 8)
      row[x] = value;
   else if (x & 1)
      row[x / 2] = (BYTE) ((row[x / 2] & 0xF0) | (value & 0x0F));
   else
      row[x / 2] = (BYTE) ((row[x / 2] & 0x0F) | (value << 4));
}

}  // namespace

void DecodeRle(const BITMAPINFOHEADER *in, const BYTE *data, DWORD size, BYTE *out, DWORD stride)
{
   int bpp = in->biBitCount, width = in->biWidth, height = in->biHeight;
   const BYTE *p = data, *end = data + size;
   int x = 0, y = 0;
   auto put = [&](BYTE v) {
      if (x < width && y < height)
         PutPixel(out + (size_t) y * stride, x, bpp, v);
      x++;
   };
   while (p + 1 < end && y < height)
   {
      BYTE count = p[0], value = p[1];
      p += 2;
      if (count > 0)
      {
         // A run: count pixels; RLE4 alternates the two nibbles.
         for (int i = 0; i < count; i++)
            put(bpp == 8 ? value : (BYTE) ((i & 1) ? (value & 0x0F) : (value >> 4)));
         continue;
      }
      switch (value)
      {
      case 0:   // end of line
         x = 0;
         y++;
         break;
      case 1:   // end of bitmap
         return;
      case 2:   // delta
         if (p + 1 >= end)
            return;
         x += p[0];
         y += p[1];
         p += 2;
         break;
      default:
      {
         // Absolute: value literal pixels, padded to a WORD.
         int n = value;
         int bytes = bpp == 8 ? n : (n + 1) / 2;
         if (p + bytes > end)
            return;
         for (int i = 0; i < n; i++)
            put(bpp == 8 ? p[i] : (BYTE) ((i & 1) ? (p[i / 2] & 0x0F) : (p[i / 2] >> 4)));
         p += (bytes + 1) & ~1;
         break;
      }
      }
   }
}

bool DecodeRleDib(const BITMAPINFO *bi, const void *bits, std::vector<BYTE> *info, std::vector<BYTE> *pixels)
{
   const BITMAPINFOHEADER &h = bi->bmiHeader;
   if (!RleSupported(&h) || bits == nullptr)
      return false;
   DWORD colors = DibColorCount(&h);
   info->assign((const BYTE *) bi, (const BYTE *) bi + h.biSize + colors * sizeof(RGBQUAD));
   auto *out = (BITMAPINFOHEADER *) info->data();
   out->biCompression = BI_RGB;
   out->biSizeImage = DibStride(&h) * h.biHeight;
   pixels->assign(out->biSizeImage, 0);
   // Without a size, the data ends at its end-of-bitmap code.
   DecodeRle(&h, (const BYTE *) bits, h.biSizeImage ? h.biSizeImage : 0x7FFFFFFF, pixels->data(), DibStride(&h));
   return true;
}

}  // namespace w32
