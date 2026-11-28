#include "hgport/game_core.h"

namespace hgport {

// Weak hook: when the ported engine is linked into libhgport.so (see
// docs/INTEGRATION.md) it defines hgport_linked_core(), and this weak default
// is replaced at link time. A build without the engine keeps the platform
// layer usable for diagnosis/ROM-import/settings, and the UI says so.
#if defined(__GNUC__)
__attribute__((weak)) GameCore *hgport_linked_core() { return nullptr; }
#else
GameCore *hgport_linked_core() { return nullptr; }
#endif

GameCore *CreateGameCore() { return hgport_linked_core(); }

}  // namespace hgport
