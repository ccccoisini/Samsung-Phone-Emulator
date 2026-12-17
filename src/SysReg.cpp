#include "SysReg.hpp"

#include "Clock.hpp"

#include <algorithm>
#include <cstring>

static constexpr Types::U32 OP0_SHIFT = 14;
static constexpr Types::U32 OP1_SHIFT = 11;
static constexpr Types::U32 CRN_SHIFT = 7;
static constexpr Types::U32 CRM_SHIFT = 3;

static constexpr Types::U8 KIND_STORAGE = 0;
static constexpr Types::U8 KIND_CONSTANT = 1;
static constexpr Types::U8 KIND_SPECIAL = 2;
static constexpr Types::U8 KIND_EXTERNAL = 3;

static constexpr Types::U8 FLAG_NONE = 0;
static constexpr Types::U8 FLAG_READ_ONLY = 1;
static constexpr Types::U8 FLAG_WRITE_ONLY = 2;

static constexpr Types::U32 INVALID_INDEX = 0xFFFFFFFFu;
static constexpr Types::U32 HANDLER_CAPACITY = 64;

struct SysRegEntry
{
    Types::U32 encoding;
    const char* name;
    Types::U64 value;
    Types::U8 minEl;
    Types::U8 kind;
    Types::U8 flags;
    SysReg::ReadHandler read = nullptr;
    SysReg::WriteHandler write = nullptr;
};

static constexpr Types::U32 EncodeRegister(Types::U8 op0, Types::U8 op1, Types::U8 crn, Types::U8 crm, Types::U8 op2)
{
    return (Types::U32(op0) << OP0_SHIFT) | (Types::U32(op1) << OP1_SHIFT) | (Types::U32(crn) << CRN_SHIFT)
        | (Types::U32(crm) << CRM_SHIFT) | Types::U32(op2);
}

static constexpr Types::U64 ID_AA64PFR0_BASE = 0x1201111120111112ull;
static constexpr Types::U64 ID_AA64PFR0_AMU_MASK = 0x0000F00000000000ull;
static constexpr Types::U64 ID_AA64PFR0_MPAM_MASK = 0x00000F0000000000ull;
static constexpr Types::U64 ID_AA64PFR0_SVE_MASK = 0x0000000F00000000ull;
static constexpr Types::U64 ID_AA64PFR0_VALUE =
    ID_AA64PFR0_BASE & ~(ID_AA64PFR0_AMU_MASK | ID_AA64PFR0_MPAM_MASK | ID_AA64PFR0_SVE_MASK);
static constexpr Types::U64 ID_AA64PFR1_BASE = 0x0000000000000221ull;
static constexpr Types::U64 ID_AA64PFR1_MTE_MASK = 0x0000000000000F00ull;
static constexpr Types::U64 ID_AA64PFR1_MTE_VALUE = 0x0000000000000100ull;
static constexpr Types::U64 ID_AA64PFR1_VALUE = (ID_AA64PFR1_BASE & ~ID_AA64PFR1_MTE_MASK) | ID_AA64PFR1_MTE_VALUE;
static constexpr Types::U64 ID_AA64ISAR0_BASE = 0x0221111110212120ull;
static constexpr Types::U64 ID_AA64ISAR0_RDM_MASK = 0x00000000F0000000ull;
static constexpr Types::U64 ID_AA64ISAR0_SM3_SM4_MASK = 0x00000FF000000000ull;
static constexpr Types::U64 ID_AA64ISAR0_FHM_MASK = 0x000F000000000000ull;
static constexpr Types::U64 ID_AA64ISAR0_VALUE =
    ID_AA64ISAR0_BASE & ~(ID_AA64ISAR0_RDM_MASK | ID_AA64ISAR0_SM3_SM4_MASK | ID_AA64ISAR0_FHM_MASK);
static constexpr Types::U64 ID_AA64ISAR1_BASE = 0x0010111101211052ull;
static constexpr Types::U64 ID_AA64ISAR1_BF16_MASK = 0x0000F00000000000ull;
static constexpr Types::U64 ID_AA64ISAR1_APA_MASK = 0x00000000000000F0ull;
static constexpr Types::U64 ID_AA64ISAR1_APA_VALUE = 0x0000000000000010ull;
static constexpr Types::U64 ID_AA64ISAR1_VALUE =
    (ID_AA64ISAR1_BASE & ~(ID_AA64ISAR1_BF16_MASK | ID_AA64ISAR1_APA_MASK)) | ID_AA64ISAR1_APA_VALUE;
static constexpr Types::U64 ID_AA64ISAR2_VALUE = 0x0000000000000000ull;
static constexpr Types::U64 ID_AA64MMFR0_VALUE = 0x0000022200101122ull;
static constexpr Types::U64 ID_AA64MMFR1_BASE = 0x0000000010212122ull;
static constexpr Types::U64 ID_AA64MMFR1_LO_MASK = 0x00000000000F0000ull;
static constexpr Types::U64 ID_AA64MMFR1_VALUE = ID_AA64MMFR1_BASE & ~ID_AA64MMFR1_LO_MASK;
static constexpr Types::U64 ID_AA64MMFR2_VALUE = 0x1221011110101011ull;
static constexpr Types::U64 ID_AA64ZFR0_VALUE = 0x0000110100110021ull;
static constexpr Types::U64 ID_AA64DFR0_VALUE = 0x0000000010305408ull;
static constexpr Types::U64 MIDR_VALUE = 0x00000000412FD471ull;
static constexpr Types::U64 CTR_VALUE = 0x000000008444C004ull;
static constexpr Types::U64 CLIDR_VALUE = 0x0000000082000023ull;
static constexpr Types::U64 DCZID_VALUE = 0x0000000000000004ull;
static constexpr Types::U64 PAR_RESET_VALUE = 0x0000000000000801ull;
static constexpr Types::U64 MVFR0_VALUE = 0x0000000010110222ull;
static constexpr Types::U64 MVFR1_VALUE = 0x0000000013211111ull;
static constexpr Types::U64 MVFR2_VALUE = 0x0000000000000043ull;
static constexpr Types::U64 PMCR_RESET_VALUE = 0x0000000041013000ull;
static constexpr Types::U64 SCTLR_EL1_RESET_VALUE = 0x0000000030D00800ull;
static constexpr Types::U64 SCTLR_EL2_RESET_VALUE = 0x0000000030C50830ull;
static constexpr Types::U64 SCTLR_EL3_RESET_VALUE = 0x0000000030C50830ull;
static constexpr Types::U64 OSLSR_RESET_VALUE = 0x0000000000000008ull;
static constexpr Types::U64 CCSIDR_L1_DATA_VALUE = 0x00000000700FE01Aull;
static constexpr Types::U64 CCSIDR_L1_INSTRUCTION_VALUE = 0x00000000201FE01Aull;
static constexpr Types::U64 CCSIDR_L2_VALUE = 0x00000000707FE03Aull;

static constexpr Types::U64 MPIDR_RES1 = 0x0000000080000000ull;
static constexpr Types::U32 MPIDR_AFF1_SHIFT = 8;

static constexpr Types::U64 AMCFGR_VALUE = 0x0000000000003F03ull;
static constexpr Types::U64 AMCGCR_VALUE = 0x0000000000000004ull;
static constexpr Types::U64 AMCNTEN0_RESET_VALUE = 0x000000000000000Full;
static constexpr Types::U64 AMU_CYCLES_PER_INSTRUCTION = 2;
static constexpr Types::U32 AMU_STALL_SHIFT = 3;

