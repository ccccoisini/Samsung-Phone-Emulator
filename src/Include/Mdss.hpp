#pragma once

#include "Irq.hpp"
#include "Smmu.hpp"
#include "Types.hpp"

#include <mutex>
#include <string>
#include <vector>

namespace Scanout { struct Report; }

namespace Mdss
{
    static constexpr Types::U32 REGION_COUNT = 8u;

    static constexpr Types::U32 UNSECURE_STREAM_ID = 0x1C00u;
    static constexpr Types::U32 SECURE_STREAM_ID = 0x1C01u;
    static constexpr Types::U8 UNREACHABLE_FILL = 0x20u;

    static constexpr Types::U32 CONSOLE_WIDTH = 1080u;
    static constexpr Types::U32 CONSOLE_HEIGHT = 2340u;
    static constexpr Types::U32 PANEL_WIDTH = 1080u;
    static constexpr Types::U32 PANEL_HEIGHT = 1920u;
    static constexpr Types::U32 REFRESH_HZ = 60u;
    static constexpr Types::U64 VSYNC_PERIOD_NANOS = 1000000000ull / REFRESH_HZ;
    static constexpr Types::U32 HIGH_SPEED_REFRESH_HZ = 120u;
    static constexpr Types::U64 HIGH_SPEED_VSYNC_PERIOD_NANOS = 1000000000ull / HIGH_SPEED_REFRESH_HZ;
    static constexpr const char* DSI_TRACE_ENV = "DM2Q_DSI_TRACE";
    static constexpr const char* TIMING_TRACE_ENV = "DM2Q_MDSS_TRACE";
    static constexpr Types::U32 DSI_TRACE_BYTES = 24u;
    static constexpr Types::U8 PANEL_REFRESH_REGISTER = 0x60u;
    static constexpr Types::U8 PANEL_REFRESH_NORMAL = 0x08u;
    static constexpr Types::U8 PANEL_TE_REGISTER = 0xB9u;
    static constexpr Types::U32 PANEL_TE_GPIO = 86u;
    static constexpr Types::U32 PANEL_TE_SKIP_INDEX = 2u;
    static constexpr Types::U8 PANEL_TE_ENABLE = 0x01u;
    static constexpr Types::U8 PANEL_TE_SKIP_MASK = 0x7Fu;
    static constexpr Types::U32 VSYNC_CATCHUP_LIMIT = 4u;
    static constexpr Types::U64 STATS_INTERVAL_NANOS = 5000000000ull;
    static constexpr Types::U64 ENGINE_MAX_WAIT_NANOS = 4000000ull;
    static constexpr Types::U64 ENGINE_MIN_WAIT_NANOS = 200000ull;
    static constexpr Types::U32 MIN_DIMENSION = 8u;
    static constexpr Types::U32 MAX_DIMENSION = 8192u;

    static constexpr Types::U32 SDE_HW_VERSION = 0x90000000u;
    static constexpr Types::U32 UBWC_DEC_HW_VERSION = 0x40000000u;

    static constexpr Types::U64 MDSS_HW_VERSION = 0x0000ull;
    static constexpr Types::U64 MDSS_HW_INTR_STATUS = 0x0010ull;
    static constexpr Types::U64 MDSS_UBWC_DEC_HW_VERSION = 0x0058ull;
    static constexpr Types::U32 IRQ_SOURCE_MDP = 1u << 0;
    static constexpr Types::U32 IRQ_SOURCE_DSI0 = 1u << 4;
    static constexpr Types::U32 IRQ_SOURCE_DSI1 = 1u << 5;

