/*
 * host.cpp:  The one host, made by the factory the composition root named.
 */

#include "domain/host/host.h"

#include <cstdio>
#include <cstdlib>

namespace w32::host {

namespace {

Factory host_factory = nullptr;

Host *Make()
{
   if (host_factory == nullptr)
   {
      fprintf(stderr, "m59win32: no host to run on\n");
      abort();
   }
   return host_factory().release();
}

}  // namespace

void SetFactory(Factory factory)
{
   host_factory = factory;
}

Host &Get()
{
   // Lives for the process: other threads may still call it as the program exits.
   static Host *host = Make();
   return *host;
}

}  // namespace w32::host
