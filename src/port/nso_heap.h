// @nso NSO (spaghettimod.cpp) keeps the game's heap in a region its rewind and suspend points copy.
// Two helpers for the few places where the game hands memory to libultraship, which keeps it:
//   NsoRealHeap   in its scope the game allocates from the normal heap (libultraship keeps the object)
//   NsoUnowned    a shared_ptr that does not count: the archive stays alive in libultraship anyway, and
//                 a count kept in game memory would go wrong when that memory goes back in time
#pragma once
#ifdef NSO_BUILD
#include <memory>
extern "C" void NsoHeapReal(int on) __attribute__((weak));   // nsoheap.cpp (NSO)
struct NsoRealHeap {
    NsoRealHeap() { if (NsoHeapReal) NsoHeapReal(1); }
    ~NsoRealHeap() { if (NsoHeapReal) NsoHeapReal(0); }
    NsoRealHeap(const NsoRealHeap&) = delete;
    NsoRealHeap& operator=(const NsoRealHeap&) = delete;
};
template <class T> std::shared_ptr<T> NsoUnowned(const std::shared_ptr<T>& p) {
    return std::shared_ptr<T>(std::shared_ptr<T>(), p.get());
}
#endif