static constexpr Types::U32 DAIF_SHIFT = 6;
static constexpr Types::U32 DAIF_MASK = 0x0F;
static constexpr Types::U32 CURRENT_EL_SHIFT = 2;
static constexpr Types::U32 PAN_SHIFT = 22;
static constexpr Types::U32 UAO_SHIFT = 23;
static constexpr Types::U32 SSBS_SHIFT = 12;
static constexpr Types::U32 TCO_SHIFT = 25;
static constexpr Types::U32 EL_MASK = 3;

static constexpr Types::U32 ENC_MIDR_EL1 = EncodeRegister(3, 0, 0, 0, 0);
static constexpr Types::U32 ENC_MPIDR_EL1 = EncodeRegister(3, 0, 0, 0, 5);
static constexpr Types::U32 ENC_CCSIDR_EL1 = EncodeRegister(3, 1, 0, 0, 0);
static constexpr Types::U32 ENC_CSSELR_EL1 = EncodeRegister(3, 2, 0, 0, 0);
static constexpr Types::U32 ENC_SP_EL0 = EncodeRegister(3, 0, 4, 1, 0);
static constexpr Types::U32 ENC_SP_EL1 = EncodeRegister(3, 4, 4, 1, 0);
static constexpr Types::U32 ENC_SP_EL2 = EncodeRegister(3, 6, 4, 1, 0);
static constexpr Types::U32 ENC_SPSEL = EncodeRegister(3, 0, 4, 2, 0);
static constexpr Types::U32 ENC_CURRENT_EL = EncodeRegister(3, 0, 4, 2, 2);
static constexpr Types::U32 ENC_PAN = EncodeRegister(3, 0, 4, 2, 3);
static constexpr Types::U32 ENC_UAO = EncodeRegister(3, 0, 4, 3, 0);
static constexpr Types::U32 ENC_NZCV = EncodeRegister(3, 3, 4, 2, 0);
static constexpr Types::U32 ENC_DAIF = EncodeRegister(3, 3, 4, 2, 1);
static constexpr Types::U32 ENC_SSBS = EncodeRegister(3, 3, 4, 2, 6);
static constexpr Types::U32 ENC_TCO = EncodeRegister(3, 3, 4, 2, 7);
static constexpr Types::U32 ENC_FPCR = EncodeRegister(3, 3, 4, 4, 0);
static constexpr Types::U32 ENC_FPSR = EncodeRegister(3, 3, 4, 4, 1);

static constexpr Types::U32 ENC_APIA_KEY_LO = EncodeRegister(3, 0, 2, 1, 0);
static constexpr Types::U32 ENC_APIA_KEY_HI = EncodeRegister(3, 0, 2, 1, 1);
static constexpr Types::U32 ENC_APIB_KEY_LO = EncodeRegister(3, 0, 2, 1, 2);
static constexpr Types::U32 ENC_APIB_KEY_HI = EncodeRegister(3, 0, 2, 1, 3);
static constexpr Types::U32 ENC_APDA_KEY_LO = EncodeRegister(3, 0, 2, 2, 0);
static constexpr Types::U32 ENC_APDA_KEY_HI = EncodeRegister(3, 0, 2, 2, 1);
static constexpr Types::U32 ENC_APDB_KEY_LO = EncodeRegister(3, 0, 2, 2, 2);
static constexpr Types::U32 ENC_APDB_KEY_HI = EncodeRegister(3, 0, 2, 2, 3);
static constexpr Types::U32 ENC_APGA_KEY_LO = EncodeRegister(3, 0, 2, 3, 0);
static constexpr Types::U32 ENC_APGA_KEY_HI = EncodeRegister(3, 0, 2, 3, 1);

static constexpr Types::U32 ENC_SPSR_EL1 = EncodeRegister(3, 0, 4, 0, 0);
static constexpr Types::U32 ENC_ELR_EL1 = EncodeRegister(3, 0, 4, 0, 1);
static constexpr Types::U32 ENC_SPSR_EL2 = EncodeRegister(3, 4, 4, 0, 0);
static constexpr Types::U32 ENC_ELR_EL2 = EncodeRegister(3, 4, 4, 0, 1);
static constexpr Types::U32 ENC_SPSR_EL12 = EncodeRegister(3, 5, 4, 0, 0);
static constexpr Types::U32 ENC_ELR_EL12 = EncodeRegister(3, 5, 4, 0, 1);
static constexpr Types::U32 ENC_SPSR_EL3 = EncodeRegister(3, 6, 4, 0, 0);
static constexpr Types::U32 ENC_ELR_EL3 = EncodeRegister(3, 6, 4, 0, 1);
static constexpr Types::U32 ENC_ESR_EL1 = EncodeRegister(3, 0, 5, 2, 0);
static constexpr Types::U32 ENC_ESR_EL2 = EncodeRegister(3, 4, 5, 2, 0);
static constexpr Types::U32 ENC_ESR_EL12 = EncodeRegister(3, 5, 5, 2, 0);
static constexpr Types::U32 ENC_ESR_EL3 = EncodeRegister(3, 6, 5, 2, 0);
static constexpr Types::U32 ENC_FAR_EL1 = EncodeRegister(3, 0, 6, 0, 0);
static constexpr Types::U32 ENC_FAR_EL2 = EncodeRegister(3, 4, 6, 0, 0);
static constexpr Types::U32 ENC_FAR_EL12 = EncodeRegister(3, 5, 6, 0, 0);
static constexpr Types::U32 ENC_FAR_EL3 = EncodeRegister(3, 6, 6, 0, 0);
static constexpr Types::U32 ENC_VBAR_EL1 = EncodeRegister(3, 0, 12, 0, 0);
static constexpr Types::U32 ENC_VBAR_EL2 = EncodeRegister(3, 4, 12, 0, 0);
static constexpr Types::U32 ENC_VBAR_EL12 = EncodeRegister(3, 5, 12, 0, 0);
static constexpr Types::U32 ENC_VBAR_EL3 = EncodeRegister(3, 6, 12, 0, 0);

static constexpr Types::U32 ENC_CNTPCTSS_EL0 = EncodeRegister(3, 3, 14, 0, 5);
static constexpr Types::U32 ENC_CNTVOFF_EL2 = EncodeRegister(3, 4, 14, 0, 3);
static constexpr Types::U32 ENC_CNTKCTL_EL1 = EncodeRegister(3, 0, 14, 1, 0);
static constexpr Types::U32 ENC_CNTKCTL_EL12 = EncodeRegister(3, 5, 14, 1, 0);
static constexpr Types::U32 ENC_CNTVCTSS_EL0 = EncodeRegister(3, 3, 14, 0, 6);

static constexpr Types::U32 ENC_AMEVCNTR00_EL0 = EncodeRegister(3, 3, 13, 4, 0);
static constexpr Types::U32 ENC_AMEVCNTR01_EL0 = EncodeRegister(3, 3, 13, 4, 1);
static constexpr Types::U32 ENC_AMEVCNTR02_EL0 = EncodeRegister(3, 3, 13, 4, 2);
static constexpr Types::U32 ENC_AMEVCNTR03_EL0 = EncodeRegister(3, 3, 13, 4, 3);
static constexpr Types::U32 ENC_AMCNTENCLR0_EL0 = EncodeRegister(3, 3, 13, 2, 4);
static constexpr Types::U32 ENC_AMCNTENSET0_EL0 = EncodeRegister(3, 3, 13, 2, 5);
static constexpr Types::U32 ENC_AMCNTENCLR1_EL0 = EncodeRegister(3, 3, 13, 3, 0);
static constexpr Types::U32 ENC_AMCNTENSET1_EL0 = EncodeRegister(3, 3, 13, 3, 1);

