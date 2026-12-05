/*
 * sysparams_test.c:  The system's non-client fonts (SystemParametersInfo's
 *   SPI_GETNONCLIENTMETRICS) are Windows 11's, Segoe UI 9 points, and realize as
 *   there at 96 dpi (win32/tools/fontprobe.c measured the values).
 */

#include <windows.h>
#include <stdio.h>
#include <string.h>

static int failures;

static void Check(const char *what, const LOGFONTA *lf, const char *realized, int height, int ascent, int descent,
                  int internal, int average)
{
   HDC dc = GetDC(NULL);
   HFONT font = CreateFontIndirectA(lf);
   HGDIOBJ old = SelectObject(dc, font);
   char face[LF_FACESIZE] = "";
   TEXTMETRICA tm;
   GetTextFaceA(dc, sizeof(face), face);
   GetTextMetricsA(dc, &tm);
   SelectObject(dc, old);
   DeleteObject(font);
   ReleaseDC(NULL, dc);
   int ok = strcmp(face, realized) == 0 && tm.tmHeight == height && tm.tmAscent == ascent && tm.tmDescent == descent &&
            tm.tmInternalLeading == internal && tm.tmAveCharWidth == average;
   if (!ok)
   {
      printf("FAIL %s: %s %ld/%ld/%ld/%ld/%ld, Windows %s %d/%d/%d/%d/%d\n", what, face, (long) tm.tmHeight,
             (long) tm.tmAscent, (long) tm.tmDescent, (long) tm.tmInternalLeading, (long) tm.tmAveCharWidth, realized,
             height, ascent, descent, internal, average);
      failures++;
   }
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE prev, LPSTR cmd, int show)
{
   NONCLIENTMETRICSA ncm = {sizeof(ncm)};
   if (!SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0))
   {
      printf("FAIL SPI_GETNONCLIENTMETRICS\n");
      failures++;
   }
   Check("menu font", &ncm.lfMenuFont, "Segoe UI", 15, 12, 3, 3, 6);
   printf(failures ? "user32_sysparams: %d failed\n" : "user32_sysparams: all passed\n", failures);
   return failures != 0;
}
