// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
class GfxRenderer;
class MappedInputManager;
namespace booksync {
class Library;
bool showStorage(GfxRenderer&, MappedInputManager&, Library&);
#ifdef SIMULATOR
bool storageBackCenter(int&, int&);
#endif
}  // namespace booksync