    static constexpr Types::U64 MDP_HW_VERSION = 0x0000ull;
    static constexpr Types::U64 MDP_DISP_INTF_SEL = 0x0004ull;
    static constexpr Types::U64 MDP_INTR2_EN = 0x0008ull;
    static constexpr Types::U64 MDP_INTR2_STATUS = 0x000Cull;
    static constexpr Types::U64 MDP_INTR_EN = 0x0010ull;
    static constexpr Types::U64 MDP_INTR_STATUS = 0x0014ull;
    static constexpr Types::U64 MDP_INTR_CLEAR = 0x0018ull;
    static constexpr Types::U64 MDP_HIST_INTR_EN = 0x001Cull;
    static constexpr Types::U64 MDP_HIST_INTR_STATUS = 0x0020ull;
    static constexpr Types::U64 MDP_HIST_INTR_CLEAR = 0x0024ull;
    static constexpr Types::U64 MDP_INTR2_CLEAR = 0x002Cull;
    static constexpr Types::U64 MDP_INTF_INTR_EN = 0x01C0ull;
    static constexpr Types::U64 MDP_INTF_INTR_STATUS = 0x01C4ull;
    static constexpr Types::U64 MDP_INTF_INTR_CLEAR = 0x01C8ull;
    static constexpr Types::U64 MDP_PERIPH_TOP0 = 0x0380ull;
    static constexpr Types::U64 MDP_TOP_WINDOW = 0x1000ull;
    static constexpr Types::U32 MDP_TOP_WORDS = 0x488u / 4u;

    static constexpr Types::U64 MDP_CTL0_OFFSET = 0x15000ull;
    static constexpr Types::U64 MDP_CTL_STRIDE = 0x1000ull;
    static constexpr Types::U32 MDP_CTL_COUNT = 6u;
    static constexpr Types::U32 MDP_CTL_WORDS = 0x1000u / 4u;
    static constexpr Types::U64 CTL_LAYER = 0x0000ull;
    static constexpr Types::U64 CTL_LAYER_LM5 = 0x0024ull;
    static constexpr Types::U64 CTL_TOP = 0x0014ull;
    static constexpr Types::U64 CTL_FLUSH = 0x0018ull;
    static constexpr Types::U64 CTL_START = 0x001Cull;
    static constexpr Types::U64 CTL_SW_RESET = 0x0030ull;
    static constexpr Types::U64 CTL_LAYER_EXT = 0x0040ull;
    static constexpr Types::U64 CTL_LAYER_EXT2 = 0x0070ull;
    static constexpr Types::U64 CTL_LAYER_EXT3 = 0x00A0ull;
    static constexpr Types::U64 CTL_LAYER_EXT4 = 0x00B8ull;
    static constexpr Types::U64 CTL_PREPARE = 0x00D0ull;
    static constexpr Types::U64 CTL_INTF_ACTIVE = 0x00F4ull;
    static constexpr Types::U64 CTL_FETCH_PIPE_ACTIVE = 0x00FCull;
    static constexpr Types::U32 CTL_TOP_COMMAND_MODE = 1u << 17;
    static constexpr Types::U32 CTL_MIXER_BORDER_OUT = 1u << 24;
    static constexpr Types::U32 CTL_LAYER_WORDS = 5u;

    static constexpr Types::U64 MDP_LM0_OFFSET = 0x44000ull;
    static constexpr Types::U64 MDP_LM_STRIDE = 0x1000ull;
    static constexpr Types::U32 MDP_LM_COUNT = 6u;
    static constexpr Types::U32 LM_WORDS = 0x400u / 4u;
    static constexpr Types::U64 LM_OP_MODE = 0x0000ull;
    static constexpr Types::U64 LM_OUT_SIZE = 0x0004ull;
    static constexpr Types::U64 LM_BORDER_COLOR_0 = 0x0008ull;
    static constexpr Types::U64 LM_BORDER_COLOR_1 = 0x0010ull;
    static constexpr Types::U32 LM_OP_MODE_RIGHT_MIXER = 1u << 31;
    static constexpr Types::U32 LM_BLEND_STAGES = 11u;
    static constexpr Types::U64 LM_BLEND_STAGE_BASES[LM_BLEND_STAGES] =
    {
        0x020ull, 0x038ull, 0x050ull, 0x068ull, 0x080ull, 0x098ull, 0x0B0ull, 0x0C8ull, 0x0E0ull, 0x0F8ull, 0x110ull
    };
    static constexpr Types::U64 LM_BLEND_OP = 0x00ull;
    static constexpr Types::U64 LM_BLEND_CONST_ALPHA = 0x04ull;
    static constexpr Types::U64 LM_FILL_COLOR_0 = 0x08ull;
    static constexpr Types::U64 LM_FILL_COLOR_1 = 0x0Cull;
    static constexpr Types::U64 LM_FILL_SIZE = 0x10ull;
    static constexpr Types::U64 LM_FILL_XY = 0x14ull;
    static constexpr Types::U32 LM_BLEND_COLOR_FILL = 1u << 16;