static constexpr Types::U32 ENC_PMCNTENSET_EL0 = EncodeRegister(3, 3, 9, 12, 1);
static constexpr Types::U32 ENC_PMCNTENCLR_EL0 = EncodeRegister(3, 3, 9, 12, 2);
static constexpr Types::U32 ENC_PMOVSCLR_EL0 = EncodeRegister(3, 3, 9, 12, 3);
static constexpr Types::U32 ENC_PMOVSSET_EL0 = EncodeRegister(3, 3, 9, 14, 3);
static constexpr Types::U32 ENC_PMINTENSET_EL1 = EncodeRegister(3, 0, 9, 14, 1);
static constexpr Types::U32 ENC_PMINTENCLR_EL1 = EncodeRegister(3, 0, 9, 14, 2);

static const SysRegEntry SYSREG_DESCRIPTORS[] =
{
    { ENC_MIDR_EL1, "MIDR_EL1", MIDR_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { ENC_MPIDR_EL1, "MPIDR_EL1", 0, 1, KIND_SPECIAL, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 0, 6), "REVIDR_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 1, 0, 0, 7), "AIDR_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { ENC_CCSIDR_EL1, "CCSIDR_EL1", 0, 1, KIND_SPECIAL, FLAG_READ_ONLY },
    { EncodeRegister(3, 1, 0, 0, 1), "CLIDR_EL1", CLIDR_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 1, 0, 0, 2), "CCSIDR2_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 1, 0, 0, 4), "GMID_EL1", 4, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { ENC_CSSELR_EL1, "CSSELR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 0, 0, 1), "CTR_EL0", CTR_VALUE, 0, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 3, 0, 0, 7), "DCZID_EL0", DCZID_VALUE, 0, KIND_CONSTANT, FLAG_READ_ONLY },

    { EncodeRegister(3, 0, 0, 1, 0), "ID_PFR0_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 1, 1), "ID_PFR1_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 1, 2), "ID_DFR0_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 1, 3), "ID_AFR0_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 1, 4), "ID_MMFR0_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 1, 5), "ID_MMFR1_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 1, 6), "ID_MMFR2_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 1, 7), "ID_MMFR3_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 2, 0), "ID_ISAR0_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 2, 1), "ID_ISAR1_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 2, 2), "ID_ISAR2_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 2, 3), "ID_ISAR3_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 2, 4), "ID_ISAR4_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 2, 5), "ID_ISAR5_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 2, 6), "ID_MMFR4_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 2, 7), "ID_ISAR6_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 3, 0), "MVFR0_EL1", MVFR0_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 3, 1), "MVFR1_EL1", MVFR1_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 3, 2), "MVFR2_EL1", MVFR2_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 3, 4), "ID_PFR2_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 3, 5), "ID_DFR1_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 3, 6), "ID_MMFR5_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },

    { EncodeRegister(3, 0, 0, 4, 0), "ID_AA64PFR0_EL1", ID_AA64PFR0_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 4, 1), "ID_AA64PFR1_EL1", ID_AA64PFR1_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 4, 2), "ID_AA64PFR2_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 4, 4), "ID_AA64ZFR0_EL1", ID_AA64ZFR0_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 4, 5), "ID_AA64SMFR0_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 5, 0), "ID_AA64DFR0_EL1", ID_AA64DFR0_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 5, 1), "ID_AA64DFR1_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 5, 4), "ID_AA64AFR0_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 5, 5), "ID_AA64AFR1_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 6, 0), "ID_AA64ISAR0_EL1", ID_AA64ISAR0_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 6, 1), "ID_AA64ISAR1_EL1", ID_AA64ISAR1_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 6, 2), "ID_AA64ISAR2_EL1", ID_AA64ISAR2_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 7, 0), "ID_AA64MMFR0_EL1", ID_AA64MMFR0_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 7, 1), "ID_AA64MMFR1_EL1", ID_AA64MMFR1_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 7, 2), "ID_AA64MMFR2_EL1", ID_AA64MMFR2_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 7, 3), "ID_AA64MMFR3_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 0, 7, 4), "ID_AA64MMFR4_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },

    { EncodeRegister(3, 0, 1, 0, 0), "SCTLR_EL1", SCTLR_EL1_RESET_VALUE, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 1, 0, 1), "ACTLR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 1, 0, 2), "CPACR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 1, 0, 5), "RGSR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 1, 0, 6), "GCR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 1, 2, 0), "ZCR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 1, 0, 0), "SCTLR_EL2", SCTLR_EL2_RESET_VALUE, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 1, 0, 1), "ACTLR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 1, 1, 0), "HCR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 1, 1, 1), "MDCR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 1, 1, 2), "CPTR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 1, 1, 3), "HSTR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 1, 1, 7), "HACR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 1, 2, 0), "ZCR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 1, 0, 0), "SCTLR_EL12", SCTLR_EL1_RESET_VALUE, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 1, 0, 2), "CPACR_EL12", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 1, 2, 0), "ZCR_EL12", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 1, 0, 0), "SCTLR_EL3", SCTLR_EL3_RESET_VALUE, 3, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 1, 0, 1), "ACTLR_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 1, 1, 0), "SCR_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 1, 1, 1), "SDER32_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 1, 1, 2), "CPTR_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 1, 2, 0), "ZCR_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 1, 3, 1), "MDCR_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },

    { EncodeRegister(3, 0, 2, 0, 0), "TTBR0_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 2, 0, 1), "TTBR1_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 2, 0, 2), "TCR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { ENC_APIA_KEY_LO, "APIAKeyLo_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_APIA_KEY_HI, "APIAKeyHi_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_APIB_KEY_LO, "APIBKeyLo_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_APIB_KEY_HI, "APIBKeyHi_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_APDA_KEY_LO, "APDAKeyLo_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_APDA_KEY_HI, "APDAKeyHi_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_APDB_KEY_LO, "APDBKeyLo_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_APDB_KEY_HI, "APDBKeyHi_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_APGA_KEY_LO, "APGAKeyLo_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_APGA_KEY_HI, "APGAKeyHi_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 4, 2, 0, 0), "TTBR0_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 2, 0, 1), "TTBR1_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 2, 0, 2), "TCR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 2, 1, 0), "VTTBR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 2, 1, 2), "VTCR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 2, 0, 0), "TTBR0_EL12", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 2, 0, 1), "TTBR1_EL12", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 2, 0, 2), "TCR_EL12", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 2, 0, 0), "TTBR0_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 2, 0, 2), "TCR_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 3, 0, 0), "DACR32_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },

    { EncodeRegister(3, 0, 4, 0, 0), "SPSR_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 0, 4, 0, 1), "ELR_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_SP_EL0, "SP_EL0", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_SPSEL, "SPSel", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_CURRENT_EL, "CurrentEL", 0, 1, KIND_SPECIAL, FLAG_READ_ONLY },
    { ENC_PAN, "PAN", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_UAO, "UAO", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_NZCV, "NZCV", 0, 0, KIND_SPECIAL, FLAG_NONE },
    { ENC_DAIF, "DAIF", 0, 0, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 3, 4, 2, 5), "DIT", 0, 0, KIND_STORAGE, FLAG_NONE },
    { ENC_SSBS, "SSBS", 0, 0, KIND_SPECIAL, FLAG_NONE },
    { ENC_TCO, "TCO", 0, 0, KIND_SPECIAL, FLAG_NONE },
    { ENC_FPCR, "FPCR", 0, 0, KIND_SPECIAL, FLAG_NONE },
    { ENC_FPSR, "FPSR", 0, 0, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 3, 4, 5, 0), "DSPSR_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 4, 5, 1), "DLR_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 4, 0, 0), "SPSR_EL2", 0, 2, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 4, 4, 0, 1), "ELR_EL2", 0, 2, KIND_SPECIAL, FLAG_NONE },
    { ENC_SP_EL1, "SP_EL1", 0, 2, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 4, 4, 3, 0), "SPSR_irq", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 4, 3, 1), "SPSR_abt", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 4, 3, 2), "SPSR_und", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 4, 3, 3), "SPSR_fiq", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 4, 0, 0), "SPSR_EL12", 0, 2, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 5, 4, 0, 1), "ELR_EL12", 0, 2, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 6, 4, 0, 0), "SPSR_EL3", 0, 3, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 6, 4, 0, 1), "ELR_EL3", 0, 3, KIND_SPECIAL, FLAG_NONE },
    { ENC_SP_EL2, "SP_EL2", 0, 3, KIND_SPECIAL, FLAG_NONE },

    { EncodeRegister(3, 0, 5, 1, 0), "AFSR0_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 5, 1, 1), "AFSR1_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 5, 2, 0), "ESR_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 0, 5, 3, 0), "ERRIDR_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 5, 3, 1), "ERRSELR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 5, 4, 0), "ERXFR_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 5, 4, 1), "ERXCTLR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 5, 4, 2), "ERXSTATUS_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 5, 4, 3), "ERXADDR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 5, 4, 4), "ERXPFGF_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 5, 4, 5), "ERXPFGCTL_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 5, 4, 6), "ERXPFGCDN_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 5, 5, 0), "ERXMISC0_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 5, 5, 1), "ERXMISC1_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 5, 5, 2), "ERXMISC2_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 5, 5, 3), "ERXMISC3_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 5, 6, 0), "TFSR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 5, 6, 1), "TFSRE0_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 5, 0, 1), "IFSR32_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 5, 1, 0), "AFSR0_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 5, 1, 1), "AFSR1_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 5, 2, 0), "ESR_EL2", 0, 2, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 4, 5, 2, 3), "VSESR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 5, 3, 0), "FPEXC32_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 5, 6, 0), "TFSR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 5, 1, 0), "AFSR0_EL12", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 5, 1, 1), "AFSR1_EL12", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 5, 2, 0), "ESR_EL12", 0, 2, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 6, 5, 1, 0), "AFSR0_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 5, 1, 1), "AFSR1_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 5, 2, 0), "ESR_EL3", 0, 3, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 6, 5, 6, 0), "TFSR_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },

    { EncodeRegister(3, 0, 6, 0, 0), "FAR_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 4, 6, 0, 0), "FAR_EL2", 0, 2, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 4, 6, 0, 4), "HPFAR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 6, 0, 0), "FAR_EL12", 0, 2, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 6, 6, 0, 0), "FAR_EL3", 0, 3, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 0, 7, 4, 0), "PAR_EL1", PAR_RESET_VALUE, 1, KIND_STORAGE, FLAG_NONE },

    { EncodeRegister(3, 3, 9, 12, 0), "PMCR_EL0", PMCR_RESET_VALUE, 0, KIND_STORAGE, FLAG_NONE },
    { ENC_PMCNTENSET_EL0, "PMCNTENSET_EL0", 0, 0, KIND_SPECIAL, FLAG_NONE },
    { ENC_PMCNTENCLR_EL0, "PMCNTENCLR_EL0", 0, 0, KIND_SPECIAL, FLAG_NONE },
    { ENC_PMOVSCLR_EL0, "PMOVSCLR_EL0", 0, 0, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 3, 9, 12, 4), "PMSWINC_EL0", 0, 0, KIND_STORAGE, FLAG_WRITE_ONLY },
    { EncodeRegister(3, 3, 9, 12, 5), "PMSELR_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 9, 12, 6), "PMCEID0_EL0", 0, 0, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 3, 9, 12, 7), "PMCEID1_EL0", 0, 0, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 3, 9, 13, 0), "PMCCNTR_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 9, 13, 1), "PMXEVTYPER_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 9, 13, 2), "PMXEVCNTR_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 9, 14, 0), "PMUSERENR_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { ENC_PMOVSSET_EL0, "PMOVSSET_EL0", 0, 0, KIND_SPECIAL, FLAG_NONE },
    { ENC_PMINTENSET_EL1, "PMINTENSET_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_PMINTENCLR_EL1, "PMINTENCLR_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },

    { EncodeRegister(3, 0, 10, 2, 0), "MAIR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 10, 3, 0), "AMAIR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 10, 4, 4), "MPAMIDR_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 10, 5, 0), "MPAM1_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 10, 5, 1), "MPAM0_EL1", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 10, 2, 0), "MAIR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 10, 3, 0), "AMAIR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 10, 4, 0), "MPAMHCR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 10, 5, 0), "MPAM2_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 10, 2, 0), "MAIR_EL12", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 10, 3, 0), "AMAIR_EL12", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 10, 2, 0), "MAIR_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 10, 3, 0), "AMAIR_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 10, 5, 0), "MPAM3_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },

    { EncodeRegister(3, 0, 12, 0, 0), "VBAR_EL1", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 0, 12, 0, 1), "RVBAR_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 12, 1, 0), "ISR_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 0, 12, 1, 1), "DISR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 12, 0, 0), "VBAR_EL2", 0, 2, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 4, 12, 0, 1), "RVBAR_EL2", 0, 2, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 4, 12, 0, 2), "RMR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 12, 1, 1), "VDISR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 12, 0, 0), "VBAR_EL12", 0, 2, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 6, 12, 0, 0), "VBAR_EL3", 0, 3, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 6, 12, 0, 1), "RVBAR_EL3", 0, 3, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 6, 12, 0, 2), "RMR_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },

    { EncodeRegister(3, 0, 13, 0, 1), "CONTEXTIDR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 13, 0, 4), "TPIDR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 13, 0, 7), "SCXTNUM_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 13, 0, 2), "TPIDR_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 13, 0, 3), "TPIDRRO_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 13, 0, 7), "SCXTNUM_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 13, 0, 1), "CONTEXTIDR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 13, 0, 2), "TPIDR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 5, 13, 0, 1), "CONTEXTIDR_EL12", 0, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 6, 13, 0, 2), "TPIDR_EL3", 0, 3, KIND_STORAGE, FLAG_NONE },

    { EncodeRegister(3, 3, 13, 2, 0), "AMCR_EL0", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 13, 2, 1), "AMCFGR_EL0", AMCFGR_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 3, 13, 2, 2), "AMCGCR_EL0", AMCGCR_VALUE, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 3, 13, 2, 3), "AMUSERENR_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { ENC_AMCNTENCLR0_EL0, "AMCNTENCLR0_EL0", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_AMCNTENSET0_EL0, "AMCNTENSET0_EL0", AMCNTEN0_RESET_VALUE, 1, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 3, 13, 2, 6), "AMCG1IDR_EL0", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { ENC_AMCNTENCLR1_EL0, "AMCNTENCLR1_EL0", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_AMCNTENSET1_EL0, "AMCNTENSET1_EL0", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_AMEVCNTR00_EL0, "AMEVCNTR00_EL0", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_AMEVCNTR01_EL0, "AMEVCNTR01_EL0", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_AMEVCNTR02_EL0, "AMEVCNTR02_EL0", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { ENC_AMEVCNTR03_EL0, "AMEVCNTR03_EL0", 0, 1, KIND_SPECIAL, FLAG_NONE },
    { EncodeRegister(3, 3, 13, 6, 0), "AMEVTYPER00_EL0", 0x11, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 3, 13, 6, 1), "AMEVTYPER01_EL0", 0x4004, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 3, 13, 6, 2), "AMEVTYPER02_EL0", 0x8, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 3, 13, 6, 3), "AMEVTYPER03_EL0", 0x4005, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(3, 3, 13, 12, 0), "AMEVCNTR10_EL0", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 13, 12, 1), "AMEVCNTR11_EL0", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 13, 12, 2), "AMEVCNTR12_EL0", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 13, 12, 3), "AMEVCNTR13_EL0", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 13, 14, 0), "AMEVTYPER10_EL0", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 13, 14, 1), "AMEVTYPER11_EL0", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 13, 14, 2), "AMEVTYPER12_EL0", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 13, 14, 3), "AMEVTYPER13_EL0", 0, 1, KIND_STORAGE, FLAG_NONE },

    { ENC_CNTPCTSS_EL0, "CNTPCTSS_EL0", 0, 0, KIND_SPECIAL, FLAG_READ_ONLY },
    { ENC_CNTVCTSS_EL0, "CNTVCTSS_EL0", 0, 0, KIND_SPECIAL, FLAG_READ_ONLY },
    { ENC_CNTKCTL_EL12, "CNTKCTL_EL12", 0, 2, KIND_SPECIAL, FLAG_NONE },

    { EncodeRegister(3, 3, 14, 8, 0), "PMEVCNTR0_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 8, 1), "PMEVCNTR1_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 8, 2), "PMEVCNTR2_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 8, 3), "PMEVCNTR3_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 8, 4), "PMEVCNTR4_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 8, 5), "PMEVCNTR5_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 8, 6), "PMEVCNTR6_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 8, 7), "PMEVCNTR7_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 12, 0), "PMEVTYPER0_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 12, 1), "PMEVTYPER1_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 12, 2), "PMEVTYPER2_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 12, 3), "PMEVTYPER3_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 12, 4), "PMEVTYPER4_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 12, 5), "PMEVTYPER5_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 12, 6), "PMEVTYPER6_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 12, 7), "PMEVTYPER7_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 3, 14, 15, 7), "PMCCFILTR_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },

    { EncodeRegister(3, 0, 15, 0, 0), "CPUCFR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 15, 1, 0), "CPUACTLR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 15, 1, 1), "CPUACTLR2_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 15, 1, 2), "CPUACTLR3_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 15, 1, 4), "CPUECTLR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 15, 1, 5), "CPUECTLR2_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 15, 2, 7), "CPUPWRCTLR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 15, 3, 0), "CPUPCR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 15, 3, 1), "CPUPMR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 15, 3, 2), "CPUPOR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 15, 3, 3), "CPUPOR2_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 15, 3, 4), "CPUPMR2_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 0, 15, 3, 5), "CPUPSELR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 1, 15, 0, 0), "CLUSTERPWRDN_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 1, 15, 3, 0), "CLUSTERACTLR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 0, 0, 0), "VPIDR_EL2", MIDR_VALUE, 2, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(3, 4, 0, 0, 5), "VMPIDR_EL2", 0, 2, KIND_STORAGE, FLAG_NONE },

    { EncodeRegister(2, 0, 0, 0, 2), "OSDTRRX_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 2, 0), "MDCCINT_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 2, 2), "MDSCR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 3, 2), "OSDTRTX_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 6, 2), "OSECCR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 0, 4), "DBGBVR0_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 1, 4), "DBGBVR1_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 2, 4), "DBGBVR2_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 3, 4), "DBGBVR3_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 4, 4), "DBGBVR4_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 5, 4), "DBGBVR5_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 0, 5), "DBGBCR0_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 1, 5), "DBGBCR1_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 2, 5), "DBGBCR2_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 3, 5), "DBGBCR3_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 4, 5), "DBGBCR4_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 5, 5), "DBGBCR5_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 0, 6), "DBGWVR0_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 1, 6), "DBGWVR1_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 2, 6), "DBGWVR2_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 3, 6), "DBGWVR3_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 0, 7), "DBGWCR0_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 1, 7), "DBGWCR1_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 2, 7), "DBGWCR2_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 0, 3, 7), "DBGWCR3_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 1, 0, 0), "MDRAR_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(2, 0, 1, 0, 4), "OSLAR_EL1", 0, 1, KIND_STORAGE, FLAG_WRITE_ONLY },
    { EncodeRegister(2, 0, 1, 1, 4), "OSLSR_EL1", OSLSR_RESET_VALUE, 1, KIND_STORAGE, FLAG_READ_ONLY },
    { EncodeRegister(2, 0, 1, 3, 4), "OSDLR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 1, 4, 4), "DBGPRCR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 7, 8, 6), "DBGCLAIMSET_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 7, 9, 6), "DBGCLAIMCLR_EL1", 0, 1, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 0, 7, 14, 6), "DBGAUTHSTATUS_EL1", 0, 1, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(2, 3, 0, 1, 0), "MDCCSR_EL0", 0, 0, KIND_CONSTANT, FLAG_READ_ONLY },
    { EncodeRegister(2, 3, 0, 4, 0), "DBGDTR_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 3, 0, 5, 0), "DBGDTRRX_EL0", 0, 0, KIND_STORAGE, FLAG_NONE },
    { EncodeRegister(2, 4, 0, 7, 0), "DBGVCR32_EL2", 0, 2, KIND_STORAGE, FLAG_NONE }
};

