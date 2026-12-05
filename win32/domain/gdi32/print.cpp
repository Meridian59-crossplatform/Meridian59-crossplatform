/*
 * print.cpp:  Print jobs (StartDoc, StartPage, EndPage, EndDoc, AbortDoc): there
 *   is no printing, so they fail.
 */

#include "domain/gdi32/gdi.h"

INT WINAPI StartDocA(HDC, const DOCINFOA *)
{
   SetLastError(ERROR_NOT_SUPPORTED);
   return SP_ERROR;
}

INT WINAPI StartPage(HDC)
{
   return SP_ERROR;
}

INT WINAPI EndPage(HDC)
{
   return SP_ERROR;
}

INT WINAPI EndDoc(HDC)
{
   return SP_ERROR;
}

INT WINAPI AbortDoc(HDC)
{
   return SP_ERROR;
}