    static constexpr Types::U64 MDP_INTF0_OFFSET = 0x34000ull;
    static constexpr Types::U64 MDP_INTF_STRIDE = 0x1000ull;
    static constexpr Types::U32 MDP_INTF_COUNT = 4u;
    static constexpr Types::U32 MDP_INTF_WORDS = 0x1000u / 4u;
    static constexpr Types::U32 PRIMARY_INTF_INDEX = 1u;
    static constexpr Types::U32 VSYNC_BIT_BASE = 25u;
    static constexpr Types::U32 VSYNC_BIT_STEP = 2u;
    static constexpr Types::U64 INTF_TIMING_ENGINE_EN = 0x0000ull;
    static constexpr Types::U64 INTF_CONFIG = 0x0004ull;
    static constexpr Types::U64 INTF_HSYNC_CTL = 0x0008ull;
    static constexpr Types::U64 INTF_VSYNC_PERIOD_F0 = 0x000Cull;
    static constexpr Types::U64 INTF_DISPLAY_V_START_F0 = 0x001Cull;
    static constexpr Types::U64 INTF_DISPLAY_V_END_F0 = 0x0024ull;
    static constexpr Types::U64 INTF_ACTIVE_V_START_F0 = 0x002Cull;
    static constexpr Types::U64 INTF_ACTIVE_V_END_F0 = 0x0034ull;
    static constexpr Types::U64 INTF_DISPLAY_HCTL = 0x003Cull;
    static constexpr Types::U64 INTF_ACTIVE_HCTL = 0x0040ull;
    static constexpr Types::U64 INTF_POLARITY_CTL = 0x0050ull;
    static constexpr Types::U64 INTF_STATUS = 0x006Cull;
    static constexpr Types::U64 INTF_FRAME_LINE_COUNT_EN = 0x00A8ull;
    static constexpr Types::U64 INTF_FRAME_COUNT = 0x00ACull;
    static constexpr Types::U64 INTF_LINE_COUNT = 0x00B0ull;
    // SM8550 qcom,sde-intf-tear-irq-off: interface base + 0x800.
    static constexpr Types::U64 INTF_INTR_EN = 0x0800ull;
    static constexpr Types::U64 INTF_INTR_STATUS = 0x0804ull;
    static constexpr Types::U64 INTF_INTR_CLEAR = 0x0808ull;
    static constexpr Types::U64 INTF_MUX = 0x025Cull;
    static constexpr Types::U64 INTF_TEAR_CHECK_EN = 0x0284ull;
    static constexpr Types::U64 INTF_TEAR_SYNC_CONFIG_VSYNC = 0x0288ull;
    static constexpr Types::U64 INTF_TEAR_SYNC_CONFIG_HEIGHT = 0x028Cull;
    static constexpr Types::U64 INTF_TEAR_VSYNC_INIT_VAL = 0x0294ull;
    static constexpr Types::U32 TEAR_LINE_MASK = 0xFFFFu;
    static constexpr Types::U32 TEAR_VSYNC_COUNT_MASK = 0x7FFFFu;
    static constexpr Types::U64 TEAR_VSYNC_CLOCK_HZ = 19200000ull;
    static constexpr Types::U32 INTF_TEAR_WR_PTR = 1u << 1;
    static constexpr Types::U32 INTF_TEAR_RD_PTR = 1u << 2;
    static constexpr Types::U32 INTF_TEAR_DETECTED = 1u << 3;
    static constexpr Types::U64 INTF_VSYNC_TIMESTAMP_CTRL = 0x0210ull;
    static constexpr Types::U64 INTF_VSYNC_TIMESTAMP0 = 0x0214ull;
    static constexpr Types::U64 INTF_VSYNC_TIMESTAMP1 = 0x0218ull;
    static constexpr Types::U64 INTF_MDP_VSYNC_TIMESTAMP0 = 0x021Cull;
    static constexpr Types::U64 INTF_MDP_VSYNC_TIMESTAMP1 = 0x0220ull;
    static constexpr Types::U64 INTF_STATUS_V1 = 0x026Cull;
    static constexpr Types::U64 INTF_TEAR_LINE_COUNT = 0x02B0ull;
    static constexpr Types::U32 INTF_LINE_COUNT_STEP = 17u;