static constexpr Types::U32 SYSREG_TABLE_COUNT = Types::U32(sizeof(SYSREG_DESCRIPTORS) / sizeof(SYSREG_DESCRIPTORS[0]));

struct SysRegCoreState
{
    Types::U64 regs[SYSREG_TABLE_COUNT];
    Types::U64 amuTick;
    Types::U64 amuBase[4];
};

struct SysRegLookup
{
    SysRegEntry* entry;
    Types::U32 storageIndex;
};

static SysRegEntry sysRegTable[SYSREG_TABLE_COUNT];
static SysRegCoreState sysRegState[Types::NUM_CORES];
static SysRegEntry handlerTable[HANDLER_CAPACITY];
static Types::U32 handlerCount = 0;
static bool sysRegInitialised = false;

static void BuildSysRegTable()
{
    for (Types::U32 index = 0; index < SYSREG_TABLE_COUNT; ++index)
    {
        sysRegTable[index] = SYSREG_DESCRIPTORS[index];
    }

    std::sort(sysRegTable, sysRegTable + SYSREG_TABLE_COUNT,
        [](const SysRegEntry& left, const SysRegEntry& right) { return left.encoding < right.encoding; });

    for (Types::U32 core = 0; core < Types::NUM_CORES; ++core)
    {
        for (Types::U32 index = 0; index < SYSREG_TABLE_COUNT; ++index)
        {
            sysRegState[core].regs[index] = sysRegTable[index].value;
        }

        sysRegState[core].amuTick = 0;

        for (Types::U32 counter = 0; counter < 4; ++counter)
        {
            sysRegState[core].amuBase[counter] = 0;
        }
    }

    sysRegInitialised = true;
}

