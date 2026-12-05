/*
 * loop.h:  The one event loop, the host's (GLib's on Linux, the run loop on
 *   macOS).  The host's input, file descriptors (sockets), timeouts and wakeups
 *   from other threads all arrive in it; the domain's GetMessage and PeekMessage
 *   run it.
 */

#ifndef W32_DOMAIN_HOST_LOOP_H
#define W32_DOMAIN_HOST_LOOP_H

#include <functional>

namespace w32::host {

class Loop
{
public:
   virtual ~Loop() = default;

   // Runs ready events and callbacks; with wait, first blocks until there is one
   // (or WakeLoop is called).  GUI thread only.
   virtual void RunLoop(bool wait) = 0;
   // Makes a RunLoop(true) on the GUI thread return soon.  Any thread.
   virtual void WakeLoop() = 0;

   // Calls ready(readable, writable) on the GUI thread while fd is readable or
   // writable, for the directions asked for.  Returns an id for UnwatchFd.
   virtual int WatchFd(int fd, bool read, bool write, std::function<void(bool readable, bool writable)> ready) = 0;
   virtual void UnwatchFd(int id) = 0;

   // Calls fired() on the GUI thread every ms milliseconds until RemoveTimeout.
   virtual int AddTimeout(unsigned ms, std::function<void()> fired) = 0;
   virtual void RemoveTimeout(int id) = 0;

   // True on the thread that runs the loop (the one the program started on).
   virtual bool IsGuiThread() = 0;
};

}  // namespace w32::host

#endif
