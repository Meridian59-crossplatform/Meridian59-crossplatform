/*
 * m59_stubs.c (M59):  The controls commctrl.c's DllMain registers that the layer
 *   doesn't build from Wine's sources (CMakeLists.txt's comctl32_files): no-ops.
 */

#include "windef.h"
#include "comctl32.h"

#define STUB(name) \
   void name(void) \
   { \
   }

STUB(COMBOEX_Register)
STUB(COMBOEX_Unregister)
STUB(DATETIME_Register)
STUB(DATETIME_Unregister)
STUB(FLATSB_Register)
STUB(FLATSB_Unregister)
STUB(HOTKEY_Register)
STUB(HOTKEY_Unregister)
STUB(IPADDRESS_Register)
STUB(IPADDRESS_Unregister)
STUB(MONTHCAL_Register)
STUB(MONTHCAL_Unregister)
STUB(NATIVEFONT_Register)
STUB(NATIVEFONT_Unregister)
STUB(PAGER_Register)
STUB(PAGER_Unregister)
STUB(REBAR_Register)
STUB(REBAR_Unregister)
STUB(STATUS_Register)
STUB(STATUS_Unregister)
STUB(SYSLINK_Register)
STUB(SYSLINK_Unregister)
STUB(TOOLBAR_Register)
STUB(TOOLBAR_Unregister)
STUB(TREEVIEW_Register)
STUB(TREEVIEW_Unregister)