static void EnsureSysRegTable()
{
    if (sysRegInitialised) return;

    BuildSysRegTable();
}

static Types::U32 FindSysRegIndex(Types::U32 packedEncoding)
{
    Types::U32 low = 0;
    Types::U32 high = SYSREG_TABLE_COUNT;

    while (low < high)
    {
        const Types::U32 middle = low + ((high - low) >> 1);
        const Types::U32 candidate = sysRegTable[middle].encoding;

        if (candidate == packedEncoding) return middle;

        if (candidate < packedEncoding)
        {
            low = middle + 1;
            continue;
        }

        high = middle;
    }

    return INVALID_INDEX;
}

static Types::U32 FindHandlerIndex(Types::U32 packedEncoding)
{
    Types::U32 low = 0;
    Types::U32 high = handlerCount;

    while (low < high)
    {
        const Types::U32 middle = low + ((high - low) >> 1);
        const Types::U32 candidate = handlerTable[middle].encoding;

        if (candidate == packedEncoding) return middle;

        if (candidate < packedEncoding)
        {
            low = middle + 1;
            continue;
        }

        high = middle;
    }

    return INVALID_INDEX;
}

static bool ResolveSysReg(Types::U32 packedEncoding, SysRegLookup& lookup)
{
    const Types::U32 index = FindSysRegIndex(packedEncoding);
    if (index != INVALID_INDEX)
    {
        lookup.entry = &sysRegTable[index];
        lookup.storageIndex = index;

        return true;
    }

    const Types::U32 handlerIndex = FindHandlerIndex(packedEncoding);
    if (handlerIndex == INVALID_INDEX) return false;

    lookup.entry = &handlerTable[handlerIndex];
    lookup.storageIndex = INVALID_INDEX;

    return true;
}

