#pragma once

#include "Irq.hpp"
#include "Spu.hpp"
#include "Types.hpp"

namespace Spss
{
    static constexpr Types::U32 REGION_COUNT = 2u;

    static constexpr Types::U32 PAS_ID = 14u;

    static constexpr Types::U64 REG_CODE_SIZE = 0x1008ull;
    static constexpr Types::U64 REG_IRQ_STATUS = 0x101Cull;
    static constexpr Types::U64 REG_SPCOM_STATUS = 0x1020ull;
    static constexpr Types::U64 REG_IRQ_CLR = 0x1024ull;
    static constexpr Types::U64 REG_IRQ_MASK = 0x1028ull;
    static constexpr Types::U64 REG_SOC2SP_RMB = 0x1030ull;
    static constexpr Types::U64 REG_RMB_ERR = 0x103Cull;
    static constexpr Types::U64 REG_RMB_GPM = 0x1100ull;
    static constexpr Types::U64 REG_ERR_SPARE2 = 0x2014ull;
    static constexpr Types::U64 REG_GLINK_ADDR = 0x5008ull;
    static constexpr Types::U64 REG_GLINK_SIZE = 0x5010ull;
    static constexpr Types::U64 REG_DEBUG0 = 0x6020ull;
    static constexpr Types::U64 REG_DEBUG1 = 0x8020ull;
    static constexpr Types::U64 REG_DEBUG3 = 0xC020ull;

    static constexpr Types::U32 ERR_READY_BIT = 24u;
    static constexpr Types::U32 PBL_DONE_BIT = 25u;
    static constexpr Types::U32 SCSR_READY_MASK = (1u << ERR_READY_BIT) | (1u << PBL_DONE_BIT);

    static constexpr Types::U32 RMB_GPM_IMAGE_NOT_RUNNING = 1u << 0;
    static constexpr Types::U32 RMB_GPM_IMAGE_RUNNING = 0u;
    static constexpr Types::U32 IRQ_MASK_ALL = 0xFFFFFFFFu;
    static constexpr Types::U32 CODE_SIZE_BYTES = 0x60000u;
    static constexpr Types::U32 DEBUG_SIGNATURE = 0x53505353u;
    static constexpr Types::U32 DEBUG_ITERATION = 1u;

    static constexpr Types::U32 FUSE_CONFIG_MODE_MASK = (1u << 8) | (1u << 7);

    static constexpr Types::U32 GLINK_CFG_BYTES = 24u;
    static constexpr Types::U32 GLINK_DESCRIPTOR_BYTES = 0x1018u;

    Types::Status RegisterAll();
    void Shutdown();

    bool IsRegistered();

    Types::U32 RegionCount();
    const char* RegionName(Types::U32 index);
    bool RegionExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size);

    Irq::Line InterruptLine();

    void PasEvent(Types::U32 pasId, bool start);

    bool IsBooted();
    bool ImageRunning();
    bool InterruptAsserted();
    Types::U32 InterruptStatus();
    Types::U32 InterruptMask();
    Types::U32 GeneralPurpose();
    Types::U32 ErrorStatus();
    Types::U32 Soc2SpMailbox();
    Types::U32 CodeSize();

    Types::GuestPhys GlinkAddress();
    Types::U32 GlinkSize();
    bool GlinkAttached();

    Types::U32 BootCount();
    Types::U32 ShutdownCount();
    Types::U32 GlinkAttachCount();
    Types::U32 GlinkRejectCount();

    struct SavedState
    {
        Types::U64 glinkAddress;
        Types::U32 irqStatus;
        Types::U32 irqMask;
        Types::U32 soc2spRmb;
        Types::U32 rmbGpm;
        Types::U32 rmbErr;
        Types::U32 errSpare2;
        Types::U32 codeSize;
        Types::U32 glinkSize;
        Types::U32 booted;
        Types::U32 irqAsserted;
        Types::U32 bootCount;
        Types::U32 shutdownCount;
        Types::U32 glinkAttachCount;
        Types::U32 glinkRejectCount;
        Spu::SavedState spu;
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
