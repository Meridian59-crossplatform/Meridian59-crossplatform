/*
 * image.h:  A picture the domain hands the host: a cursor's or an icon's.
 */

#ifndef W32_DOMAIN_HOST_IMAGE_H
#define W32_DOMAIN_HOST_IMAGE_H

#include <cstdint>

namespace w32::host {

// 32-bit pixels, straight-alpha BGRA in memory order (0xAARRGGBB as a
// little-endian word), rows top first.  The pixels are the domain's, valid for
// the call they are passed in.
struct Image
{
   int width = 0, height = 0;
   int hot_x = 0, hot_y = 0;           // a cursor's hot spot
   const uint32_t *pixels = nullptr;
};

}  // namespace w32::host

#endif