    static constexpr Types::U64 MDP_PP0_OFFSET = 0x69000ull;
    static constexpr Types::U64 MDP_PP_STRIDE = 0x1000ull;
    static constexpr Types::U32 MDP_PP_COUNT = 6u;
    static constexpr Types::U32 MDP_PP_WORDS = 0x1000u / 4u;

    static constexpr Types::U32 SSPP_COUNT = 10u;
    static constexpr Types::U64 SSPP_SPAN = 0x2000ull;
    static constexpr Types::U64 SSPP_SRC_SIZE = 0x0000ull;
    static constexpr Types::U64 SSPP_SRC_IMG_SIZE = 0x0004ull;
    static constexpr Types::U64 SSPP_SRC_XY = 0x0008ull;
    static constexpr Types::U64 SSPP_OUT_SIZE = 0x000Cull;
    static constexpr Types::U64 SSPP_OUT_XY = 0x0010ull;
    static constexpr Types::U64 SSPP_SRC0_ADDR = 0x0014ull;
    static constexpr Types::U64 SSPP_SRC1_ADDR = 0x0018ull;
    static constexpr Types::U64 SSPP_SRC2_ADDR = 0x001Cull;
    static constexpr Types::U64 SSPP_SRC3_ADDR = 0x0020ull;
    static constexpr Types::U64 SSPP_SRC_YSTRIDE0 = 0x0024ull;
    static constexpr Types::U64 SSPP_SRC_YSTRIDE1 = 0x0028ull;
    static constexpr Types::U64 SSPP_SRC_FORMAT = 0x0030ull;
    static constexpr Types::U64 SSPP_SRC_UNPACK_PATTERN = 0x0034ull;
    static constexpr Types::U64 SSPP_SRC_OP_MODE = 0x0038ull;
    static constexpr Types::U64 SSPP_SRC_CONSTANT_COLOR = 0x003Cull;
    static constexpr Types::U64 SSPP_UBWC_STATIC_CTRL = 0x0044ull;
    static constexpr Types::U64 SSPP_FETCH_CONFIG = 0x0048ull;
    static constexpr Types::U64 SSPP_SRC_ADDR_SW_STATUS = 0x0070ull;
    static constexpr Types::U64 SSPP_UBWC_STATS_DATA = 0x0080ull;
    static constexpr Types::U64 SSPP_DECIMATION_CONFIG = 0x00B4ull;
    static constexpr Types::U64 SSPP_UBWC_STATS_DATA_REC1 = 0x00B8ull;
    static constexpr Types::U64 SSPP_META_ERROR_STATUS = 0x012Cull;
    static constexpr Types::U64 SSPP_UBWC_ERROR_STATUS = 0x0138ull;
    static constexpr Types::U64 SSPP_OUT_SIZE_REC1 = 0x0160ull;
    static constexpr Types::U64 SSPP_OUT_XY_REC1 = 0x0164ull;
    static constexpr Types::U64 SSPP_SRC_XY_REC1 = 0x0168ull;
    static constexpr Types::U64 SSPP_SRC_SIZE_REC1 = 0x016Cull;
    static constexpr Types::U64 SSPP_MULTIRECT_OPMODE = 0x0170ull;
    static constexpr Types::U64 SSPP_SRC_FORMAT_REC1 = 0x0174ull;
    static constexpr Types::U64 SSPP_SRC_UNPACK_PATTERN_REC1 = 0x0178ull;
    static constexpr Types::U64 SSPP_SRC_OP_MODE_REC1 = 0x017Cull;
    static constexpr Types::U64 SSPP_SRC_CONSTANT_COLOR_REC1 = 0x0180ull;
    static constexpr Types::U64 SSPP_META_ERROR_STATUS_REC1 = 0x01C4ull;
    static constexpr Types::U64 SSPP_UBWC_ERROR_STATUS_REC1 = 0x01C8ull;
    static constexpr Types::U64 SSPP_CLK_STATUS = 0x0334ull;
    static constexpr Types::U64 SSPP_VIG_CSC_10BIT = 0x1A00ull;
    static constexpr Types::U32 SSPP_CSC_WORDS = 18u;
    static constexpr Types::U32 SSPP_WORDS = static_cast<Types::U32>(SSPP_SPAN / 4ull);
    static constexpr Types::U32 PIPE_REPORT_FIRST_WORD = 0x200u / 4u;
    static constexpr Types::U32 SSPP_VIG_COUNT = 4u;
    static constexpr Types::U32 SSPP_RECTS = 2u;

