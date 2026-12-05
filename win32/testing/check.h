/*
 * check.h:  What every test program of the layer checks with: CHECK and its
 *   kin count the checks and print the ones that fail, and CheckReport, at the
 *   end, gives the program's exit status.  Tests include it as
 *   "testing/check.h".
 */

#ifndef W32_TESTING_CHECK_H
#define W32_TESTING_CHECK_H

#include <stdio.h>
#include <string.h>

static int check_failures = 0, check_count = 0;

#define CHECK(cond) \
   do \
   { \
      check_count++; \
      if (!(cond)) \
      { \
         check_failures++; \
         printf("%s:%d: FAILED: %s\n", __FILE__, __LINE__, #cond); \
      } \
   } while (0)
#define CHECK_STR(a, b) \
   do \
   { \
      check_count++; \
      if (strcmp((a), (b)) != 0) \
      { \
         check_failures++; \
         printf("%s:%d: FAILED: \"%s\" != \"%s\"\n", __FILE__, __LINE__, (a), (b)); \
      } \
   } while (0)
#define CHECK_INT(a, b) \
   do \
   { \
      long long va_ = (long long) (a), vb_ = (long long) (b); \
      check_count++; \
      if (va_ != vb_) \
      { \
         check_failures++; \
         printf("%s:%d: FAILED: %s == %lld, expected %lld\n", __FILE__, __LINE__, #a, va_, vb_); \
      } \
   } while (0)

// The summary line; nonzero if a check failed.
static int CheckReport(const char *name)
{
   printf("%s: %d checks, %d failed\n", name, check_count, check_failures);
   return check_failures != 0;
}

#endif
