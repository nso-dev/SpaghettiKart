#pragma once

#include "ship/resource/Resource.h"
#include <vector>

#if defined(NSO_RLGL)   /* NSO: the same struct as the game header, so one importer file can include both */
#include <common_structs.h>
#else
struct CPUBehaviour {
    /* 0x0 */ int16_t pathPointStart;
    /* 0x2 */ int16_t pathPointEnd;
    /* 0x4 */ int32_t type;
}; // size = 0x8
#endif

namespace MK64 {
class CPU : public Ship::Resource<CPUBehaviour> {
  public:
    using Resource::Resource;

    CPU();

    CPUBehaviour* GetPointer() override;
    size_t GetPointerSize() override;

    std::vector<CPUBehaviour> CPUList;
};
} // namespace MK64