    static constexpr Types::U32 VBIF_WORDS = 0x2008u / 4u;
    static constexpr Types::U64 VBIF_XIN_HALT_CTRL0 = 0x0200ull;
    static constexpr Types::U64 VBIF_XIN_HALT_CTRL1 = 0x0204ull;
    static constexpr Types::U64 VBIF_AXI_HALT_CTRL0 = 0x0208ull;
    static constexpr Types::U64 VBIF_AXI_HALT_CTRL1 = 0x020Cull;
    static constexpr Types::U32 VBIF_XIN_HALT_ACK_SHIFT = 16u;

    static constexpr Types::U32 DSI_COUNT = 2u;
    static constexpr Types::U32 DSI_WORDS = 0x1000u / 4u;
    static constexpr Types::U64 DSI_HW_VERSION = 0x0000ull;
    static constexpr Types::U32 DSI_HW_VERSION_VALUE = 0x20040002u;
    static constexpr Types::U64 DSI_CTRL = 0x0004ull;
    static constexpr Types::U64 DSI_STATUS = 0x0008ull;
    static constexpr Types::U64 DSI_FIFO_STATUS = 0x000Cull;
    static constexpr Types::U32 DSI_FIFO_EMPTY_MASK = (1u << 12) | (1u << 16) | (1u << 20) | (1u << 24) | (1u << 28);
    static constexpr Types::U32 DSI_FIFO_STATUS_VALUE = DSI_FIFO_EMPTY_MASK;
    static constexpr Types::U64 DSI_READBACK_DATA = 0x006Cull;
    static constexpr Types::U64 DSI_READBACK_CTRL = 0x01D4ull;
    static constexpr Types::U64 DSI_COMMAND_MODE_MDP_CTRL = 0x0040ull;
    static constexpr Types::U64 DSI_COMMAND_MODE_MDP_CTRL2 = 0x01B4ull;
    static constexpr Types::U64 DSI_COMPRESSION_MODE_CTRL = 0x02A8ull;
    static constexpr Types::U64 DSI_COMPRESSION_MODE_CTRL2 = 0x02ACull;
    static constexpr Types::U32 DSI_COMPRESSION_ENABLE = 1u << 0;
    static constexpr Types::U32 DSI_COMPRESSION_PACKETS_SHIFT = 6u;
    static constexpr Types::U64 DSI_COMMAND_MODE_MDP_STREAM0_CTRL = 0x0058ull;
    static constexpr Types::U64 DSI_COMMAND_MODE_MDP_STREAM0_TOTAL = 0x005Cull;
    static constexpr Types::U32 DSI_CTRL_LANE_SHIFT = 4u;
    static constexpr Types::U32 DSI_CTRL_LANE_MASK = 0xFu;
    static constexpr Types::U64 DSI_LANE_BIT_RATE_HZ = 951080000ull;
    static constexpr Types::U32 DSI_PIXEL_CLOCK_BYTES = 3u;
    static constexpr Types::U32 DSI_LONG_PACKET_OVERHEAD_BYTES = 6u;
    static constexpr Types::U64 DSI_ACK_ERR_STATUS = 0x0068ull;
    static constexpr Types::U64 DSI_CMD_MODE_DMA_SW_TRIGGER = 0x0090ull;
    static constexpr Types::U64 DSI_MISR_CMD_CTRL = 0x00A0ull;
    static constexpr Types::U64 DSI_MISR_VIDEO_CTRL = 0x00A4ull;
    static constexpr Types::U64 DSI_LANE_STATUS = 0x00A8ull;
    static constexpr Types::U32 DSI_LANE_STATUS_VALUE = 0x00001F00u;
    static constexpr Types::U64 DSI_LANE_SWAP_CTRL = 0x00B0ull;
    static constexpr Types::U64 DSI_DLN0_PHY_ERR = 0x00B4ull;
    static constexpr Types::U64 DSI_HS_TIMER_CTRL = 0x00BCull;
    static constexpr Types::U64 DSI_TIMEOUT_STATUS = 0x00C0ull;
    static constexpr Types::U64 DSI_INT_CTRL = 0x0110ull;
    static constexpr Types::U32 DSI_INT_DMA_DONE_STATUS = 1u << 0;
    static constexpr Types::U32 DSI_INT_DMA_DONE_ENABLE = 1u << 1;
    static constexpr Types::U64 DSI_SOFT_RESET = 0x0118ull;
    static constexpr Types::U64 DSI_PHY_SW_RESET = 0x012Cull;

