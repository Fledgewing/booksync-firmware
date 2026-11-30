// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
class GfxRenderer;
class MappedInputManager;
namespace booksync {
void showConnections(GfxRenderer&, MappedInputManager&, bool privateConnection = false);
#ifdef SIMULATOR
bool connectionControlsFit();
bool connectionControl(unsigned index, int& x, int& y);
#endif
}  // namespace booksync
