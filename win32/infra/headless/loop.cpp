/*
 * loop.cpp:  The event loop on poll(): the watched file descriptors (sockets),
 *   the timeouts, a pipe that wakes it from other threads, and what the host
 *   itself has to report (Later).
 */

#include "infra/headless/headless_host.h"

#include <algorithm>
#include <chrono>
#include <deque>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

namespace w32::headless {

namespace {

// The thread the library loads on, which the program starts on.
const std::thread::id gui_thread = std::this_thread::get_id();

using Clock = std::chrono::steady_clock;

struct Watch
{
   int fd;
   bool read, write;
   std::function<void(bool, bool)> ready;
};

struct Timeout
{
   std::chrono::milliseconds interval;
   Clock::time_point due;
   std::function<void()> fired;
};

struct State
{
   std::mutex mutex;               // watches, timeouts and next_id: any thread may change them
   std::map<int, Watch> watches;
   std::map<int, Timeout> timeouts;
   int next_id = 1;
   std::deque<std::function<void()>> later;   // GUI thread only
   int wake[2] = {-1, -1};         // a pipe: read by the loop, written by WakeLoop

   State()
   {
      if (pipe(wake) != 0)
         return;
      for (int fd : wake)
      {
         fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
         fcntl(fd, F_SETFD, fcntl(fd, F_GETFD) | FD_CLOEXEC);
      }
   }
};

// Lives for the process, as the host does.
State &TheLoop()
{
   static State *state = new State;
   return *state;
}

// Runs what was queued before the call, not what these calls queue: that is the
// next turn's.
bool RunLater()
{
   State &s = TheLoop();
   size_t count = s.later.size();
   for (size_t i = 0; i < count; i++)
   {
      std::function<void()> call = std::move(s.later.front());
      s.later.pop_front();
      call();
   }
   return count != 0;
}

}  // namespace

void Later(std::function<void()> call)
{
   TheLoop().later.push_back(std::move(call));
}

void HeadlessHost::RunLoop(bool wait)
{
   State &s = TheLoop();
   bool ran = RunLater();
   for (;;)
   {
      std::vector<pollfd> fds;
      std::vector<int> ids;
      int timeout = -1;
      {
         std::lock_guard<std::mutex> lock(s.mutex);
         fds.push_back({s.wake[0], POLLIN, 0});
         for (const auto &entry : s.watches)
         {
            const Watch &w = entry.second;
            fds.push_back({w.fd, (short) ((w.read ? POLLIN : 0) | (w.write ? POLLOUT : 0)), 0});
            ids.push_back(entry.first);
         }
         Clock::time_point now = Clock::now();
         for (const auto &entry : s.timeouts)
         {
            auto left = std::chrono::ceil<std::chrono::milliseconds>(entry.second.due - now).count();
            int ms = (int) std::clamp<long long>(left, 0, 60LL * 60 * 1000);
            if (timeout < 0 || ms < timeout)
               timeout = ms;
         }
      }
      if (!wait || ran || !s.later.empty())
         timeout = 0;
      int n = poll(fds.data(), (nfds_t) fds.size(), timeout);
      if (n < 0 && errno != EINTR)
         return;
      if (n > 0)
      {
         if (fds[0].revents)
         {
            char buf[64];
            while (read(s.wake[0], buf, sizeof(buf)) > 0)
               ;
            ran = true;
         }
         for (size_t i = 1; i < fds.size(); i++)
         {
            short events = fds[i].revents;
            if (events == 0)
               continue;
            // Copy: the callback may unwatch, as an earlier one may have.
            std::function<void(bool, bool)> ready;
            bool read = false, write = false;
            {
               std::lock_guard<std::mutex> lock(s.mutex);
               auto it = s.watches.find(ids[i - 1]);
               if (it == s.watches.end() || it->second.fd != fds[i].fd)
                  continue;
               read = it->second.read;
               write = it->second.write;
               ready = it->second.ready;
            }
            bool readable = read && (events & (POLLIN | POLLHUP | POLLERR | POLLNVAL)) != 0;
            // A refused connect is POLLHUP alone on macOS.
            bool writable = write && (events & (POLLOUT | POLLERR | POLLHUP)) != 0;
            if (!readable && !writable)
               continue;
            ready(readable, writable);
            ran = true;
         }
      }
      // The timeouts due, each once.
      std::vector<int> due;
      {
         std::lock_guard<std::mutex> lock(s.mutex);
         Clock::time_point now = Clock::now();
         for (const auto &entry : s.timeouts)
            if (entry.second.due <= now)
               due.push_back(entry.first);
      }
      for (int id : due)
      {
         std::function<void()> fired;
         {
            std::lock_guard<std::mutex> lock(s.mutex);
            auto it = s.timeouts.find(id);
            if (it == s.timeouts.end())
               continue;
            it->second.due = Clock::now() + it->second.interval;
            fired = it->second.fired;
         }
         fired();
         ran = true;
      }
      if (RunLater())
         ran = true;
      if (!wait || ran)
         return;
   }
}

void HeadlessHost::WakeLoop()
{
   char byte = 0;
   // A full pipe already wakes it.
   (void) !write(TheLoop().wake[1], &byte, 1);
}

int HeadlessHost::WatchFd(int fd, bool read, bool write, std::function<void(bool, bool)> ready)
{
   State &s = TheLoop();
   int id;
   {
      std::lock_guard<std::mutex> lock(s.mutex);
      id = s.next_id++;
      s.watches[id] = {fd, read, write, std::move(ready)};
   }
   // A loop already waiting polls again, with it.
   if (!IsGuiThread())
      WakeLoop();
   return id;
}

void HeadlessHost::UnwatchFd(int id)
{
   State &s = TheLoop();
   std::lock_guard<std::mutex> lock(s.mutex);
   s.watches.erase(id);
}

int HeadlessHost::AddTimeout(unsigned ms, std::function<void()> fired)
{
   State &s = TheLoop();
   int id;
   {
      std::lock_guard<std::mutex> lock(s.mutex);
      id = s.next_id++;
      std::chrono::milliseconds interval(ms);
      s.timeouts[id] = {interval, Clock::now() + interval, std::move(fired)};
   }
   if (!IsGuiThread())
      WakeLoop();
   return id;
}

void HeadlessHost::RemoveTimeout(int id)
{
   State &s = TheLoop();
   std::lock_guard<std::mutex> lock(s.mutex);
   s.timeouts.erase(id);
}

bool HeadlessHost::IsGuiThread()
{
   return std::this_thread::get_id() == gui_thread;
}

}  // namespace w32::headless