    static constexpr Types::U32 DSI_PHY_WORDS = 0xA00u / 4u;
    static constexpr Types::U64 DSI_PHY_PLL_CNTRL = 0x003Cull;
    static constexpr Types::U64 DSI_PHY_ULPS_ENTRY = 0x00A4ull;
    static constexpr Types::U64 DSI_PHY_ULPS_EXIT = 0x00A8ull;
    static constexpr Types::U64 DSI_PHY_LANE_ULPS_STATUS = 0x0148ull;
    static constexpr Types::U64 DSI_PHY_LANE_STOP_STATUS = 0x014Cull;
    static constexpr Types::U32 DSI_PHY_LANE_MASK = 0x3Fu;
    static constexpr Types::U64 DSI_PHY_CMN_PHY_STATUS = 0x0140ull;
    static constexpr Types::U64 DSI_PHY_PLL_BASE = 0x0500ull;
    static constexpr Types::U64 DSI_PHY_PLL_COMMON_STATUS_ONE = 0x06B0ull;
    static constexpr Types::U64 DSI_PHY_PLL_COMMON_STATUS_TWO = 0x06B4ull;
    static constexpr Types::U32 DSI_PHY_READY = 1u << 0;

    static constexpr Types::U32 RSC_WORDS = 0x4000u / 4u;
    static constexpr Types::U64 RSC_WRAPPER_CTRL = 0x0000ull;
    static constexpr Types::U32 RSC_MODE2_EN = 1u << 3;
    static constexpr Types::U64 RSC_PWR_CTRL = 0x0024ull;
    static constexpr Types::U32 RSC_PWR_COLLAPSED = 1u << 12;
    static constexpr Types::U64 RSC_WRAPPER_DEBUG_CTRL2 = 0x0050ull;
    static constexpr Types::U32 RSC_BWI_STATUS_DONE = 1u << 14;

    Types::Status RegisterAll();
    void Shutdown();

    bool IsRegistered();