static Types::U8 MinimumExceptionLevelFor(Types::U32 packedEncoding)
{
    const Types::U32 op1 = (packedEncoding >> OP1_SHIFT) & 7;

    if (op1 == 3) return 0;
    if (op1 == 4 || op1 == 5) return 2;
    if (op1 == 6 || op1 == 7) return 3;

    return 1;
}

static SysRegCoreState* SysRegStateFor(const CpuState::Core& core)
{
    if (core.coreIndex >= Types::NUM_CORES) return nullptr;

    return &sysRegState[core.coreIndex];
}

static Types::U64* SysRegBacking(SysRegCoreState& state, Types::U32 packedEncoding)
{
    const Types::U32 index = FindSysRegIndex(packedEncoding);
    if (index == INVALID_INDEX) return nullptr;

    return &state.regs[index];
}

static bool IsSysRegAccessible(const CpuState::Core& core, const SysRegEntry& entry)
{
    return (core.currentEl & EL_MASK) >= entry.minEl;
}

static Types::U64 ReadOwnedRegister(CpuState::Core& core, Types::U32 packedEncoding, Types::Status& status)
{
    SysRegLookup lookup;
    if (!ResolveSysReg(packedEncoding, lookup) || lookup.entry->kind != KIND_EXTERNAL || !lookup.entry->read)
    {
        status = Types::Status::Unsupported;
        return 0;
    }

    return lookup.entry->read(core, packedEncoding, status);
}

static void WriteOwnedRegister(CpuState::Core& core, Types::U32 packedEncoding, Types::U64 value, Types::Status& status)
{
    SysRegLookup lookup;
    if (!ResolveSysReg(packedEncoding, lookup) || lookup.entry->kind != KIND_EXTERNAL || !lookup.entry->write)
    {
        status = Types::Status::Unsupported;
        return;
    }

    lookup.entry->write(core, packedEncoding, value, status);
}

static Types::U64 PhysicalCounter()
{
    return Clock::CounterValue();
}

static Types::U64 VirtualOffset(CpuState::Core& core)
{
    Types::Status status = Types::Status::Ok;

    const Types::U64 offset = ReadOwnedRegister(core, ENC_CNTVOFF_EL2, status);
    if (!Types::IsOk(status)) return 0;

    return offset;
}

static Types::U64 VirtualCounter(CpuState::Core& core)
{
    return PhysicalCounter() - VirtualOffset(core);
}

static Types::U64 ReadTimerValue(SysRegCoreState& state, Types::U32 compareEncoding, Types::U64 counter)
{
    const Types::U64* compare = SysRegBacking(state, compareEncoding);
    if (!compare) return 0;

    const Types::U32 remaining = static_cast<Types::U32>(*compare - counter);

    return static_cast<Types::U64>(static_cast<Types::I64>(static_cast<Types::I32>(remaining)));
}

static void WriteTimerValue(SysRegCoreState& state, Types::U32 compareEncoding, Types::U64 counter, Types::U64 value)
{
    Types::U64* compare = SysRegBacking(state, compareEncoding);
    if (!compare) return;

    const Types::I64 delta = static_cast<Types::I64>(static_cast<Types::I32>(static_cast<Types::U32>(value)));

    *compare = counter + static_cast<Types::U64>(delta);
}

static Types::U64 RawAmuCounter(const CpuState::Core& core, const SysRegCoreState& state, Types::U32 counterIndex)
{
    const Types::U64 retired = core.instructionsRetired;

    if (counterIndex == 0) return (retired * AMU_CYCLES_PER_INSTRUCTION) + state.amuTick;
    if (counterIndex == 1) return PhysicalCounter() + state.amuTick;
    if (counterIndex == 2) return retired + state.amuTick;

    return (retired >> AMU_STALL_SHIFT) + state.amuTick;
}

static Types::U64 ReadAmuCounter(const CpuState::Core& core, SysRegCoreState& state, Types::U32 counterIndex)
{
    state.amuTick += 1;

    return RawAmuCounter(core, state, counterIndex) + state.amuBase[counterIndex];
}

static void WriteAmuCounter(const CpuState::Core& core, SysRegCoreState& state, Types::U32 counterIndex, Types::U64 value)
{
    state.amuBase[counterIndex] = value - RawAmuCounter(core, state, counterIndex);
}

static Types::U64 ReadCacheSizeId(SysRegCoreState& state)
{
    const Types::U64* selection = SysRegBacking(state, ENC_CSSELR_EL1);
    if (!selection) return CCSIDR_L1_DATA_VALUE;

    const Types::U64 level = (*selection >> 1) & 7;
    const bool instruction = (*selection & 1) != 0;

    if (level == 0 && instruction) return CCSIDR_L1_INSTRUCTION_VALUE;
    if (level == 0) return CCSIDR_L1_DATA_VALUE;
    if (level == 1) return CCSIDR_L2_VALUE;

    return 0;
}

static Types::U64* BankedRegister(CpuState::Core& core, Types::U32 packedEncoding)
{
    switch (packedEncoding)
    {
        case ENC_SPSR_EL1:
        case ENC_SPSR_EL12:
            return &core.spsr[1];
        case ENC_SPSR_EL2: return &core.spsr[2];
        case ENC_SPSR_EL3: return &core.spsr[3];

        case ENC_ELR_EL1:
        case ENC_ELR_EL12:
            return &core.elr[1];
        case ENC_ELR_EL2: return &core.elr[2];
        case ENC_ELR_EL3: return &core.elr[3];

        case ENC_ESR_EL1:
        case ENC_ESR_EL12:
            return &core.esr[1];
        case ENC_ESR_EL2: return &core.esr[2];
        case ENC_ESR_EL3: return &core.esr[3];

        case ENC_FAR_EL1:
        case ENC_FAR_EL12:
            return &core.far[1];
        case ENC_FAR_EL2: return &core.far[2];
        case ENC_FAR_EL3: return &core.far[3];

        case ENC_VBAR_EL1:
        case ENC_VBAR_EL12:
            return &core.vbar[1];
        case ENC_VBAR_EL2: return &core.vbar[2];
        case ENC_VBAR_EL3: return &core.vbar[3];

        default: break;
    }

    return nullptr;
}

