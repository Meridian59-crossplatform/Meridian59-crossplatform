/*
 * clipboard.mm:  The system's clipboard on the general pasteboard, as text.  The
 *   pasteboard counts its changes: while the count is the one our last write
 *   left, its contents are still this program's.
 */

#include "infra/appkit/appkit_backend.h"

namespace w32::mac {

namespace {

bool written = false;
NSInteger written_count = 0;   // the pasteboard's change count after our last write

}  // namespace

void SetClipboardText(const std::string &utf8)
{
   @autoreleasepool
   {
      NSPasteboard *board = [NSPasteboard generalPasteboard];
      [board clearContents];
      if (!utf8.empty())
      {
         NSString *text = [[NSString alloc] initWithBytes:utf8.data() length:utf8.size() encoding:NSUTF8StringEncoding];
         if (text != nil)
            [board setString:text forType:NSPasteboardTypeString];
         [text release];
      }
      written = true;
      written_count = board.changeCount;
   }
}

bool GetClipboardText(std::string *utf8)
{
   @autoreleasepool
   {
      NSPasteboard *board = [NSPasteboard generalPasteboard];
      if (written && board.changeCount == written_count)
         return false;
      NSString *text = [board stringForType:NSPasteboardTypeString];
      const char *bytes = text != nil ? text.UTF8String : nullptr;
      if (bytes == nullptr)
         return false;
      *utf8 = bytes;
      return true;
   }
}

}  // namespace w32::mac