    Types::U32 RegionCount();
    const char* RegionName(Types::U32 index);
    bool RegionExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size);

    Irq::Line InterruptLine();

    void ServiceVsync();
    void TriggerVsync();

    void StartEngine(std::mutex& deviceMutex);
    void StopEngine();
    bool EngineActive();
    Types::U64 TransferLineNanos();

    Types::U32 FrameCount();
    Types::U64 VsyncTimestamp();
    Types::U32 InterruptStatus();
    Types::U32 InterruptEnable();

    bool TimingEngineEnabled(Types::U32 intfIndex);
    bool IntfMode(Types::U32 intfIndex, Types::U32& width, Types::U32& height);
    void ScanoutGeometry(Types::U32& width, Types::U32& height);

    static constexpr Types::U32 MAX_LAYERS = SSPP_COUNT * SSPP_RECTS + MDP_LM_COUNT * LM_BLEND_STAGES;
    static constexpr Types::U32 BASE_STAGE = 1u;

    enum class LayerKind : Types::U8
    {
        Pipe = 0,
        ColorFill
    };

    struct Layer
    {
        LayerKind kind;
        Types::U32 mixer;
        Types::U32 pipe;
        Types::U32 rect;
        Types::U32 stage;
        Types::U64 colorAddress;
        Types::U64 metaAddress;
        Types::U32 colorPitch;
        Types::U32 metaPitch;
        Types::U64 chromaAddress;
        Types::U64 chromaMetaAddress;
        Types::U32 chromaPitch;
        Types::U32 chromaMetaPitch;
        Types::U32 csc[SSPP_CSC_WORDS];
        Types::U32 format;
        Types::U32 unpack;
        Types::U32 opMode;
        Types::U32 fetchConfig;
        Types::U32 srcX;
        Types::U32 srcY;
        Types::U32 srcWidth;
        Types::U32 srcHeight;
        Types::U32 outX;
        Types::U32 outY;
        Types::U32 outWidth;
        Types::U32 outHeight;
        Types::U32 constantColor;
        Types::U32 secureStatus;
        Types::U32 decimation;
        Types::U32 blendOp;
        Types::U32 foregroundAlpha;
        Types::U32 backgroundAlpha;
        Types::U32 fillColor0;
        Types::U32 fillColor1;
    };

    struct Mixer
    {
        Types::U32 index;
        Types::U32 opMode;
        Types::U32 width;
        Types::U32 height;
        Types::U32 originX;
        Types::U32 borderColor0;
        Types::U32 borderColor1;
        bool borderOut;
    };

    struct Composition
    {
        Types::U64 commitCount;
        Types::U64 commitNanos;
        Types::U32 ctl;
        Types::U32 ctlTop;
        Types::U32 width;
        Types::U32 height;
        Types::U32 mixerCount;
        Mixer mixers[MDP_LM_COUNT];
        Types::U32 layerCount;
        Layer layers[MAX_LAYERS];
    };

    Types::U64 CommitCount();
    Types::U64 LinkTransferNanos();
    Types::U64 LastCommitNanos();
    std::string PanelPowerReport();
    std::string PipeRegisterReport(Types::U32 pipe);
    float PanelLuminance();
    Types::U64 QueuedSequence();
    Types::U64 ComposedSequence();
    Types::U64 ComposedCommit();
    Types::U64 WaitComposed(Types::U64 seenSequence, Types::U64 timeoutNanos);
    Types::Status ReadComposed(Composition& composition, Types::U8* rgba, Types::U64 capacity, Scanout::Report& report,
                               Types::U64& sequence);
    bool LatchedComposition(Composition& composition);
    bool DisplayComposition(Composition& composition);
    Types::Status ReadDisplay(const Composition& composition, Types::U8* rgba, Types::U64 capacity, Scanout::Report& report);

    // The selected S6E3FAC panel retains pixels outside a DCS update region.
    static constexpr Types::U32 DCS_PANEL_WIDTH = 1080u;
    static constexpr Types::U32 DCS_PANEL_HEIGHT = 2340u;
    static constexpr Types::U32 DCS_PANEL_BYTES = DCS_PANEL_WIDTH * DCS_PANEL_HEIGHT * 4u;
    static constexpr Types::U32 PANEL_SAMPLE_STRIDE_BYTES = 4u * 997u;
    static constexpr Types::U8 PANEL_POWER_LIT = 0x14u;
    static constexpr Types::U8 PANEL_HLPM_LEVEL_MASK = 0x07u;
    static constexpr Types::U32 PANEL_BRIGHTNESS_MAX = 0x7FFu;
    static constexpr Types::U32 PANEL_PEAK_NITS = 1000u;
    static constexpr Types::U32 PANEL_REFERENCE_NITS = 200u;
    static constexpr Types::U32 PANEL_HLPM_NITS = 30u;
    static constexpr Types::U32 DSI_COMMAND_BYTES = 4096u;
    struct PanelState
    {
        Types::U8 pixels[DCS_PANEL_BYTES];
        Types::U8 fifo[DSI_COUNT][DSI_COMMAND_BYTES];
        Types::U32 fifoLength[DSI_COUNT];
        Types::U8 registers[DSI_COUNT][256][256];
        Types::U16 registerOffset[DSI_COUNT][256];
        Types::U16 returnBytes[DSI_COUNT];
        Types::U32 x, y, width, height, roiMask;
        Types::U32 status;
        Types::U32 valid;
    };

    static constexpr Types::U32 SCANOUT_CACHE_PAGES = 256u;
    static constexpr Types::U32 SOURCE_SNAPSHOT_SLOTS = 3u;
    static constexpr Types::U32 SOURCE_SNAPSHOT_SPANS = 64u;
    static constexpr Types::U64 SOURCE_SNAPSHOT_MAX_SPAN_BYTES = 0x4000000ull;

    struct SourcePage
    {
        Smmu::Mapping mapping;
        Types::GuestPhys physical;
        bool readable;
    };

    struct SourceSpan
    {
        Types::U64 firstPage;
        Types::U64 pageCount;
        Types::U64 pageIndex;
    };

    struct SourceSnapshot
    {
        Types::U32 spanCount;
        SourceSpan spans[SOURCE_SNAPSHOT_SPANS];
        std::vector<SourcePage> pages;
        std::vector<Types::U8> bytes;
    };

    struct ScanoutPageCache
    {
        Types::U64 page[SCANOUT_CACHE_PAGES];
        Types::GuestPhys physical[SCANOUT_CACHE_PAGES];
        Smmu::Mapping mapping[SCANOUT_CACHE_PAGES];
        bool valid[SCANOUT_CACHE_PAGES];
        const SourceSnapshot* snapshot;
    };

    void ClearSourceSnapshot(SourceSnapshot& snapshot);
    bool CaptureSourceSpan(SourceSnapshot& snapshot, Types::U64 deviceAddress, Types::U64 length);
    Types::U64 SourceSnapshotBytes(const SourceSnapshot& snapshot);

    Smmu::Mapping ScanoutPhysical(Types::U64 deviceAddress, Types::GuestPhys& physical);
    const Types::U8* MapScanout(ScanoutPageCache* cache, Types::U64 deviceAddress, Types::U64 length, Smmu::Mapping& mapping,
                                Types::GuestPhys& physical);
    Types::U32 FetchScanout(Types::U64 deviceAddress, Types::U8* destination, Types::U64 length, Types::U8* reachable,
                            Smmu::Mapping& firstMapping, Types::GuestPhys& firstPhysical);
    Types::U32 FetchScanoutCached(ScanoutPageCache& cache, Types::U64 deviceAddress, Types::U8* destination, Types::U64 length,
                                  Types::U8* reachable, Smmu::Mapping& firstMapping, Types::GuestPhys& firstPhysical);

    Types::U32 TranslatedScanoutPages();
    Types::U32 UnreachableScanoutPages();

    bool RscCollapsed();
    Types::U32 DsiInterruptControl(Types::U32 controller);

    struct PendingTransfer
    {
        Types::U64 deadline;
        Types::U32 interfaces;
        Types::U32 pingpongs;
    };

    struct SavedState
    {
        PanelState panel;
        PendingTransfer transfers[MDP_CTL_COUNT];
        Types::U64 vsyncTimestamp;
        Types::U64 nextVsyncNanos;
        Types::U64 commitCount;
        Types::U64 commitNanos;
        Types::U32 mdpTopRegs[MDP_TOP_WORDS];
        Types::U32 ctlRegs[MDP_CTL_COUNT][MDP_CTL_WORDS];
        Types::U32 intfRegs[MDP_INTF_COUNT][MDP_INTF_WORDS];
        Types::U32 ppRegs[MDP_PP_COUNT][MDP_PP_WORDS];
        Types::U32 vbifRegs[VBIF_WORDS];
        Types::U32 dsiRegs[DSI_COUNT][DSI_WORDS];
        Types::U32 dsiPhyRegs[DSI_COUNT][DSI_PHY_WORDS];
        Types::U32 rscRegs[RSC_WORDS];
        Types::U32 ssppRegs[SSPP_COUNT][SSPP_WORDS];
        Types::U32 lmRegs[MDP_LM_COUNT][LM_WORDS];
        Types::U32 latchedSspp[SSPP_COUNT][SSPP_WORDS];
        Types::U32 latchedLm[MDP_LM_COUNT][LM_WORDS];
        Types::U32 latchedCtl[MDP_CTL_WORDS];
        Types::U32 latchedCtlIndex;
        Types::U32 intrEnable;
        Types::U32 intrStatus;
        Types::U32 intr2Enable;
        Types::U32 intr2Status;
        Types::U32 intfIntrEnable[MDP_INTF_COUNT];
        Types::U32 intfIntrStatus[MDP_INTF_COUNT];
        Types::U32 intfTimingEnable[MDP_INTF_COUNT];
        Types::U32 mdpIntfIntrEnable;
        Types::U32 frameCount;
        Types::U32 rscCollapsed;
        Types::U32 dsiPortIndex[DSI_COUNT];
        Types::U32 phyPortIndex[DSI_COUNT];
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
