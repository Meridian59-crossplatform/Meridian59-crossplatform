/*
 * host.h:  The port: everything the domain needs from the desktop it runs on,
 *   as one object with a role per header here.  An adapter (infra/gtk on Linux,
 *   infra/appkit on macOS; infra/headless with no desktop at all) implements it;
 *   the domain calls it through Get(), and hears back from it through events.h.
 */

#ifndef W32_DOMAIN_HOST_HOST_H
#define W32_DOMAIN_HOST_HOST_H

#include "domain/host/clipboard.h"
#include "domain/host/desktop.h"
#include "domain/host/dialogs.h"
#include "domain/host/fonts.h"
#include "domain/host/graphics.h"
#include "domain/host/input.h"
#include "domain/host/loop.h"
#include "domain/host/menus.h"
#include "domain/host/screens.h"
#include "domain/host/windows.h"

#include <memory>

namespace w32::host {

class Host : public Windows,
             public Input,
             public Screens,
             public Fonts,
             public Dialogs,
             public Menus,
             public Clipboard,
             public Loop,
             public Graphics,
             public Desktop
{
public:
   // Connects to the desktop (the display, the application object).  The
   // program's entry calls it first; the windows, screens and choosers also do
   // on first use, so a program that never shows anything needs no display.
   virtual void Start() = 0;
};

// How the host is made.  The composition root (win32/main.cpp) names it as the
// library loads, before anything can ask for the host.
using Factory = std::unique_ptr<Host> (*)();
void SetFactory(Factory factory);

// The host, made on first use: programs with their own main never enter the
// layer's, so nothing else is certain to run first.  Any thread.
Host &Get();

}  // namespace w32::host

#endif