static Types::U64 ReadSysRegSpecial(CpuState::Core& core, SysRegCoreState& state, const SysRegEntry& entry, Types::Status& status)
{
    const Types::U64* banked = BankedRegister(core, entry.encoding);
    if (banked) return *banked;

    switch (entry.encoding)
    {
        case ENC_MPIDR_EL1: return MPIDR_RES1 | (Types::U64(core.coreIndex) << MPIDR_AFF1_SHIFT);
        case ENC_CCSIDR_EL1: return ReadCacheSizeId(state);

        case ENC_SP_EL0: return core.sp[0];
        case ENC_SP_EL1: return core.sp[1];
        case ENC_SP_EL2: return core.sp[2];

        case ENC_SPSEL: return core.spSel & 1;
        case ENC_CURRENT_EL: return Types::U64(core.currentEl & EL_MASK) << CURRENT_EL_SHIFT;
        case ENC_PAN: return Types::U64(core.pan & 1) << PAN_SHIFT;
        case ENC_UAO: return Types::U64(core.uao & 1) << UAO_SHIFT;
        case ENC_SSBS: return Types::U64(core.ssbs & 1) << SSBS_SHIFT;
        case ENC_TCO: return Types::U64(core.tco & 1) << TCO_SHIFT;
        case ENC_NZCV: return Types::U64(CpuState::PackNzcv(core));
        case ENC_DAIF: return Types::U64(core.daif & DAIF_MASK) << DAIF_SHIFT;
        case ENC_FPCR: return Types::U64(core.fpcr);
        case ENC_FPSR: return Types::U64(core.fpsr);

        case ENC_APIA_KEY_LO: return core.pac.apiaLo;
        case ENC_APIA_KEY_HI: return core.pac.apiaHi;
        case ENC_APIB_KEY_LO: return core.pac.apibLo;
        case ENC_APIB_KEY_HI: return core.pac.apibHi;
        case ENC_APDA_KEY_LO: return core.pac.apdaLo;
        case ENC_APDA_KEY_HI: return core.pac.apdaHi;
        case ENC_APDB_KEY_LO: return core.pac.apdbLo;
        case ENC_APDB_KEY_HI: return core.pac.apdbHi;
        case ENC_APGA_KEY_LO: return core.pac.apgaLo;
        case ENC_APGA_KEY_HI: return core.pac.apgaHi;

        case ENC_CNTPCTSS_EL0: return PhysicalCounter();
        case ENC_CNTVCTSS_EL0: return VirtualCounter(core);

        case ENC_CNTKCTL_EL12: return ReadOwnedRegister(core, ENC_CNTKCTL_EL1, status);

        case ENC_AMEVCNTR00_EL0: return ReadAmuCounter(core, state, 0);
        case ENC_AMEVCNTR01_EL0: return ReadAmuCounter(core, state, 1);
        case ENC_AMEVCNTR02_EL0: return ReadAmuCounter(core, state, 2);
        case ENC_AMEVCNTR03_EL0: return ReadAmuCounter(core, state, 3);

        case ENC_AMCNTENSET0_EL0:
        case ENC_AMCNTENCLR0_EL0:
            return *SysRegBacking(state, ENC_AMCNTENSET0_EL0);

        case ENC_AMCNTENSET1_EL0:
        case ENC_AMCNTENCLR1_EL0:
            return *SysRegBacking(state, ENC_AMCNTENSET1_EL0);

        case ENC_PMCNTENSET_EL0:
        case ENC_PMCNTENCLR_EL0:
            return *SysRegBacking(state, ENC_PMCNTENSET_EL0);

        case ENC_PMINTENSET_EL1:
        case ENC_PMINTENCLR_EL1:
            return *SysRegBacking(state, ENC_PMINTENSET_EL1);

        case ENC_PMOVSSET_EL0:
        case ENC_PMOVSCLR_EL0:
            return *SysRegBacking(state, ENC_PMOVSSET_EL0);

        default: break;
    }

    status = Types::Status::Unsupported;

    return 0;
}

static void WriteSysRegSpecial(CpuState::Core& core, SysRegCoreState& state, const SysRegEntry& entry, Types::U64 value,
    Types::Status& status)
{
    Types::U64* banked = BankedRegister(core, entry.encoding);
    if (banked)
    {
        *banked = value;
        return;
    }

    switch (entry.encoding)
    {
        case ENC_SP_EL0: core.sp[0] = value; return;
        case ENC_SP_EL1: core.sp[1] = value; return;
        case ENC_SP_EL2: core.sp[2] = value; return;

        case ENC_SPSEL: core.spSel = static_cast<Types::U8>(value & 1); return;
        case ENC_PAN: core.pan = static_cast<Types::U8>((value >> PAN_SHIFT) & 1); return;
        case ENC_UAO: core.uao = static_cast<Types::U8>((value >> UAO_SHIFT) & 1); return;
        case ENC_SSBS: core.ssbs = static_cast<Types::U8>((value >> SSBS_SHIFT) & 1); return;
        case ENC_TCO: core.tco = static_cast<Types::U8>((value >> TCO_SHIFT) & 1); return;
        case ENC_NZCV: CpuState::UnpackNzcv(core, static_cast<Types::U32>(value)); return;
        case ENC_DAIF: core.daif = static_cast<Types::U8>((value >> DAIF_SHIFT) & DAIF_MASK); return;
        case ENC_FPCR: core.fpcr = static_cast<Types::U32>(value); return;
        case ENC_FPSR: core.fpsr = static_cast<Types::U32>(value); return;

        case ENC_APIA_KEY_LO: core.pac.apiaLo = value; return;
        case ENC_APIA_KEY_HI: core.pac.apiaHi = value; return;
        case ENC_APIB_KEY_LO: core.pac.apibLo = value; return;
        case ENC_APIB_KEY_HI: core.pac.apibHi = value; return;
        case ENC_APDA_KEY_LO: core.pac.apdaLo = value; return;
        case ENC_APDA_KEY_HI: core.pac.apdaHi = value; return;
        case ENC_APDB_KEY_LO: core.pac.apdbLo = value; return;
        case ENC_APDB_KEY_HI: core.pac.apdbHi = value; return;
        case ENC_APGA_KEY_LO: core.pac.apgaLo = value; return;
        case ENC_APGA_KEY_HI: core.pac.apgaHi = value; return;

        case ENC_CNTKCTL_EL12: WriteOwnedRegister(core, ENC_CNTKCTL_EL1, value, status); return;

        case ENC_AMEVCNTR00_EL0: WriteAmuCounter(core, state, 0, value); return;
        case ENC_AMEVCNTR01_EL0: WriteAmuCounter(core, state, 1, value); return;
        case ENC_AMEVCNTR02_EL0: WriteAmuCounter(core, state, 2, value); return;
        case ENC_AMEVCNTR03_EL0: WriteAmuCounter(core, state, 3, value); return;

        case ENC_AMCNTENSET0_EL0: *SysRegBacking(state, ENC_AMCNTENSET0_EL0) |= value; return;
        case ENC_AMCNTENCLR0_EL0: *SysRegBacking(state, ENC_AMCNTENSET0_EL0) &= ~value; return;
        case ENC_AMCNTENSET1_EL0: *SysRegBacking(state, ENC_AMCNTENSET1_EL0) |= value; return;
        case ENC_AMCNTENCLR1_EL0: *SysRegBacking(state, ENC_AMCNTENSET1_EL0) &= ~value; return;

        case ENC_PMCNTENSET_EL0: *SysRegBacking(state, ENC_PMCNTENSET_EL0) |= value; return;
        case ENC_PMCNTENCLR_EL0: *SysRegBacking(state, ENC_PMCNTENSET_EL0) &= ~value; return;
        case ENC_PMINTENSET_EL1: *SysRegBacking(state, ENC_PMINTENSET_EL1) |= value; return;
        case ENC_PMINTENCLR_EL1: *SysRegBacking(state, ENC_PMINTENSET_EL1) &= ~value; return;
        case ENC_PMOVSSET_EL0: *SysRegBacking(state, ENC_PMOVSSET_EL0) |= value; return;
        case ENC_PMOVSCLR_EL0: *SysRegBacking(state, ENC_PMOVSSET_EL0) &= ~value; return;

        default: break;
    }

    status = Types::Status::Unsupported;
}

Types::U32 SysReg::PackEncoding(const Encoding& encoding)
{
    return EncodeRegister(encoding.op0, encoding.op1, encoding.crn, encoding.crm, encoding.op2);
}

Types::U32 SysReg::PackEncoding(Types::U8 op0, Types::U8 op1, Types::U8 crn, Types::U8 crm, Types::U8 op2)
{
    return EncodeRegister(op0, op1, crn, crm, op2);
}

Types::Status SysReg::Initialise()
{
    sysRegInitialised = false;

    BuildSysRegTable();

    for (Types::U32 index = 1; index < SYSREG_TABLE_COUNT; ++index)
    {
        if (sysRegTable[index - 1].encoding == sysRegTable[index].encoding) return Types::Status::InvalidArgument;
    }

    return Types::Status::Ok;
}

void SysReg::Shutdown()
{
    for (Types::U32 index = 0; index < HANDLER_CAPACITY; ++index)
    {
        handlerTable[index] = SysRegEntry{};
    }

    handlerCount = 0;

    BuildSysRegTable();

    std::memset(sysRegState, 0, sizeof(sysRegState));

    sysRegInitialised = false;
}

Types::U64 SysReg::Read(CpuState::Core& core, Types::U32 packedEncoding, Types::Status& status)
{
    EnsureSysRegTable();

    status = Types::Status::Ok;

    SysRegLookup lookup;
    if (!ResolveSysReg(packedEncoding, lookup))
    {
        status = Types::Status::Unsupported;
        return 0;
    }

    const SysRegEntry& entry = *lookup.entry;

    if (!IsSysRegAccessible(core, entry))
    {
        status = Types::Status::Permission;
        return 0;
    }

    if ((entry.flags & FLAG_WRITE_ONLY) != 0)
    {
        status = Types::Status::Permission;
        return 0;
    }

    if (entry.kind == KIND_EXTERNAL)
    {
        if (!entry.read)
        {
            status = Types::Status::Unsupported;
            return 0;
        }

        return entry.read(core, packedEncoding, status);
    }

    if (entry.kind == KIND_CONSTANT) return entry.value;

    SysRegCoreState* state = SysRegStateFor(core);
    if (!state)
    {
        status = Types::Status::InvalidArgument;
        return 0;
    }

    if (entry.kind == KIND_SPECIAL) return ReadSysRegSpecial(core, *state, entry, status);

    return state->regs[lookup.storageIndex];
}

Types::U64 SysReg::ReadStored(Types::U32 coreIndex, Types::U32 packedEncoding)
{
    EnsureSysRegTable();

    if (coreIndex >= Types::NUM_CORES) return 0;

    SysRegLookup lookup;
    if (!ResolveSysReg(packedEncoding, lookup)) return 0;

    const SysRegEntry& entry = *lookup.entry;

    if (entry.kind == KIND_CONSTANT) return entry.value;
    if (entry.kind != KIND_STORAGE) return 0;
    if (lookup.storageIndex >= SYSREG_TABLE_COUNT) return 0;

    return sysRegState[coreIndex].regs[lookup.storageIndex];
}

void SysReg::Write(CpuState::Core& core, Types::U32 packedEncoding, Types::U64 value, Types::Status& status)
{
    EnsureSysRegTable();

    status = Types::Status::Ok;

    SysRegLookup lookup;
    if (!ResolveSysReg(packedEncoding, lookup))
    {
        status = Types::Status::Unsupported;
        return;
    }

    const SysRegEntry& entry = *lookup.entry;

    if (!IsSysRegAccessible(core, entry))
    {
        status = Types::Status::Permission;
        return;
    }

    if (entry.kind == KIND_EXTERNAL)
    {
        if (!entry.write)
        {
            status = Types::Status::Permission;
            return;
        }

        entry.write(core, packedEncoding, value, status);
        return;
    }

    if (entry.kind == KIND_CONSTANT || (entry.flags & FLAG_READ_ONLY) != 0)
    {
        status = Types::Status::Permission;
        return;
    }

    SysRegCoreState* state = SysRegStateFor(core);
    if (!state)
    {
        status = Types::Status::InvalidArgument;
        return;
    }

    if (entry.kind == KIND_SPECIAL)
    {
        WriteSysRegSpecial(core, *state, entry, value, status);
        return;
    }

    state->regs[lookup.storageIndex] = value;
}

bool SysReg::IsImplemented(Types::U32 packedEncoding)
{
    EnsureSysRegTable();

    SysRegLookup lookup;

    return ResolveSysReg(packedEncoding, lookup);
}

const char* SysReg::Name(Types::U32 packedEncoding)
{
    EnsureSysRegTable();

    SysRegLookup lookup;
    if (!ResolveSysReg(packedEncoding, lookup)) return "UNKNOWN";

    return lookup.entry->name;
}

Types::U64 SysReg::StateBytes()
{
    return static_cast<Types::U64>(sizeof(sysRegState));
}

bool SysReg::SaveState(void* destination, Types::U64 capacity)
{
    if (!destination) return false;
    if (capacity < sizeof(sysRegState)) return false;

    EnsureSysRegTable();

    std::memcpy(destination, sysRegState, sizeof(sysRegState));

    return true;
}

bool SysReg::RestoreState(const void* source, Types::U64 bytes)
{
    if (!source) return false;
    if (bytes != sizeof(sysRegState)) return false;

    EnsureSysRegTable();

    std::memcpy(sysRegState, source, sizeof(sysRegState));

    return true;
}

Types::Status SysReg::RegisterHandler(Types::U32 packedEncoding, ReadHandler read, WriteHandler write, const char* name)
{
    EnsureSysRegTable();

    if (!read && !write) return Types::Status::InvalidArgument;

    const Types::U32 index = FindSysRegIndex(packedEncoding);
    if (index != INVALID_INDEX)
    {
        SysRegEntry& entry = sysRegTable[index];

        entry.kind = KIND_EXTERNAL;
        entry.read = read;
        entry.write = write;

        if (name) entry.name = name;

        return Types::Status::Ok;
    }

    const Types::U32 existing = FindHandlerIndex(packedEncoding);
    if (existing != INVALID_INDEX)
    {
        SysRegEntry& entry = handlerTable[existing];

        entry.read = read;
        entry.write = write;

        if (name) entry.name = name;

        return Types::Status::Ok;
    }

    if (handlerCount >= HANDLER_CAPACITY) return Types::Status::OutOfMemory;

    Types::U32 position = 0;
    while (position < handlerCount && handlerTable[position].encoding < packedEncoding)
    {
        position += 1;
    }

    for (Types::U32 shift = handlerCount; shift > position; --shift)
    {
        handlerTable[shift] = handlerTable[shift - 1];
    }

    SysRegEntry& entry = handlerTable[position];

    entry.encoding = packedEncoding;
    entry.name = name ? name : "EXTERNAL";
    entry.value = 0;
    entry.minEl = MinimumExceptionLevelFor(packedEncoding);
    entry.kind = KIND_EXTERNAL;
    entry.flags = FLAG_NONE;
    entry.read = read;
    entry.write = write;

    handlerCount += 1;

    return Types::Status::Ok;
}
