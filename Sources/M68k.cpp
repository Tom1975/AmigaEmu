#include "M68k.h"
#include "StateArchive.h"
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <stdarg.h>

#define LOG(fmt, ...) if (logger_)logger_->Log(ILogger::Severity::SEV_DEBUG, fmt, ##__VA_ARGS__);

unsigned int MaskSign[4] = { 0x80, 0x8000, 0x80000000, 0 };
unsigned int MaskZero[4] = { 0xFF, 0xFFFF, 0xFFFFFFFF, 0 };
unsigned int SizeSizeNbBits[4] = { 8, 16, 32, 0};

// Bits of SR which exist on the 68000
static const unsigned short SR_MASK = 0xA71F;

#define LAST_OPCODE_SIZE 0xFFFF
static unsigned int last_opcodes[LAST_OPCODE_SIZE+1];
static unsigned int op_index = 0;


M68k::Func M68k::ResetList_[] = { &M68k::CpuFetchInit, &M68k::CpuFetch, nullptr };

M68k::Func M68k::Abcd_[] = { &M68k::DecodeAbcd, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeAbcd, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Add_[] = { &M68k::DecodeAdd, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeAdd, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::And_[] = { &M68k::DecodeAdd, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeAnd, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::AddA_[] = { &M68k::DecodeAddA, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeAddA, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::AddI_[] = { &M68k::DecodeSubI, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeAdd, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Addq_[] = { &M68k::DecodeAddq, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeAddq, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::AddX_[] = { &M68k::DecodeAddX, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeAddX, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Andi_[] = { &M68k::DecodeSubI, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeAnd, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::AndiToCcr_[] = { &M68k::DecodeAndiToCcr, &M68k::OperandFetch, &M68k::SimpleFetch, &M68k::CpuFetch, nullptr };
M68k::Func M68k::AndToSr_[] = { &M68k::DecodeAndToSr, &M68k::OperandFetch, &M68k::SimpleFetch, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Asd_[] = { &M68k::DecodeAsd, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeAsd, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Asd2_[] = { &M68k::DecodeAsd2, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Bcc_[] = { &M68k::DecodeBcc, &M68k::OpcodeBcc, &M68k::CpuFetch, nullptr, };
M68k::Func M68k::Bchg_[] = { &M68k::DecodeBclr, &M68k::CpuFetch, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeBchg, &M68k::CpuFetch, &M68k::OpcodeBclr2, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Bchg_dn_[] = { &M68k::DecodeBchg_D, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeBchg_D, &M68k::CpuFetch, &M68k::OpcodeBclr2, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Bclr_[] = { &M68k::DecodeBclr, &M68k::CpuFetch, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeBclr, &M68k::CpuFetch, &M68k::OpcodeBclr2, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Bset_[] = { &M68k::DecodeBclr, &M68k::CpuFetch, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeBset, &M68k::CpuFetch, &M68k::OpcodeBset2, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Bsr_[] = { &M68k::DecodeBsr, &M68k::OpcodeBsr, &M68k::CpuFetch, nullptr, };
M68k::Func M68k::Btst_[] = { &M68k::DecodeBtst, &M68k::OperandFetch, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeBtst, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Btst_dn_[] = { &M68k::DecodeBtst_D, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeBtst_D, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Chk_[] = { &M68k::DecodeChk, &M68k::SourceFetch, &M68k::SourceRead, &M68k::OpcodeChk, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Clr_[] = { &M68k::DecodeClr, &M68k::DestinationFetch/*, &M68k::DestinationRead*/, &M68k::OpcodeClr, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::CmpA_L_[] = { &M68k::DecodeCmpAL, &M68k::SourceFetch, &M68k::SourceRead, &M68k::OpcodeCmpAL, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Cmpm_[] = { &M68k::DecodeCmpm, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeCmpm, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::CmpD_[] = { &M68k::DecodeCmpD, &M68k::SourceFetch, &M68k::SourceRead, &M68k::OpcodeCmpD, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::CmpI_[] = { &M68k::DecodeCmpI, &M68k::SourceFetch, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeCmpI, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::DBcc_[] = { &M68k::DecodeDBcc, &M68k::CpuFetchInit, &M68k::CpuFetch, nullptr, &M68k::OpcodeDBcc, &M68k::CpuFetchInit, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Divs_[] = { &M68k::DecodeDivs, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeDivs, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Divu_[] = { &M68k::DecodeDivu, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeDivu, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Eor_[] = { &M68k::DecodeOr, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeEor, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Eori_[] = { &M68k::DecodeSubI, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeEor, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::EoriToCcr_[] = { &M68k::DecodeEoriToCcr, &M68k::OperandFetch, &M68k::SimpleFetch, &M68k::CpuFetch, nullptr };
M68k::Func M68k::EoriSr_[] = { &M68k::DecodeEoriSr, &M68k::OperandFetch, &M68k::SimpleFetch, &M68k::CpuFetch, nullptr };
M68k::Func M68k::Exg_[] = { &M68k::DecodeExg, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Ext_[] = { &M68k::DecodeExt, &M68k::CpuFetch, nullptr, };
M68k::Func M68k::Jmp_[] = { &M68k::DecodeJmp, &M68k::FetchJumpAddress, &M68k::OpcodeJmp, &M68k::CpuFetchInit, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Jsr_[] = { &M68k::DecodeJmp, &M68k::FetchJumpAddress, &M68k::OpcodeJsr, &M68k::OpcodeJsr2, &M68k::CpuFetch, nullptr };
M68k::Func M68k::Lea_[] = { &M68k::DecodeLea, &M68k::SourceFetch, &M68k::OpcodeLea, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Link_[] = { &M68k::DecodeLink, &M68k::OperandFetch, &M68k::DecodeLink2, &M68k::OpcodeLink, &M68k::CpuFetch, nullptr, };
M68k::Func M68k::Lsd_[] = { &M68k::DecodeLsd, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeLsd, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Lsd2_[] = { &M68k::DecodeLsd2, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Move_[] = { &M68k::DecodeMove, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::OpcodeMove, &M68k::CpuFetch, &M68k::OperandFinished, nullptr};
M68k::Func M68k::MoveFromSr_[] = { &M68k::DecodeMoveFromSr, &M68k::DestinationFetch, &M68k::OpcodeMoveFromSr, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::MoveToSr_[] = { &M68k::DecodeMoveToSr, &M68k::SourceFetch, &M68k::SourceRead, &M68k::OpcodeMoveToSr, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::MoveFromCcr_[] = { &M68k::DecodeMoveCcr, &M68k::DestinationFetch, &M68k::OpcodeMoveFromCcr, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::MoveToCcr_[] = { &M68k::DecodeMoveToCcr, &M68k::SourceFetch, &M68k::SourceRead, &M68k::OpcodeMoveToCcr, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };

// Movem : 
// 1/ np (fetch register list) - 
// 2/ [np (fetch operands)*] - 
// 3/ Read/write* nr/nw *
// 4/ np (fetch next ir)

M68k::Func M68k::Movem_[] = { &M68k::DecodeMovem, // register list from cache
                              &M68k::OperandFetch,
                              &M68k::SourceFetch, // 1/ np - fetch operand (if any and source)
                              &M68k::DecodeMovem2, // Init transfert
                              &M68k::OpcodeMovem, 
                              &M68k::SourceRead,
                              &M68k::OpcodeMovemWrite,   // Check if we need a bus transfert (skip next if not necessary)
                              &M68k::WriteSourceToDestinationSimple, 
                              &M68k::OpcodeMovem2,
                              &M68k::SimpleFetch,
                              &M68k::CpuFetch, 
                              nullptr };//

//  Old one
/*M68k::Func M68k::Movem_[] = { &M68k::DecodeMovem, &M68k::DecodeMovembis, &M68k::SourceFetch, &M68k::OperandFetch, &M68k::DecodeMovem2, &M68k::OpcodeMovem, &M68k::SourceRead,
                              &M68k::OpcodeMovemWrite, &M68k::WriteSourceToDestinationSimple, &M68k::OpcodeMovem2, &M68k::CpuFetch, nullptr }; // loop
                              */

M68k::Func M68k::Moveq_[] = { &M68k::DecodeMoveq, &M68k::SimpleFetch, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::MoveUsp_[] = { &M68k::OpcodeMoveUsp, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Muls_[] = { &M68k::DecodeMulu, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeMuls, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Mulu_[] = { &M68k::DecodeMulu, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeMulu, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Neg_[] = { &M68k::DecodeNot, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeNeg, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Negx_[] = { &M68k::DecodeNot, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeNegX, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Nop_[] = { &M68k::SimpleFetch, &M68k::CpuFetch, nullptr };
M68k::Func M68k::Not_[] = { &M68k::DecodeNot, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeNot, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Or_[] = { &M68k::DecodeOr, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeOr, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Ori_[] = { &M68k::DecodeSubI, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeOr, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::OriSr_[] = { &M68k::DecodeOriSr, &M68k::OperandFetch, &M68k::SimpleFetch, &M68k::CpuFetch, nullptr };
M68k::Func M68k::OriToCcr_[] = { &M68k::DecodeOriToCcr, &M68k::OperandFetch, &M68k::SimpleFetch, &M68k::CpuFetch, nullptr };
M68k::Func M68k::Pea_[] = { &M68k::DecodePea, &M68k::DestinationFetch, &M68k::OpcodePea, &M68k::SimpleFetch, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Reset_[] = { &M68k::DecodeReset, &M68k::WaitTick<124>, &M68k::OpcodeReset, &M68k::CpuFetch, nullptr };
M68k::Func M68k::Rod_[] = { &M68k::DecodeRod, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeRod, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Roxd_[] = { &M68k::DecodeRod, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeRodXd, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Rod2_[] = { &M68k::DecodeRod2, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Roxd2_[] = { &M68k::DecodeRoxd2, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::RteOpcode_[] = { &M68k::DecodeRte, &M68k::SourceRead, &M68k::OpcodeRte, &M68k::SourceRead, &M68k::OpcodeRte2, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::RtsOpcode_[] = { &M68k::DecodeRts, &M68k::SourceRead, &M68k::OpcodeRts, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Scc_[] = { &M68k::DecodeScc, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeScc, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Stop_[] = { &M68k::DecodeStop, &M68k::SourceFetch, &M68k::SourceRead, &M68k::OpcodeStop, &M68k::OpcodeStop2, nullptr };
M68k::Func M68k::Sub_[] = { &M68k::DecodeSub, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeSub, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::SubA_[] = { &M68k::DecodeSubA, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeSubA, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::SubI_[] = { &M68k::DecodeSubI, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeSubI, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
//M68k::Func M68k::Subq_L_Dn_An_[] = { &M68k::DecodeSubq, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeSubq, &M68k::CpuFetch, &M68k::Wait4Ticks, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Subq_[] = { &M68k::DecodeSubq, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeSubq, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::SubX_[] = { &M68k::DecodeSubX, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeSubX, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Swap_[] = { &M68k::DecodeSwap, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Trap_[] = { &M68k::DecodeTrap, nullptr };
M68k::Func M68k::Trapv_[] = { &M68k::DecodeTrapV, &M68k::CpuFetch, nullptr };
M68k::Func M68k::Tst_[] = { &M68k::DecodeTst, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeTst, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Unlk_[] = { &M68k::DecodeUnlk, &M68k::SourceRead, &M68k::OpcodeUnlk, &M68k::CpuFetch, nullptr, };

// ILLEGAL
M68k::Func M68k::IllegalInstruction_[] = { &M68k::DecodeNotSupported, &M68k::NotSupported, &M68k::NotSupported2, &M68k::NotSupported3, &M68k::SourceRead, &M68k::NotSupported4, &M68k::CpuFetch, nullptr, };

// Address error : like the others, with 4 more words on the stack
M68k::Func M68k::AddressError_[] = { &M68k::DecodeNotSupported, &M68k::NotSupported, &M68k::NotSupported2, &M68k::StackFaultOpcode, &M68k::StackFaultAddress, &M68k::StackFaultStatus,
                                     &M68k::NotSupported3, &M68k::SourceRead, &M68k::NotSupported4, &M68k::CpuFetch, nullptr, };
M68k::Func M68k::Halted_[] = { &M68k::Halt, nullptr, };

// WIP
M68k::Func M68k::Sbcd_[] = { &M68k::DecodeAbcd, &M68k::SourceFetch, &M68k::SourceRead, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeSbcd, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };

M68k::Func M68k::Movep_[] = { &M68k::DecodeMovep, &M68k::OperandFetch, &M68k::OpcodeMovep, &M68k::CpuFetch, nullptr };
M68k::Func M68k::Nbcd_[] = { &M68k::DecodeNot, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeNbcd, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Tas_[] = { &M68k::DecodeTas, &M68k::DestinationFetch, &M68k::DestinationRead, &M68k::OpcodeTas, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };
M68k::Func M68k::Rtr_[] = { &M68k::DecodeRtr, &M68k::SourceRead, &M68k::OpcodeRtr, &M68k::SourceRead, &M68k::OpcodeRtr2, &M68k::CpuFetch, &M68k::OperandFinished, nullptr };


M68k::M68k() : pc_(0), sr_(0), current_state_(0),
                  current_phase_(Phase::STATE_FETCH), 
                  current_bus_operation_(nullptr), current_waiting_instruction_(nullptr), bus_granted_(false), 
                  next_bus_operation_(nullptr), next_waiting_instruction_(nullptr),source_alu_(nullptr),destination_alu_(nullptr),
                  irc_ready_(false), new_opcode_ (0), idle_clocks_(0), starting_(false), source_factory_(a_, d_, &pc_, &usp_, &ssp_, &sr_), destination_factory_(a_, d_, &pc_, &usp_, &ssp_, &sr_),
                  register_list_(a_, d_, &pc_, &source_factory_, &usp_, &ssp_, &sr_), pc_alu_(&pc_), mask_(0), logger_(nullptr)

{
   memset(d_, 0, sizeof(d_));
   memset(a_, 0, sizeof(a_));

   InitOpcodes();
}

M68k::~M68k()
= default;

////////////////////////////////////////////
// Member acces
void M68k::SetBus(Bus* bus)
{
   bus_ = bus;
}


////////////////////////////////////
// Main function : Tick
// One CPU clock
void M68k::Tick()
{
   if (new_opcode_ != 0)
   {
      // The CPU stopped before the first step of an instruction
      new_opcode_ = 0;
      starting_ = true;
      if (current_working_list_ == working_array_[ird_])
         idle_clocks_ += internal_clocks_[ird_];
   }
   // Internal operation : the bus is not used
   if (idle_clocks_ > 0)
   {
      idle_clocks_--;
      return;
   }
   if (starting_)
   {
      // The instruction starts in the clock which follows the previous one : its first bus cycle starts now
      starting_ = false;
      Execute();
      if (idle_clocks_ > 0)
         idle_clocks_--;
      else if (new_opcode_ == 0)
         BusManagement();
   }
   else
   {
      BusManagement();
      Execute();
   }
}

// Go through the steps of the instruction until one has to wait
void M68k::Execute()
{
   while ((new_opcode_ == 0) && ((this->*current_function_)()))
   {
      CheckInvalidAddressingMode();
      index_list_++;
      if (current_working_list_[index_list_] == nullptr)
      {
         // Check for interrupt ?
         if (int_  > 0 && int_ > ((sr_ >> 8)&0x7) ) // todo : Test int against current priority of the cpu
         {
            // do it
            // Act like a trap, and set current priority to int priority 
            INT();
            int_ = 0;
         }
         else
         {
            // Fetch next opcode
            // save last opcodes
            last_opcodes[(op_index++) & LAST_OPCODE_SIZE] = pc_-4;
            instruction_address_ = pc_ - 4;

            current_working_list_ = M68k::working_array_[ird_];
            current_function_ = *current_working_list_;
            index_list_ = 0;
            new_opcode_ = 2;
         }
      }
      else
      {
         current_function_ = current_working_list_[index_list_];
      }
   }
}

////////////////////////////////////////////
// Initialisation
void M68k::AddCommand(unsigned short bits_used, unsigned short mask, M68k::Func func [])
{
   for (auto opcode = 0; opcode < 0x10000; opcode++)
   {
      if ((opcode & bits_used) == mask)
      {
         working_array_[opcode] = func;
      }
   }
}

// Opcodes of the 68000. Each line gives the opcode pattern and the addressing modes allowed in the 6 low bits
// (one bit per mode : Dn An (An) (An)+ -(An) d(An) d(An,Xn) abs.w abs.l d(PC) d(PC,Xn) #). 0 : the pattern is complete.
bool M68k::IsLegalOpcode(unsigned short opcode)
{
   enum { ALL = 0xFFF, DATA = 0xFFD, ALTERABLE = 0x1FF, DATA_ALT = 0x1FD, MEM_ALT = 0x1FC, CONTROL = 0x7E4, NO_IMM = 0x7FD };
   static const struct { unsigned short bits, value, modes; } rules[] = {
      // Immediate and bits
      { 0xFFFF, 0x003C, 0 }, { 0xFFFF, 0x007C, 0 }, { 0xFFFF, 0x023C, 0 }, { 0xFFFF, 0x027C, 0 }, { 0xFFFF, 0x0A3C, 0 }, { 0xFFFF, 0x0A7C, 0 },
      { 0xF9C0, 0x0000, DATA_ALT }, { 0xF9C0, 0x0040, DATA_ALT }, { 0xF9C0, 0x0080, DATA_ALT },   // ORI ANDI SUBI ADDI
      { 0xFFC0, 0x0A00, DATA_ALT }, { 0xFFC0, 0x0A40, DATA_ALT }, { 0xFFC0, 0x0A80, DATA_ALT },   // EORI
      { 0xFFC0, 0x0C00, DATA_ALT }, { 0xFFC0, 0x0C40, DATA_ALT }, { 0xFFC0, 0x0C80, DATA_ALT },   // CMPI
      { 0xFFC0, 0x0800, NO_IMM }, { 0xFFC0, 0x0840, DATA_ALT }, { 0xFFC0, 0x0880, DATA_ALT }, { 0xFFC0, 0x08C0, DATA_ALT },
      { 0xF1C0, 0x0100, DATA }, { 0xF1C0, 0x0140, DATA_ALT }, { 0xF1C0, 0x0180, DATA_ALT }, { 0xF1C0, 0x01C0, DATA_ALT },
      { 0xF138, 0x0108, 0 },                                                                     // MOVEP
      // Miscellaneous
      { 0xF9C0, 0x4000, DATA_ALT }, { 0xF9C0, 0x4040, DATA_ALT }, { 0xF9C0, 0x4080, DATA_ALT },   // NEGX CLR NEG NOT
      { 0xFFC0, 0x4A00, DATA_ALT }, { 0xFFC0, 0x4A40, DATA_ALT }, { 0xFFC0, 0x4A80, DATA_ALT },   // TST
      { 0xFFC0, 0x40C0, DATA_ALT }, { 0xFFC0, 0x44C0, DATA }, { 0xFFC0, 0x46C0, DATA },           // SR / CCR
      { 0xFFC0, 0x4800, DATA_ALT }, { 0xFFC0, 0x4AC0, DATA_ALT },                                 // NBCD TAS
      { 0xFFC0, 0x4840, CONTROL }, { 0xFFF8, 0x4840, 0 }, { 0xFFB8, 0x4880, 0 },                  // PEA SWAP EXT
      { 0xFF80, 0x4880, 0x1F4 }, { 0xFF80, 0x4C80, 0x7EC },                                       // MOVEM
      { 0xF1C0, 0x41C0, CONTROL }, { 0xF1C0, 0x4180, DATA },                                      // LEA CHK
      { 0xFFC0, 0x4E80, CONTROL }, { 0xFFC0, 0x4EC0, CONTROL },                                   // JSR JMP
      { 0xFFF0, 0x4E40, 0 }, { 0xFFF0, 0x4E50, 0 }, { 0xFFF0, 0x4E60, 0 },                        // TRAP LINK UNLK MOVE USP
      { 0xFFFC, 0x4E70, 0 }, { 0xFFFF, 0x4E75, 0 }, { 0xFFFE, 0x4E76, 0 },
      // ADDQ SUBQ Scc DBcc
      { 0xF0C0, 0x5000, DATA_ALT }, { 0xF0C0, 0x5040, ALTERABLE }, { 0xF0C0, 0x5080, ALTERABLE },
      { 0xF0C0, 0x50C0, DATA_ALT }, { 0xF0F8, 0x50C8, 0 },
      { 0xF000, 0x6000, 0 }, { 0xF100, 0x7000, 0 },
      // OR DIV SBCD
      { 0xF1C0, 0x8000, DATA }, { 0xF1C0, 0x8040, DATA }, { 0xF1C0, 0x8080, DATA }, { 0xF0C0, 0x80C0, DATA },
      { 0xF1C0, 0x8100, MEM_ALT }, { 0xF1C0, 0x8140, MEM_ALT }, { 0xF1C0, 0x8180, MEM_ALT }, { 0xF1F0, 0x8100, 0 },
      // SUB ADD
      { 0xB1C0, 0x9000, DATA }, { 0xB1C0, 0x9040, ALL }, { 0xB1C0, 0x9080, ALL }, { 0xB0C0, 0x90C0, ALL },
      { 0xB1C0, 0x9100, MEM_ALT }, { 0xB1C0, 0x9140, MEM_ALT }, { 0xB1C0, 0x9180, MEM_ALT },
      { 0xB1F0, 0x9100, 0 }, { 0xB1F0, 0x9140, 0 }, { 0xB1F0, 0x9180, 0 },
      // CMP EOR CMPM
      { 0xF1C0, 0xB000, DATA }, { 0xF1C0, 0xB040, ALL }, { 0xF1C0, 0xB080, ALL }, { 0xF0C0, 0xB0C0, ALL },
      { 0xF1C0, 0xB100, DATA_ALT }, { 0xF1C0, 0xB140, DATA_ALT }, { 0xF1C0, 0xB180, DATA_ALT },
      { 0xF1F8, 0xB108, 0 }, { 0xF1F8, 0xB148, 0 }, { 0xF1F8, 0xB188, 0 },
      // AND MUL ABCD EXG
      { 0xF1C0, 0xC000, DATA }, { 0xF1C0, 0xC040, DATA }, { 0xF1C0, 0xC080, DATA }, { 0xF0C0, 0xC0C0, DATA },
      { 0xF1C0, 0xC100, MEM_ALT }, { 0xF1C0, 0xC140, MEM_ALT }, { 0xF1C0, 0xC180, MEM_ALT },
      { 0xF1F0, 0xC100, 0 }, { 0xF1F0, 0xC140, 0 }, { 0xF1F8, 0xC188, 0 },
      // Shifts
      { 0xF0C0, 0xE000, 0 }, { 0xF0C0, 0xE040, 0 }, { 0xF0C0, 0xE080, 0 }, { 0xF8C0, 0xE0C0, MEM_ALT },
   };
   const unsigned int mode = (opcode >> 3) & 7;
   const unsigned int reg = opcode & 7;
   const unsigned int mode_bit = (mode < 7) ? (1u << mode) : ((reg < 5) ? (1u << (7 + reg)) : 0);

   // MOVE : two addressing modes. Bytes can not be moved from or to an address register.
   if ((opcode & 0xC000) == 0 && (opcode & 0x3000) != 0)
   {
      const unsigned int dest_mode = (opcode >> 6) & 7;
      const unsigned int dest_reg = (opcode >> 9) & 7;
      const unsigned int dest_bit = (dest_mode < 7) ? (1u << dest_mode) : ((dest_reg < 5) ? (1u << (7 + dest_reg)) : 0);
      const bool byte = (opcode & 0x3000) == 0x1000;
      return (mode_bit & (byte ? DATA : ALL)) && (dest_bit & (byte ? DATA_ALT : ALTERABLE));
   }
   for (const auto& rule : rules)
   {
      if ((opcode & rule.bits) == rule.value && (rule.modes == 0 || (rule.modes & mode_bit)))
         return true;
   }
   return false;
}

// Clocks of an instruction which are not bus cycles, when they only depend on the opcode (M68000 User's Manual, section 8).
// The clocks which depend on the data (shifts, multiplications, divisions...) are added when the instruction is executed.
unsigned int M68k::InternalClocks(unsigned short opcode)
{
   const unsigned int mode = (opcode >> 3) & 7;
   const unsigned int reg = opcode & 7;
   const unsigned int size = (opcode >> 6) & 3;
   const bool index = mode == 6 || (mode == 7 && reg == 3);
   const bool memory = mode >= 2 && !(mode == 7 && reg == 4);
   // Address computation
   const unsigned int ea = (index || mode == 4) ? 2 : 0;
   // Long operation on a register : 2 clocks with a memory operand, 4 otherwise
   const unsigned int long_register = memory ? 2 : 4;

   switch (opcode >> 12)
   {
   case 0x0:
      if ((opcode & 0x138) == 0x108) return 0;                                               // MOVEP
      if ((opcode & 0xBF) == 0x3C && (opcode & 0x100) == 0) return 12;                       // to CCR / SR
      if ((opcode & 0x100) || (opcode & 0xF00) == 0x800)
      {
         // BTST BCHG BCLR BSET
         if (mode != 0) return ea;
         return (size == 2) ? 4 : 2;
      }
      if (size == 2 && mode == 0) return ((opcode & 0xF00) == 0xC00) ? 2 : 4;
      return ea;
   case 0x1: case 0x2: case 0x3:
      return ea + ((((opcode >> 6) & 7) == 6) ? 2 : 0);
   case 0x4:
      if ((opcode & 0x1C0) == 0x1C0) return index ? 4 : 0;                                   // LEA
      if ((opcode & 0x1C0) == 0x180) return 6 + ea;                                          // CHK
      if ((opcode & 0xFC0) == 0x0C0) return ea + (mode == 0 ? 2 : 4);                        // MOVE from SR
      if ((opcode & 0xDC0) == 0x4C0) return ea + 8;                                          // MOVE to CCR / SR
      if ((opcode & 0xFC0) == 0x800) return ea + (mode == 0 ? 2 : 0);                        // NBCD
      if ((opcode & 0xFC0) == 0x840) return index ? 4 : 0;                                   // PEA, SWAP
      if ((opcode & 0xB80) == 0x880)
      {
         // MOVEM : a load reads one more word. The pre-decrement takes no time.
         if (mode == 0) return 0;                                                            // EXT
         return (index ? 2 : 0) + ((opcode & 0x400) ? 4 : 0);
      }
      if ((opcode & 0xFC0) == 0xAC0) return mode == 0 ? 0 : ea + 2;                          // TAS
      if ((opcode & 0xF00) == 0xA00) return ea;                                              // TST
      if ((opcode & 0xF80) == 0xE80) return index ? 6 : (mode == 5 || (mode == 7 && reg != 1)) ? 2 : 0;   // JSR JMP
      if ((opcode & 0xF00) == 0xE00) return 0;
      if ((opcode & 0xF00) == 0x200)
         return ea + (mode == 0 ? (size == 2 ? 2 : 0) : (size == 2 ? 8 : 4));                // CLR reads its destination
      return ea + ((size == 2 && mode == 0) ? 2 : 0);                                        // NEG NEGX NOT
   case 0x5:
      if (size == 3) return (mode == 1) ? 2 : ea;                                            // DBcc Scc
      if (mode == 1) return size == 0 ? 0 : 4;
      return ea + ((size == 2 && mode == 0) ? 4 : 0);                                        // ADDQ SUBQ
   case 0x6:
      return ((opcode & 0xF00) == 0x100) ? 2 : 0;                                            // BSR
   case 0x7:
      return 0;
   case 0x8: case 0x9: case 0xB: case 0xC: case 0xD:
   {
      const unsigned int line = opcode >> 12;
      if (size == 3)
      {
         if (line == 0x8 || line == 0xC) return ea;                                          // DIV MUL
         if (line == 0xB) return ea + 2;                                                     // CMPA
         return ea + ((opcode & 0x100) ? long_register : 4);                                 // ADDA SUBA
      }
      if ((opcode & 0x100) == 0)
         return ea + (size == 2 ? (line == 0xB ? 2 : long_register) : 0);                    // to Dn, CMP
      if (line == 0xB)
      {
         if (mode == 1) return 0;                                                            // CMPM
         return ea + ((size == 2 && mode == 0) ? 4 : 0);                                     // EOR
      }
      if (mode <= 1)
      {
         if (line == 0xC && size != 0) return 2;                                             // EXG
         if (line == 0xC || line == 0x8) return 2;                                           // ABCD SBCD
         return (mode == 1) ? 2 : (size == 2 ? 4 : 0);                                       // ADDX SUBX
      }
      return ea;
   }
   case 0xE:
      if (size == 3) return ea;
      return size == 2 ? 4 : 2;                                                              // + 2 per bit
   default:
      return 0;
   }
}

void M68k::InitOpcodes()
{
   ///////////////////////////////////////////////////////////
   // Opcode definitions 

   // Everything is Illegal by default.
   AddCommand(0x0000, 0x0000, IllegalInstruction_);

   // ** 00 - Move - 01, 02, 03
   AddCommand(0xC000, 0x0000, Move_);

   // ** 0000
   AddCommand(0xF0C0, 0x00C0, Bset_);
   AddCommand(0xF1C0, 0x0180, Bclr_);
   AddCommand(0xF1C0, 0x0100, Btst_dn_);
   AddCommand(0xF1C0, 0x0140, Bchg_dn_);
   AddCommand(0xF138, 0x0108, Movep_);
   AddCommand(0xFF00, 0x0600, AddI_);
   AddCommand(0xFF00, 0x0200, Andi_);
   AddCommand(0xFF00, 0x0000, Ori_);
   AddCommand(0xFF00, 0x0A00, Eori_);
   AddCommand(0xFF00, 0x0C00, CmpI_);
   AddCommand(0xFF00, 0x0400, SubI_);
   AddCommand(0xFFC0, 0x0880, Bclr_);
   AddCommand(0xFFC0, 0x0800, Btst_);
   AddCommand(0xFFC0, 0x0840, Bchg_);
   AddCommand(0xFFFF, 0x007C, OriSr_);
   AddCommand(0xFFFF, 0x003C, OriToCcr_);
   AddCommand(0xFFFF, 0x0A3C, EoriToCcr_);
   AddCommand(0xFFFF, 0x0A7C, EoriSr_);
   AddCommand(0xFFFF, 0x023C, AndiToCcr_);
   AddCommand(0xFFFF, 0x027C, AndToSr_);
   // ** 0001 : 1
   // ** 0010 : 2
   // ** 0011 : 3
   // ** 0100 : 4
   AddCommand(0xF1C0, 0x41C0, Lea_);
   AddCommand(0xF1C0, 0x4180, Chk_);
   AddCommand(0xFB80, 0x4880, Movem_);
   AddCommand(0xFF00, 0x4400, Neg_);
   AddCommand(0xFF00, 0x4200, Clr_);
   AddCommand(0xFF00, 0x4A00, Tst_);
   AddCommand(0xFF00, 0x4600, Not_);
   AddCommand(0xFF00, 0x4000, Negx_);
   AddCommand(0xFFB8, 0x4880, Ext_);
   AddCommand(0xFFC0, 0x4EC0, Jmp_);
   AddCommand(0xFFC0, 0x4E80, Jsr_);
   AddCommand(0xFFC0, 0x4840, Pea_);
   AddCommand(0xFFC0, 0x40C0, MoveFromSr_);
   AddCommand(0xFFC0, 0x46C0, MoveToSr_);
   AddCommand(0xFFC0, 0x44C0, MoveToCcr_);
   AddCommand(0xFFC0, 0x4800, Nbcd_);
   AddCommand(0xFFC0, 0x4AC0, Tas_);
   AddCommand(0xFFF0, 0x4E60, MoveUsp_);
   AddCommand(0xFFF0, 0x4E40, Trap_);
   AddCommand(0xFFF8, 0x4840, Swap_);
   AddCommand(0xFFF8, 0x4E50, Link_);
   AddCommand(0xFFF8, 0x4E58, Unlk_);
   AddCommand(0xFFFF, 0x4E75, RtsOpcode_);
   AddCommand(0xFFFF, 0x4E73, RteOpcode_);
   AddCommand(0xFFFF, 0x4AFC, IllegalInstruction_);
   AddCommand(0xFFFF, 0x4E70, Reset_);
   AddCommand(0xFFFF, 0x4E71, Nop_);
   AddCommand(0xFFFF, 0x4E72, Stop_);
   AddCommand(0xFFFF, 0x4E76, Trapv_);
   AddCommand(0xFFFF, 0x4E77, Rtr_);
   // ** 0101 : 5
   AddCommand(0xF100, 0x5000, Addq_);
   AddCommand(0xF100, 0x5100, Subq_);// Only of .B.W => An
   AddCommand(0xF0C0, 0x50C0, Scc_);
   AddCommand(0xF0F8, 0x50C8, DBcc_);
   // ** 0110 : 6
   AddCommand(0xF000, 0x6000, Bcc_);
   AddCommand(0xFF00, 0x6100, Bsr_);
   // ** 0111 : 7
   AddCommand(0xF000, 0x7000, Moveq_);
   // ** 1000 : 8
   AddCommand(0xF000, 0x8000, Or_);
   AddCommand(0xF1C0, 0x80C0, Divu_);
   AddCommand(0xF1C0, 0x81C0, Divs_);
   AddCommand(0xF1F0, 0x8100, Sbcd_);
   // ** 1001 : 9
   AddCommand(0xF000, 0x9000, Sub_);
   AddCommand(0xF130, 0x9100, SubX_);
   AddCommand(0xF0C0, 0x90C0, SubA_);
   // ** 1010 : A
   // ** 1011 : B
   AddCommand(0xF000, 0xB000, Eor_);
   AddCommand(0xF138, 0xB108, Cmpm_);
   AddCommand(0xF100, 0xB000, CmpD_);
   AddCommand(0xF0C0, 0xB0C0, CmpA_L_);
   // ** 1100 : C
   AddCommand(0xF000, 0xC000, And_);
   AddCommand(0xF130, 0xC100, Exg_);
   AddCommand(0xF1C0, 0xC0C0, Mulu_);
   AddCommand(0xF1C0, 0xC1C0, Muls_);
   AddCommand(0xF1F0, 0xC100, Abcd_);
   // ** 1101 : D
   AddCommand(0xF000, 0xD000, Add_);
   AddCommand(0xF130, 0xD100, AddX_);
   AddCommand(0xF0C0, 0xD0C0, AddA_);
   // ** 1110 : E
   AddCommand(0xF018, 0xE000, Asd2_);
   AddCommand(0xF018, 0xE008, Lsd2_);
   AddCommand(0xF018, 0xE010, Roxd2_);
   AddCommand(0xF018, 0xE018, Rod2_);
   AddCommand(0xFEC0, 0xE0C0, Asd_);
   AddCommand(0xFEC0, 0xE2C0, Lsd_);
   AddCommand(0xFEC0, 0xE4C0, Roxd_);
   AddCommand(0xFEC0, 0xE6C0, Rod_);
   // ** 1111 : F

   // The patterns above are wide : remove what does not exist
   for (unsigned int opcode = 0; opcode < 0x10000; opcode++)
   {
      if (!IsLegalOpcode(static_cast<unsigned short>(opcode)))
         working_array_[opcode] = IllegalInstruction_;
      internal_clocks_[opcode] = (working_array_[opcode] == IllegalInstruction_) ? 0 : static_cast<unsigned char>(InternalClocks(static_cast<unsigned short>(opcode)));
   }
}

// Reset
void M68k::Reset()
{
   // Reset : Address 0 goes to supervisor stack
   ssp_ = bus_->Read32(0);
   // Supervisor, trace off, interrupts masked (CCR is not affected)
   sr_ = (sr_ & 0x00FF) | 0x2700;
   // pc is loaded from offset 4 
   pc_ = bus_->Read32(4);

   int_ = 0;

   // Drop any bus cycle in progress
   current_bus_operation_ = nullptr;
   current_waiting_instruction_ = nullptr;
   next_bus_operation_ = nullptr;
   next_waiting_instruction_ = nullptr;
   current_state_ = 0;
   irc_ready_ = false;
   bus_granted_ = false;
   idle_clocks_ = 0;
   starting_ = false;

   // todo : We could upgrade this with 'real' memory reads (but is it really necessary)

   Fetch();
   new_opcode_ = 1;
   current_working_list_ = ResetList_;
   current_function_ = *current_working_list_;
   index_list_ = 0;

   
}


///////////////////////////////////////////////
// Flags functions
// todo

///////////////////////////////////////////////
// Bus functions

// BUS IDLE
bool M68k::BusIdle(unsigned int& cycle)
{
   // todo : is there other rules to handle this properly ?
   if (bus_granted_)
   {
      // Now, wait for the BR/BGACK to be released
      if ( bus_->GetBGACK() && bus_->GetBR())
      {
         bus_granted_ = false;
         return true;
      }
   }
   else
   {
      // Does someone want the bus ?
      if (bus_->GetBR())
      {
         bus_->SetBG(Bus::ACTIVE);
         bus_granted_ = true;

         return false;
      }
   }
   return true;
}

// READ CYCLE : 
// Data used :
// - cycle number (incremented if necessary)
// - current_adress_ : address to access
// - current_data_ (output)
bool M68k::ReadCycle (unsigned int& cycle)
{
   switch (cycle)
   {
   case 0:
      // Set address demand to bus
      bus_->Read(current_address_);
      ++cycle;
      break;
   case 1:
   default:
      // Wait for AS + DTACK : Wait for the bus to give informations
      return (bus_->ReadFinished(current_data_));
      break;
   }

   /*switch (cycle)
   {
   case 0:     
      bus_->SetFC(0);
      bus_->SetRW(Bus::ACTIVE);
               // set FC0-2
               // Set RW to Read
      ++cycle;
      break;
   case 1:
               // Set address to address bus
      bus_->SetAddress(current_address_);
      ++cycle;
      break;
   case 2:
      // AS
      bus_->SetAS(Bus::ACTIVE, true);
      // LDS
      // todo

      ++cycle;
      break;
   case 3:
      // No operation
      ++cycle;
      break;
   case 4:
      // Wait for (DTACK or BERR) 
      // or VPA -> Peripheral cycle
      if (bus_->GetDTACK() == Bus::ACTIVE)
      {
         ++cycle;
      }
      else if (bus_->GetBERR() == Bus::ACTIVE)
      {
         // todo 
         ++cycle;
      }
      else if (bus_->GetVPA() == Bus::ACTIVE)
      {
         // todo 
         ++cycle;
      }
      break;
   case 5:
      // No operation
      ++cycle;
      break;
   case 6:
      // * data is set on the bus *
      current_data_ = bus_->GetData();
      ++cycle;
      break;
   case 7:
      // Get data from data bus
      // Negate AS and LDS
      bus_->SetAS(Bus::INACTIVE, false);

      // Addr : high impedance

      // DTACK / BERR are negated
      bus_->SetDTACK(Bus::INACTIVE);
      bus_->SetBERR(Bus::INACTIVE);
      ++cycle;
      return true;
      break;
   }*/
   return false;
}

bool M68k::WriteCycle(unsigned int& cycle)
{
   switch (cycle)
   {
   case 0:
      // Set address demand to bus
      bus_->Write(current_address_, current_data_);
      ++cycle;
      break;
   case 1:
   default:
      // Wait for AS + DTACK : Wait for the bus to give informations
      return (bus_->WriteFinished());
      break;
   }
   /*
   switch (cycle)
   {
   case 0:
      bus_->SetFC(0);
      bus_->SetRW(Bus::ACTIVE);
      // set FC0-2
      // Set RW to Read
      ++cycle;
      break;
   case 1:
      // Set address to address bus
      bus_->SetAddress(current_address_);
      ++cycle;
      break;
   case 2:
      // AS
      bus_->SetAS(Bus::ACTIVE, false);
      bus_->SetRW(Bus::INACTIVE);
      // LDS
      // todo

      ++cycle;
      break;
   case 3:
      // No operation
      bus_->SetData(current_data_);
      ++cycle;
      break;
   case 4:
      // Assert LDS or DS
      // Wait for (DTACK or BERR) 
      // or VPA -> Peripheral cycle
      if (bus_->GetDTACK() == Bus::ACTIVE)
      {
         ++cycle;
      }
      else if (bus_->GetBERR() == Bus::ACTIVE)
      {
         // todo 
         ++cycle;
      }
      else if (bus_->GetVPA() == Bus::ACTIVE)
      {
         // todo 
         ++cycle;
      }
      
      break;
   case 5:
   case 6:
      // No operation
      ++cycle;
      break;
   case 7:
      // Get data from data bus
      // Negate AS and LDS
      bus_->SetAS(Bus::INACTIVE, false);

      // Addr : high impedance

      // DTACK / BERR are negated
      bus_->SetDTACK(Bus::INACTIVE);
      bus_->SetBERR(Bus::INACTIVE);
      ++cycle;
      return true;
      break;
   }*/
   return false;
}

///////////////////////////////
// Main bus management
void M68k::BusManagement ()
{
   // Bus handling :
   // Nothing to do ? Idle the bus
   // todo : maybe we should make a more smart choice, depending on the length of any waiting request ?
   if (current_bus_operation_ == nullptr )
   {
      if (next_bus_operation_ == nullptr)
      {
         // Otherwise : Bus ready for request
         current_bus_operation_ = &M68k::BusIdle;
         current_state_ = 0;
      }
      else if (next_size_ != 0 && (next_address_ & 1))
      {
         // Word access at an odd address : the bus cycle does not take place
         AddressError();
         return;
      }
      else
      {
         current_bus_operation_ = next_bus_operation_;
         current_waiting_instruction_ = next_waiting_instruction_;
         current_address_ = next_address_;// &0xFFFFFFFE;  // bit 0 is 0
         current_data_ = next_data_;
         // Check if .b, UDS/LDS
         if (next_size_ == 0)
         {
            if (current_address_ & 1)
            {
               current_address_ -=1;
               //
               bus_->SetBusActive(1);
            }
            else
            {
               current_data_ <<= 8;
               bus_->SetBusActive(2);
            }
            
         }
         else
         {
            bus_->SetBusActive(3);
         }
         next_waiting_instruction_ = nullptr;
         next_bus_operation_ = nullptr;
         next_address_ = 0;
         // Set next waiting bus operation
         current_state_ = 0;

      }
   }

   // Execute what's planned
   if ((this->*current_bus_operation_)(current_state_))
   {
      // Call the end-of-cycle instruction
      if (current_waiting_instruction_ != nullptr)
      {
         (this->*current_waiting_instruction_)();
         current_waiting_instruction_ = nullptr;
      }
      current_bus_operation_ = nullptr;
   }
}

////////////////////////////////////
// Generic Helper functions

// Address register, A7 being the active stack pointer
unsigned int& M68k::AddressRegister(unsigned int number)
{
   if (number < 7) return a_[number];
   return (sr_ & 0x2000) ? ssp_ : usp_;
}

unsigned int M68k::ReadOperand(AddressingMode* operand, unsigned int size)
{
   switch (size)
   {
   case 0: return operand->GetU8();
   case 1: return operand->GetU16();
   default: return operand->GetU32();
   }
}

// N and Z from the result, V and C cleared, X not affected
void M68k::SetFlagsLogic(unsigned int result, unsigned int size)
{
   sr_ &= ~(F_N | F_Z | F_V | F_C);
   if ((result & MaskZero[size]) == 0) sr_ |= F_Z;
   if (result & MaskSign[size]) sr_ |= F_N;
}

// destination + source + x. With keep_zero (ADDX), Z is only cleared.
unsigned int M68k::AddWithFlags(unsigned int source, unsigned int destination, unsigned int x, unsigned int size, bool keep_zero)
{
   const unsigned int result = (destination + source + x) & MaskZero[size];
   const bool zero = (result == 0) && (!keep_zero || (sr_ & F_Z));
   sr_ &= ~(F_X | F_N | F_Z | F_V | F_C);
   if (zero) sr_ |= F_Z;
   if (result & MaskSign[size]) sr_ |= F_N;
   if ((source ^ result) & (destination ^ result) & MaskSign[size]) sr_ |= F_V;
   if (((source & destination) | (~result & (source | destination))) & MaskSign[size]) sr_ |= F_C | F_X;
   return result;
}

// destination - source - x. With keep_zero (SUBX, NEGX), Z is only cleared.
unsigned int M68k::SubWithFlags(unsigned int source, unsigned int destination, unsigned int x, unsigned int size, bool keep_zero)
{
   const unsigned int result = (destination - source - x) & MaskZero[size];
   const bool zero = (result == 0) && (!keep_zero || (sr_ & F_Z));
   sr_ &= ~(F_X | F_N | F_Z | F_V | F_C);
   if (zero) sr_ |= F_Z;
   if (result & MaskSign[size]) sr_ |= F_N;
   if ((source ^ destination) & (destination ^ result) & MaskSign[size]) sr_ |= F_V;
   if (((source & ~destination) | (result & (source | ~destination))) & MaskSign[size]) sr_ |= F_C | F_X;
   return result;
}

// Flags of destination - source, X not affected
void M68k::Compare(unsigned int source, unsigned int destination, unsigned int size)
{
   const unsigned short x = sr_ & F_X;
   SubWithFlags(source, destination, 0, size, false);
   sr_ = (sr_ & ~F_X) | x;
}

// Decimal subtraction, as done by the 68000 (including N, V and operands which are not BCD)
unsigned int M68k::SubDecimal(unsigned int source, unsigned int destination)
{
   const unsigned int x = (sr_ & F_X) ? 1 : 0;
   const unsigned int binary = destination - source - x;
   const unsigned int borrow = ((~destination & source) | (binary & ~destination) | (binary & source)) & 0x88;
   const unsigned int result = binary - (borrow - (borrow >> 2));
   sr_ &= ~(F_X | F_N | F_V | F_C);
   if ((borrow | (~binary & result)) & 0x80) sr_ |= F_C | F_X;
   if (binary & ~result & 0x80) sr_ |= F_V;
   if (result & 0x80) sr_ |= F_N;
   if (result & 0xFF) sr_ &= ~F_Z;
   return result & 0xFF;
}

// Shifts and rotations, one bit at a time like the 68000. type is the opcode field : 0 AS, 1 LS, 2 ROX, 3 RO
unsigned int M68k::ShiftWithFlags(unsigned int type, bool right, unsigned int value, unsigned int count, unsigned int size)
{
   const unsigned int sign = MaskSign[size];
   unsigned int x = (sr_ & F_X) ? 1 : 0;
   unsigned int carry = (type == 2) ? x : 0;
   bool overflow = false;
   value &= MaskZero[size];

   for (unsigned int i = 0; i < count; i++)
   {
      carry = right ? (value & 1) : ((value & sign) ? 1 : 0);
      unsigned int bit_in = 0;
      if (type == 0) bit_in = (right && (value & sign)) ? 1 : 0;
      else if (type == 2) bit_in = x;
      else if (type == 3) bit_in = carry;

      if (right)
      {
         value = (value >> 1) | (bit_in ? sign : 0);
      }
      else
      {
         value = ((value << 1) & MaskZero[size]) | bit_in;
         // ASL : V is set if the sign changes at any time
         if (type == 0 && ((value & sign) ? 1u : 0u) != carry) overflow = true;
      }
      if (type != 3) x = carry;
   }
   SetFlagsLogic(value, size);
   if (overflow) sr_ |= F_V;
   if (carry) sr_ |= F_C;
   if (x) sr_ |= F_X; else sr_ &= ~F_X;
   return value;
}

// Shift or rotation of a data register
unsigned int M68k::ShiftRegister()
{
   const unsigned int size = (ird_ >> 6) & 3;
   unsigned int count = (ird_ >> 9) & 0x7;
   if (ird_ & 0x20)
      count = d_[count] & 0x3F;
   else if (count == 0)
      count = 8;

   unsigned int& reg = d_[ird_ & 0x7];
   const unsigned int result = ShiftWithFlags((ird_ >> 3) & 3, (ird_ & 0x100) == 0, reg, count, size);
   reg = (reg & ~MaskZero[size]) | result;
   idle_clocks_ += 2 * count;
   Fetch();
   return true;
}

// Shift or rotation of one bit of a memory word
unsigned int M68k::ShiftMemory()
{
   return WriteResult(ShiftWithFlags((ird_ >> 9) & 3, (ird_ & 0x100) == 0, destination_alu_->GetU16(), 1, 1));
}

// Store the result of the instruction in its destination, then fetch
unsigned int M68k::WriteResult(unsigned int value)
{
   destination_alu_->WriteInput(value);
   return WriteSourceToDestination();
}

void M68k::EvalCondition()
{
   switch (conditon_)
   {
   case COND_CARRY_CLEAR:
      condition_true_ = !(sr_ & F_C);
      break;
   case COND_CARRY_SET:
      condition_true_ = (sr_ & F_C);
      break;
   case COND_EQUAL:
      condition_true_ = (sr_ & F_Z);
      break;
   case COND_GREATER_EQUAL:
      condition_true_ = ((sr_ & F_N) && (sr_ & F_V) ) || (((sr_ & F_N) == 0) && ((sr_ & F_V) == 0));
      break;
   case COND_GREATER_THAN:
      condition_true_ = ((sr_ & F_N) && (sr_ & F_V) && ((sr_ & F_Z) == 0))
         || (((sr_ & F_N) == 0) && ((sr_ & F_V) == 0) && (sr_ & F_Z) == 0);
      break;
   case COND_HIGHER:
      condition_true_ = ((sr_ & F_C) == 0 && (sr_ & F_Z) == 0);
      break;
   case COND_LESS_EQUAL:
      condition_true_ = (sr_&F_Z) || ((sr_ & F_N) && ((sr_ & F_V) == 0)) || (((sr_ & F_N) == 0) && (sr_ & F_V));
      break;
   case COND_LOWER_SAME:
      condition_true_ = ((sr_ & F_C) || (sr_ & F_Z) );
      break;
   case COND_LESS_THAN:
      condition_true_ = ((sr_ & F_N) && ((sr_ & F_V) == 0)) || (((sr_ & F_N) == 0) && (sr_ & F_V));
      break;
   case COND_MINUS:
      condition_true_ = (sr_ & F_N);
      break;
   case COND_NOT_EQUAL:
      condition_true_ = ((sr_ & F_Z) == 0);
      break;
   case COND_PLUS:
      condition_true_ = ((sr_ & F_N) == 0);
      break;
   case COND_OVERFLOW_CLEAR:
      condition_true_ = ((sr_ & F_V) == 0);
      break;
   case COND_OVERFLOW_SET:
      condition_true_ = ((sr_ & F_V));
      break;
   case COND_TRUE:
      condition_true_ = true;
      break;
   case COND_FALSE:
      condition_true_ = false;
      break;
   }
}

////////////////////////////////////
// Bus command : Fetch
void M68k::Fetch()
{
   next_waiting_instruction_ = &M68k::FetchEnd;
   next_bus_operation_ = &M68k::ReadCycle;
   next_size_ = 1;
   next_address_ = pc_;
}

bool M68k::FetchEnd()
{
   pc_ += 2;
   ir_ = irc_;
   irc_ = current_data_;
   irc_ready_ = true;
   return true;
}

bool M68k::WriteEnd()
{
   write_end_ = true;
   return true;
}

bool M68k::ReadMemoryEndSource()
{
   irc_ready_ = true;
   source_alu_->AddWord( current_data_ );
   return true;
}

bool M68k::ReadMemoryEndDestination()
{
   irc_ready_ = true;
   destination_alu_->AddWord(current_data_);
   return true;
}

//////////////////////////////////
// Cpu command : Execute

// Fetch first opcode
unsigned int M68k::CpuFetchInit()
{
   if (irc_ready_)
   {
      ir_ = irc_;
      current_address_ = pc_;
      irc_ready_ = false;
      Fetch();
      return true;
   }
   return 0;

}

unsigned int M68k::FetchFunction()
{
   next_waiting_instruction_ = &M68k::FetchEnd;
   next_bus_operation_ = &M68k::ReadCycle;
   next_size_ = 1;
   next_address_ = pc_;
   return true;
}

unsigned int M68k::OperandFetch()
{
   if (irc_ready_)
   {
      // Reload IRC from external memory
      irc_ready_ = false;
      // Decode :
      ir_ = irc_;
      return true;
   }
   return false;
}

unsigned int M68k::CpuFetch()
{
   if (irc_ready_)
   {
      ird_ = ir_;
      // Reload IRC from external memory
      irc_ready_ = false;

      // Decode :
      ir_ = irc_;
      return true;
   }
   return 0;
}

unsigned int M68k::ReadMemorySource()
{
   if (irc_ready_)
   {
      source_alu_->AddWord(ir_);
      return SourceFetch();
   }
   return true;
}


unsigned int M68k::SourceRead()
{
   if (!source_alu_->ReadComplete(next_address_))
   {      
      next_size_ = source_alu_->GetSize();
      next_bus_operation_ = &M68k::ReadCycle;
      next_waiting_instruction_ = &M68k::ReadMemoryEndSource;
      current_function_ = &M68k::ReadSource;
      return false;
   }
   return true;
}

unsigned int M68k::OperandFinished()
{
   if (source_alu_ != nullptr)
   {
      source_alu_->Complete();
      source_alu_ = nullptr;
   }
   if (destination_alu_ != nullptr)
   {
      destination_alu_->Complete();
      destination_alu_ = nullptr;
   }
   // TODFIX : If there is still bus operation pending, IT'S NOT CORRECT !
   next_bus_operation_ = current_bus_operation_ = nullptr;
   {
      int dbg = 1;
   }

   return true;
}

unsigned int M68k::DestinationRead()
{
   if (!destination_alu_->ReadComplete(next_address_))
   {
      next_size_ = destination_alu_->GetSize();
      next_bus_operation_ = &M68k::ReadCycle;
      next_waiting_instruction_ = &M68k::ReadMemoryEndDestination;
      current_function_ = &M68k::ReadDestination;
      return false;
   }
   return true;
}

unsigned int M68k::SourceFetch()
{
   source_alu_->Init();
   if (!source_alu_->FetchComplete())
   {
      source_alu_->AddWord(irc_);

   // HERE : this is logical to be done, but it breaks things..
//      irc_ready_ = false;

      Fetch();
      current_function_ = &M68k::FetchSource;
      return false;
   }
   Fetch();
   return true;
}

unsigned int M68k::FetchSource()
{
   // Read something
   if (irc_ready_)
   {
      irc_ready_ = false;
      if (!source_alu_->FetchComplete())
      {
         // use it
         source_alu_->AddWord(irc_);

         // Do we have something to read now ? => No pointed memory for LEA
         Fetch();
         return false;
      }
      else
      {
         Fetch();
         return true;
      }
   }
   return false;
}

unsigned int M68k::ReadSource()
{
   // Read something
   if (irc_ready_)
   {
      irc_ready_ = false;
      if (!source_alu_->ReadComplete(next_address_))
      {
         // Do we have something to read now ? => No pointed memory for LEA
         next_size_ = 1;
         next_bus_operation_ = &M68k::ReadCycle;
         next_waiting_instruction_ = &M68k::ReadMemoryEndSource;
         return false;
      }
      else
         return true;
   }
   return false;
}

unsigned int M68k::ReadDestination()
{
   // Read something
   if (irc_ready_)
   {
      irc_ready_ = false;
      if (!destination_alu_->ReadComplete(next_address_))
      {
         // Do we have something to read now ? => No pointed memory for LEA
         next_size_ = 1;
         next_bus_operation_ = &M68k::ReadCycle;
         next_waiting_instruction_ = &M68k::ReadMemoryEndDestination;
         return false;
      }
      else
      {
         // todo : Fetch to fill the prefetch queue
         return true;
      }
   }
   return false;
}

unsigned int M68k::DestinationFetch()
{
   // The source is read : its post-increment is done before the destination address is computed
   if (source_alu_ != nullptr) source_alu_->Complete();
   destination_alu_->Init();
   if (!destination_alu_->FetchComplete())
   {
      destination_alu_->AddWord(irc_);

      Fetch();
      current_function_ = &M68k::FetchDestination;
      return false;
   }
   return true;
}

unsigned int M68k::FetchDestination()
{
   // Read something
   if (irc_ready_)
   {
      irc_ready_ = false;
      if (!destination_alu_->FetchComplete())
      {
         // use it
         destination_alu_->AddWord(irc_);
         Fetch();
         // Do we have something to read now ? => No pointed memory for LEA
         return false;
      }
      else
         return true;
   }
   return false;
}


unsigned int M68k::DecodeDestination()
{
   if (!destination_alu_->FetchComplete())
   {
      Fetch();
      current_function_ = &M68k::FetchDestination;
      return false;
   }
   return true;

}

unsigned int M68k::WaitForDestination()
{
   if (irc_ready_)
   {
      irc_ready_ = false;
      // use it
      destination_alu_->AddWord(irc_);

      return DecodeDestination();
   }
   return false;

}

unsigned int M68k::WriteSourceToDestinationSimple()
{
   // Any further read necessary ?
   //if (destination_alu_->WriteInput(source_alu_))
   if (!destination_alu_->WriteComplete())
   {
      write_end_ = false;
      next_size_ = 1;
      next_bus_operation_ = &M68k::WriteCycle;
      next_waiting_instruction_ = &M68k::WriteEnd;
      next_data_ = destination_alu_->WriteNextWord(next_address_);
      current_function_ = &M68k::WaitForWriteSourceToDestinationSimple;
      return false;
   }
   return true;
}

unsigned int M68k::WaitForWriteSourceToDestinationSimple()
{
   if (write_end_)
   {
      write_end_ = false;
      // use it
      //destination_alu_->WordIsWritten();

      return WriteSourceToDestinationSimple();
   }
   return false;

}

unsigned int M68k::WriteSourceToDestination()
{
   // Any further read necessary ?
   //if (destination_alu_->WriteInput(source_alu_))
   if (!destination_alu_->WriteComplete())
   { 
      write_end_ = false;
      next_size_ = destination_alu_->GetSize();
      next_bus_operation_ = &M68k::WriteCycle;
      next_waiting_instruction_ = &M68k::WriteEnd;
      next_data_ = destination_alu_->WriteNextWord(next_address_);
      current_function_ = &M68k::WaitForWriteSourceToDestination;
      return false;
   }
   Fetch();
   return true;
}

unsigned int M68k::WaitForWriteSourceToDestination()
{
   if (write_end_)
   {
      write_end_ = false;
      // use it
      //destination_alu_->WordIsWritten();

      return WriteSourceToDestination();
   }
   return false;

}
//////////////////////////////////
// opcode decoding
//////////////////////////////////
unsigned int M68k::Nothing ()
{
   return 0;
}

//////////////////////////////////
// MOVE
unsigned int M68k::DecodeMove()
{
   // Decode S, Xn, M, M, Xn
   // Length :
   switch (ird_ &0x3000)
   {
   case 0x1000:   // byte
      operand_size_ = BYTE;
      break;
   case 0x3000:   // word
      operand_size_ = WORD;
      break;
   case 0x2000:   // long
      operand_size_ = LONG;
      break;
   default:
      // Invalid opcode !
      return false;
   }
   
   // source  
   source_alu_ = source_factory_.InitAlu((ird_ >> 3) & 0x7, ird_ & 0x7, operand_size_);
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 6) & 0x7, (ird_ >> 9) & 0x7, operand_size_);

   return true;
}

unsigned int M68k::OpcodeMove()
{
   // set flags (if not movea)
   if (((ird_ >> 6) & 0x7) != 0x01)
   {
      sr_ &= 0xFFFFFFF0;
      switch (operand_size_)
      {
      case BYTE:
         if (source_alu_->GetU8() == 0) sr_ |= F_Z;
         if (source_alu_->GetU8() >= 0x80) sr_ |= F_N;
         break;
      case WORD:
         if (source_alu_->GetU16() == 0) sr_ |= F_Z;
         if (source_alu_->GetU16() >= 0x8000) sr_ |= F_N;
         break;
      case LONG:
         if (source_alu_->GetU32() == 0) sr_ |= F_Z;
         if (source_alu_->GetU32() >= 0x80000000) sr_ |= F_N;
         break;
      }
   }

   current_phase_ = Phase::STATE_EXECUTE;
   if (destination_alu_->WriteInput(source_alu_))
   {
      if (!destination_alu_->WriteComplete())
      {
         next_size_ = destination_alu_->GetSize();
         write_end_ = false;
         next_bus_operation_ = &M68k::WriteCycle;
         next_waiting_instruction_ = &M68k::WriteEnd;
         next_data_ = destination_alu_->WriteNextWord(next_address_);

         // If b : Set LDS/UDS

         current_function_ = &M68k::WaitForWriteSourceToDestination;
         return false;
      }
   }
   else
   {
      Fetch();
      return true;
   }
   return 0;
}

unsigned int M68k::DecodeMoveFromSr()
{
   operand_size_ = WORD;
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, ird_ & 0x7, operand_size_);

   return true;
}

unsigned int M68k::OpcodeMoveFromSr()
{
   destination_alu_ ->WriteInput ( sr_ & SR_MASK);
   return WriteSourceToDestination();
   return true;
}

unsigned int M68k::DecodeMoveToSr()
{
   if (sr_ & 0x2000)
   {
      operand_size_ = WORD;
      source_alu_ = source_factory_.InitAlu((ird_ >> 3) & 0x7, ird_ & 0x7, operand_size_);
   }
   else
   {
      return TRAP(8);
   }
   return true;
}

unsigned int M68k::OpcodeMoveToSr()
{
   sr_ = source_alu_->GetU16() & SR_MASK;
   Fetch();
   return true;
}

unsigned int M68k::DecodeMoveCcr()
{
   operand_size_ = WORD;
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, ird_ & 0x7, operand_size_);

   return true;
}

unsigned int M68k::DecodeMoveToCcr()
{
   operand_size_ = WORD;
   source_alu_ = source_factory_.InitAlu((ird_ >> 3) & 0x7, ird_ & 0x7, operand_size_);

   return true;
}

unsigned int M68k::OpcodeMoveFromCcr()
{
   destination_alu_->WriteInput(sr_ & 0x1F);
   return WriteSourceToDestination();
   return true;
}

unsigned int M68k::OpcodeMoveToCcr()
{
   sr_ &= ~(0x1F);
   sr_ |= source_alu_->GetU16() & 0x1F;
   Fetch();
   return true;

}

unsigned int M68k::DecodeMovem ()
{
   size_ = ((ird_ & 0x40) == 0x40) ? 2 : 1;

   // ea
   source_alu_ = source_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);

   mask_ = irc_;
   movem_base_ = AddressRegister(ird_ & 0x7);

   // Fetch 
   Fetch();
   return true;
}
unsigned int M68k::DecodeMovembis()
{
   // Strange : should we call this ? or not ?
   // We have to rethink a lot this movem....
   // 
   if (irc_ready_)
   {
      // 
      Fetch();
      return true;
   }
   return false;
}

unsigned int M68k::DecodeMovem2()
{
   // Predecrement : 
   bool predecrement = ((ird_ & 0x38) == 0x20);

   // direction
   unsigned int dr = (ird_ >> 10) & 0x1;

   // List of registers
   // Use source_alu_ todo
   register_list_.Init(mask_, predecrement, dr, source_alu_, size_, ird_ & 0x7, movem_base_);
   return true;
}

unsigned int M68k::OpcodeMovem()
{
   // Check : Source to read ?
   if (register_list_.Tranfert(source_alu_, destination_alu_))
   {
      return true;
   }

   // Go to end
   register_list_.Clear();
   // Empty list : the pre-decrement is not done
   if (mask_ == 0 && (ird_ & 0x38) == 0x20) AddressRegister(ird_ & 0x7) = movem_base_;
   destination_alu_ = source_alu_ = nullptr;
   // Fetch
   Fetch();
   index_list_ = 9;
   return true;
}

unsigned int M68k::OpcodeMovemWrite()
{
   if (!destination_alu_->WriteInput(source_alu_))
   {
      // already written : step next state
      //index_list_++;
      index_list_ = 3;
      return true;
   }
   return true;
}

unsigned int M68k::OpcodeMovem2()
{
   // Post increment ?
   // Source to destination ?
   //if (register_list_.Tranfert(source_alu_, destination_alu_))
   {
      // Pre-decrement ?
      // do it : Source read, then Destination write 
      index_list_ = 3;
      return true;
   }
   /*
   else
   {
      register_list_.Clear();
      // End
      Fetch();
      return true;
   }*/
}

//////////////////////////////////
// MOVEQ
unsigned int M68k::DecodeMoveq()
{
   d_[ (ird_ >> 9) & 0x7] = (unsigned int)(char)ird_ ;
   // Flags !
   sr_ &= 0xFFF0;
   if (d_[(ird_ >> 9) & 0x7] == 0) sr_ |= F_Z;
   if (d_[(ird_ >> 9) & 0x7] >= 0x80000000) sr_ |= F_N;

   return true;
}

unsigned int M68k::SimpleFetch()
{
   Fetch();
   return true;
}

unsigned int M68k::OpcodeMoveUsp()
{
   if ((sr_ & 0x2000) == 0)
      return TRAP(8);
   if (ird_ & 0x8)
      AddressRegister(ird_ & 0x7) = usp_;
   else
      usp_ = AddressRegister(ird_ & 0x7);
   Fetch();
   return true;
}

unsigned int M68k::DecodeMulu()
{
   // Decode , M, Xn
   size_ = 1;  //16 bits only
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);

   return true;
}

unsigned int M68k::CountBits(unsigned int value)
{
   unsigned int count = 0;
   for (; value != 0; value &= value - 1) count++;
   return count;
}

// Duration of a division, without the operand. It follows the bit by bit algorithm of the microcode.
unsigned int M68k::DivuClocks(unsigned int dividend, unsigned short divisor)
{
   if ((dividend >> 16) >= divisor) return 10;   // Overflow
   const unsigned int shifted_divisor = static_cast<unsigned int>(divisor) << 16;
   unsigned int clocks = 76;
   for (int i = 0; i < 15; i++)
   {
      const bool carry = (dividend & 0x80000000) != 0;
      dividend <<= 1;
      if (carry)
      {
         dividend -= shifted_divisor;
      }
      else if (dividend >= shifted_divisor)
      {
         dividend -= shifted_divisor;
         clocks += 2;
      }
      else
      {
         clocks += 4;
      }
   }
   return clocks;
}

unsigned int M68k::DivsClocks(int dividend, short divisor)
{
   const unsigned int abs_dividend = (dividend < 0) ? 0u - static_cast<unsigned int>(dividend) : static_cast<unsigned int>(dividend);
   const unsigned int abs_divisor = (divisor < 0) ? static_cast<unsigned int>(-static_cast<int>(divisor)) : static_cast<unsigned int>(divisor);
   unsigned int clocks = (dividend < 0) ? 14 : 12;
   if ((abs_dividend >> 16) >= abs_divisor) return clocks + 4;   // Overflow
   clocks += 110;
   if (divisor >= 0) clocks = (dividend >= 0) ? clocks - 2 : clocks + 2;
   unsigned int quotient = abs_dividend / abs_divisor;
   for (int i = 0; i < 15; i++, quotient <<= 1)
   {
      if ((quotient & 0x8000) == 0) clocks += 2;
   }
   return clocks;
}

unsigned int M68k::OpcodeMuls()
{
   // Do it and adjust the flags
   short s1 = destination_alu_->GetU16();
   short s2 = d_[(ird_ >> 9) & 0x7];

   int result = (int)s1 * (int)s2;
   d_[(ird_ >> 9) & 0x7] = (unsigned int)result;

   sr_ &= 0xFFF0;
   if (result < 0) sr_ |= F_N;
   if (result == 0) sr_ |= F_Z;

   // Overflow  : never with 16x16=32

   // 38 clocks, plus 2 for each 01 or 10 in the multiplier followed by a 0
   idle_clocks_ += 34 + 2 * CountBits(((static_cast<unsigned int>(destination_alu_->GetU16()) << 1) ^ destination_alu_->GetU16()) & 0xFFFF);

   // Fetch x1
   Fetch();
   return true;
}


unsigned int M68k::OpcodeMulu()
{
   // Do it and adjust the flags
   unsigned short s1 = destination_alu_->GetU16();
   unsigned short s2 = d_[(ird_ >> 9) & 0x7];

   unsigned int result = static_cast<unsigned int>(s1) * s2;
   d_[(ird_ >> 9) & 0x7] = result;

   sr_ &= 0xFFF0;
   if (((int)result) < 0) sr_ |= F_N;
   if (result == 0) sr_ |= F_Z;

   // 38 clocks, plus 2 for each bit set in the multiplier
   idle_clocks_ += 34 + 2 * CountBits(s1);

   // Fetch x1
   Fetch();
   return true;
}

unsigned int M68k::DecodeNot()
{
   size_ = (ird_ >> 6) & 0x3;
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, ird_ & 0x7, size_);

   return true;

}

unsigned int M68k::OpcodeNeg()
{
   return WriteResult(SubWithFlags(ReadOperand(destination_alu_, size_), 0, 0, size_, false));
}

unsigned int M68k::OpcodeNegX()
{
   return WriteResult(SubWithFlags(ReadOperand(destination_alu_, size_), 0, (sr_ & F_X) ? 1 : 0, size_, true));
}


unsigned int M68k::OpcodeNot()
{
   const unsigned int result = ~ReadOperand(destination_alu_, size_) & MaskZero[size_];
   SetFlagsLogic(result, size_);
   return WriteResult(result);
}



unsigned int M68k::DecodeOr()
{
   size_ = (ird_ >> 6) & 0x3;
   if ((ird_ >> 8) & 1)
   {
      // ea - DN -> ea => sub dn, ea
      source_alu_ = source_factory_.InitAlu(0, (ird_ >> 9) & 7, size_);
      destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);
   }
   else
   {
      destination_alu_ = destination_factory_.InitAlu(0, (ird_ >> 9) & 7, size_);
      source_alu_ = source_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);
   }
   return true;
}

unsigned int M68k::OpcodeOr()
{
   const unsigned int sm = ReadOperand(source_alu_, size_);
   const unsigned int dm = ReadOperand(destination_alu_, size_);
   const unsigned int result = sm | dm;
   SetFlagsLogic(result, size_);
   return WriteResult(result);
}


unsigned int M68k::DecodeOriSr()
{
   if (sr_ & 0x2000)
   {
      sr_ |= irc_ & SR_MASK;
   }
   else
   {
      return TRAP(8);
   }
   Fetch();
   return true;
}

unsigned int M68k::DecodeOriToCcr()
{
   sr_ |= (irc_ & 0x1F);

   Fetch();
   return true;
}

unsigned int M68k::DecodePea()
{
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, 2);
   Fetch();
   return true;
}

unsigned int M68k::OpcodePea()
{
   // The address is computed before the stack pointer moves : PEA (A7)
   unsigned int pc_write = destination_alu_->GetEffectiveAddress();
   AddressRegister(7) -= 4;

   // Write pc to the stack
   source_alu_ = source_factory_.InitAlu(7, 4, 2); // Immediate
   source_alu_->AddWord(pc_write >> 16);
   source_alu_->AddWord(pc_write & 0xFFFF);
   destination_alu_ = destination_factory_.InitAlu(2, 7, 2);

   if (destination_alu_->WriteInput(source_alu_))
   {
      if (!destination_alu_->WriteComplete())
      {
         next_size_ = 1;
         write_end_ = false;
         next_bus_operation_ = &M68k::WriteCycle;
         next_waiting_instruction_ = &M68k::WriteEnd;
         next_data_ = destination_alu_->WriteNextWord(next_address_);
         current_function_ = &M68k::WaitForWriteSourceToDestination;
         return false;
      }
   }
   return true;
}

unsigned int M68k::DecodeReset()
{
   // if not superviseur, 
   if (sr_ & 0x2000)
   {
      // Set Reset output
      bus_->SetRST(Bus::ACTIVE);
      // Wait for 124 state (512 for 68020+)
      time_counter_ = 0;
      return true;

   }
   else
   {
      return TRAP(8);
   }
}

unsigned int M68k::OpcodeReset()
{
   // Clear the reset pin
   bus_->SetRST(Bus::INACTIVE);
   // Next instruction
   Fetch();
   return true;
}

unsigned int M68k::DecodeRte()
{
   // if not superviseur, 
   if (sr_ & 0x2000)
   {
      source_alu_ = source_factory_.InitAlu(2, 7, 1); // sr
      source_alu_->Init();
      return true;

   }
   else
   {
      return TRAP(8);
   }
}

unsigned int M68k::OpcodeRte()
{
   // update SR
   ssp_ += 2;

   data_w_ = source_alu_->GetU16();
   source_alu_ = source_factory_.InitAlu(2, 7, 2); // pc
   return true;
}

unsigned int M68k::OpcodeRte2()
{
   // Read something
   pc_ = source_alu_->GetU32();
   ssp_ += 4;

   sr_ = data_w_ & SR_MASK;
   Fetch();
   current_function_ = &M68k::CpuFetchInit;
   return false;
}

unsigned int M68k::DecodeRtr()
{
   source_alu_ = source_factory_.InitAlu(2, 7, 1); // ccr
   source_alu_->Init();
   return true;
}

unsigned int M68k::OpcodeRtr()
{
   AddressRegister(7) += 2;
   data_w_ = source_alu_->GetU16();
   source_alu_ = source_factory_.InitAlu(2, 7, 2); // pc
   return true;
}

unsigned int M68k::OpcodeRtr2()
{
   pc_ = source_alu_->GetU32();
   AddressRegister(7) += 4;
   // The supervisor part of SR is not affected
   sr_ = (sr_ & 0xFF00) | (data_w_ & 0x1F);
   Fetch();
   current_function_ = &M68k::CpuFetchInit;
   return false;
}

unsigned int M68k::DecodeRts()
{
   // 
   source_alu_ = source_factory_.InitAlu(2, 7, 2); // sp
   source_alu_->Init();
   return true;
}

unsigned int M68k::OpcodeRts()
{
   // breakpoint
   if (d_[0] == 0x19978)
   {
      int dbg = 1;
   }
   // 
   // Read something
   pc_ = source_alu_->GetU32();
   if (sr_ & 0x2000)
      ssp_ += 4;
   else
      usp_ += 4; 
   Fetch();
   current_function_ = &M68k::CpuFetchInit;
   return false;
}

unsigned int M68k::DecodeLea()
{
   an_ = (ird_ >> 9) & 0x7;
   source_alu_ = source_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, 2);
   return true;   
}

unsigned int M68k::OpcodeLea()
{
   // Read something
   ir_ = irc_;
   if (an_ == 7) // SP !
   {
      if (sr_ & 0x2000)
      {
         ssp_ = source_alu_->GetEffectiveAddress();
      }
      else
      {
         usp_ = source_alu_->GetEffectiveAddress();
      }
      
   }
   else
   {
      a_[an_] = source_alu_->GetEffectiveAddress();
   }
   Fetch();
   return true;
}

unsigned int M68k::DecodeLink()
{
   // Decode displacement
   displacement_ = irc_;
   AddressRegister(7) -= 4;
   // LINK A7 stacks the decremented pointer
   unsigned int An = AddressRegister(ird_ & 0x7);

   // Write register to the stack
   source_alu_ = source_factory_.InitAlu(7, 4, 2); // Immediate

   source_alu_->AddWord(An >> 16);
   source_alu_->AddWord(An & 0xFFFF);
   destination_alu_ = destination_factory_.InitAlu(2, 7, 2);

   Fetch();
   return true;
}

unsigned int M68k::DecodeLink2()
{
   if (destination_alu_->WriteInput(source_alu_))
   {
      if (!destination_alu_->WriteComplete())
      {
         next_size_ = 1;
         write_end_ = false;
         next_bus_operation_ = &M68k::WriteCycle;
         next_waiting_instruction_ = &M68k::WriteEnd;
         next_data_ = destination_alu_->WriteNextWord(next_address_);
         current_function_ = &M68k::WaitForWriteSourceToDestination;
         return false;
      }
   }
   return true;
}

unsigned int M68k::OpcodeLink()
{
   AddressRegister(ird_ & 0x7) = AddressRegister(7);
   AddressRegister(7) += displacement_;
   
   // Fetch new value
   Fetch();
   return true;
}

unsigned int M68k::DecodeLsd()
{
   bool right = ((ird_ >> 8) & 0x1) == 0;
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, 1);// Word only
   return true;
}

unsigned int M68k::OpcodeLsd()
{
   return ShiftMemory();
}

unsigned int M68k::DecodeLsd2()
{
   return ShiftRegister();
}

unsigned int M68k::DecodeRod()
{
   bool right = ((ird_ >> 8) & 0x1) == 0;
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, 1);// Word only
   return true;
}

unsigned int M68k::OpcodeRod()
{
   return ShiftMemory();
}

unsigned int M68k::OpcodeRodXd()
{
   return ShiftMemory();
}

unsigned int M68k::DecodeRod2()
{
   return ShiftRegister();
}

unsigned int M68k::DecodeRoxd2()
{
   return ShiftRegister();
}

unsigned int M68k::DecodeScc()
{
   conditon_ = (Condition)((ird_ & 0xF00) >> 8);
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, 0);
   Fetch();
   return true;
}

unsigned int M68k::OpcodeScc()
{
   EvalCondition();

   if (condition_true_)
   {
      if (destination_alu_->IsDataRegister()) idle_clocks_ += 2;
      destination_alu_->WriteInput(0xFF);
   }
   else
   {
      destination_alu_->WriteInput((unsigned int)0x00);
   }
   return WriteSourceToDestination();

}


unsigned int M68k::DecodeStop()
{
   // if not superviseur, 
   if (sr_ & 0x2000)
   {
      //source_alu_ = source_factory_.InitAlu(2, 7, 1); // sr
      source_alu_ = source_factory_.InitAlu(7, 4, 1); // sr
      return true;
   }
   else
   {
      return TRAP(8);
   }
}

unsigned int M68k::OpcodeStop()
{
   // Read something
   sr_ = source_alu_->GetU16() & SR_MASK;
   return true;
}

unsigned int M68k::OpcodeStop2()
{
   // Interrupt occurs ?
   if (int_ > 0 && int_ > ((sr_ >> 8) & 0x7)) // todo : Test int against current priority of the cpu
   {
      Fetch();
      current_function_ = &M68k::CpuFetchInit;
   }
   return false;

}

unsigned int M68k::DecodeSub()
{
   size_ = (ird_>> 6) & 0x3;
   if ((ird_ >> 8) & 1)
   {
      // ea - DN -> ea => sub dn, ea
      source_alu_ = source_factory_.InitAlu(0, (ird_>> 9) & 7, size_);
      destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);
   }
   else
   {
      destination_alu_ = destination_factory_.InitAlu(0, (ird_ >> 9) & 7, size_);
      source_alu_ = source_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);
   }
   return true;
}

unsigned int M68k::DecodeSubA()
{
   size_ = (ird_ & 0x100)?2:1;
   source_alu_ = source_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);
   destination_alu_ = destination_factory_.InitAlu(1, (ird_ >> 9) & 0x7, size_);
   return true;
}

unsigned int M68k::DecodeSubI()
{
   size_ = ((ird_ >> 6) & 3) ;
   source_alu_ = source_factory_.InitAlu(7, 4, size_);
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);

   return true;
}

unsigned int M68k::DecodeSubX()
{
   size_ = (ird_ >> 6) & 0x3;
   if ((ird_ & 0x8) == 0)
   {
      // Dn
      source_alu_ = source_factory_.InitAlu(0, (ird_) & 0x7, size_);
      destination_alu_ = destination_factory_.InitAlu(0, (ird_ >> 9) & 0x7, size_);
   }
   else
   {
      // -(An)
      source_alu_ = source_factory_.InitAlu(4, (ird_) & 0x7, size_);
      destination_alu_ = destination_factory_.InitAlu(4, (ird_ >> 9) & 0x7, size_);
   }
   return true;
}

unsigned int M68k::DecodeSwap()
{
   unsigned short tmp = d_[ird_ & 0x7] & 0xFFFF;
   d_[ird_ & 0x7] >>= 16;
   d_[ird_ & 0x7] |= (tmp << 16);
   sr_ &= ~(0xF);
   if (d_[ird_ & 0x7] == 0) sr_ |= F_Z;
   if (d_[ird_ & 0x7] &0x80000000) sr_ |= F_N;
   Fetch();
   return true;
}


unsigned int M68k::OpcodeSubA()
{
   // A word source is sign extended, flags are not affected
   const unsigned int sm = (size_ == 1) ? static_cast<unsigned int>(static_cast<short>(source_alu_->GetU16())) : source_alu_->GetU32();
   return WriteResult(destination_alu_->GetU32() - sm);
}

unsigned int M68k::OpcodeSub()
{
   return OpcodeSubI();
}

unsigned int M68k::OpcodeSubI()
{
   const unsigned int sm = ReadOperand(source_alu_, size_);
   const unsigned int dm = ReadOperand(destination_alu_, size_);
   return WriteResult(SubWithFlags(sm, dm, 0, size_, false));
}

unsigned int M68k::OpcodeSubX()
{
   const unsigned int sm = ReadOperand(source_alu_, size_);
   const unsigned int dm = ReadOperand(destination_alu_, size_);
   return WriteResult(SubWithFlags(sm, dm, (sr_ & F_X) ? 1 : 0, size_, true));
}

unsigned int M68k::DecodeSubq()
{
   // Decode , M, Xn
   size_ = (ird_ >> 6) & 0x3;
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);

   // Decode data
   data_ = (ird_ >> 9) & 0x7;
   if (data_ == 0) data_ = 8;
   // decode size
   time_counter_ = 0;

   return true;
}

unsigned int M68k::OpcodeSubq()
{
   // Address register : all 32 bits are used whatever the size, flags are not affected
   if (destination_alu_->IsAddressRegister())
      return WriteResult(destination_alu_->GetU32() - data_);
   return WriteResult(SubWithFlags(data_, ReadOperand(destination_alu_, size_), 0, size_, false));
}

unsigned int M68k::DecodeTrap()
{
   pc_ += 2;   // The next instruction is stacked
   return TRAP(32 + (ird_&0xF));
}

unsigned int M68k::DecodeTrapV()
{
   if (sr_ & F_V)
   {
      pc_ += 2;   // The next instruction is stacked
      return TRAP(7);
   }
   Fetch();
   return true;
}

unsigned int M68k::DecodeAbcd()
{
   // Depending of sense :
   if (ird_ & 0x8)   // R/M
   {
      // Address register
      destination_alu_ = destination_factory_.InitAlu(4, (ird_ >> 9) & 0x7, 0);
      source_alu_ = source_factory_.InitAlu(4, ird_ & 0x7, 0); // -(Ay)
   }
   else
   {
      // Data register
      destination_alu_ = destination_factory_.InitAlu(0, (ird_ >> 9) & 0x7, 0);
      source_alu_ = source_factory_.InitAlu(0, ird_ & 0x7, 0); // Dx
   }
   return true;
}

unsigned int M68k::OpcodeAbcd()
{
   // Decimal addition, as done by the 68000 (including N, V and operands which are not BCD)
   const unsigned int sm = source_alu_->GetU8();
   const unsigned int dm = destination_alu_->GetU8();
   const unsigned int binary = sm + dm + ((sr_ & F_X) ? 1 : 0);
   const unsigned int carry = ((sm & dm) | (~binary & sm) | (~binary & dm)) & 0x88;
   const unsigned int decimal_carry = (((binary + 0x66) ^ binary) & 0x110) >> 1;
   const unsigned int result = binary + (carry | decimal_carry) - ((carry | decimal_carry) >> 2);
   sr_ &= ~(F_X | F_N | F_V | F_C);
   if ((carry | (binary & ~result)) & 0x80) sr_ |= F_C | F_X;
   if (~binary & result & 0x80) sr_ |= F_V;
   if (result & 0x80) sr_ |= F_N;
   if (result & 0xFF) sr_ &= ~F_Z;
   return WriteResult(result & 0xFF);
}

unsigned int M68k::OpcodeSbcd()
{
   return WriteResult(SubDecimal(source_alu_->GetU8(), destination_alu_->GetU8()));
}

unsigned int M68k::OpcodeNbcd()
{
   return WriteResult(SubDecimal(destination_alu_->GetU8(), 0));
}

unsigned int M68k::DecodeTas()
{
   size_ = 0;
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, ird_ & 0x7, size_);
   return true;
}

unsigned int M68k::OpcodeTas()
{
   const unsigned int value = destination_alu_->GetU8();
   SetFlagsLogic(value, 0);
   return WriteResult(value | 0x80);
}

// MOVEP : a word or a long is transferred with every other byte
unsigned int M68k::DecodeMovep()
{
   movep_address_ = AddressRegister(ird_ & 0x7) + static_cast<short>(irc_);
   movep_count_ = (ird_ & 0x40) ? 4 : 2;
   movep_started_ = false;
   data_l_ = d_[(ird_ >> 9) & 0x7];
   Fetch();
   return true;
}

unsigned int M68k::OpcodeMovep()
{
   const bool to_memory = (ird_ & 0x80) != 0;
   if (movep_started_)
   {
      if (!write_end_) return false;
      movep_address_ += 2;
      movep_count_--;
   }
   if (movep_count_ == 0)
   {
      if (!to_memory)
      {
         unsigned int& reg = d_[(ird_ >> 9) & 0x7];
         reg = (ird_ & 0x40) ? data_l_ : ((reg & 0xFFFF0000) | (data_l_ & 0xFFFF));
      }
      Fetch();
      return true;
   }
   movep_started_ = true;
   write_end_ = false;
   next_size_ = 0;
   next_address_ = movep_address_;
   if (to_memory)
   {
      next_data_ = (data_l_ >> ((movep_count_ - 1) * 8)) & 0xFF;
      next_bus_operation_ = &M68k::WriteCycle;
      next_waiting_instruction_ = &M68k::WriteEnd;
   }
   else
   {
      next_bus_operation_ = &M68k::ReadCycle;
      next_waiting_instruction_ = &M68k::ReadMovepEnd;
   }
   return false;
}

bool M68k::ReadMovepEnd()
{
   data_l_ = (data_l_ << 8) | (current_data_ & 0xFF);
   write_end_ = true;
   return true;
}

unsigned int M68k::DecodeAddq()
{
   // Decode , M, Xn
   size_ = (ird_ >> 6) & 0x3;
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);

   // Decode data
   data_ = (ird_ >> 9) & 0x7;
   if (data_ == 0) data_ = 8;

   source_alu_ = source_factory_.InitAlu(7, 4, 0);
   source_alu_->AddWord(data_);
   // decode size
   time_counter_ = 0;

   return true;
}

unsigned int M68k::DecodeAdd ()
{
   // Depending of sense :
   size_ = (ird_ >> 6) & 0x3;
   if (ird_ & 0x100)
   {
      // ea + Dn => ea
      destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);
      source_alu_ = source_factory_.InitAlu(0, (ird_>>9)&0x7, size_);
   }
   else
   {
      // Dn + ea => Dn
      source_alu_ = source_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);
      destination_alu_ = destination_factory_.InitAlu(0, (ird_ >> 9) & 0x7, size_);
   }
   return true; 
}

unsigned int M68k::DecodeAddA()
{
   // Depending of sense :
   size_ = ((ird_ >> 8) & 0x1) + 1;

   // An + ea => An
   source_alu_ = source_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);
   destination_alu_ = destination_factory_.InitAlu(1, (ird_ >> 9) & 0x7, size_);
   return true;
}


unsigned int M68k::OpcodeAddA()
{
   // A word source is sign extended, flags are not affected
   const unsigned int sm = (size_ == 1) ? static_cast<unsigned int>(static_cast<short>(source_alu_->GetU16())) : source_alu_->GetU32();
   return WriteResult(destination_alu_->GetU32() + sm);
}

unsigned int M68k::OpcodeAdd()
{
   // The immediate data of ADDQ is always a byte
   const unsigned int sm = ReadOperand(source_alu_, source_alu_->GetSize());
   return WriteResult(AddWithFlags(sm, ReadOperand(destination_alu_, size_), 0, size_, false));
}

unsigned int M68k::OpcodeAddq()
{
   // Address register : all 32 bits are used whatever the size, flags are not affected
   if (destination_alu_->IsAddressRegister())
      return WriteResult(destination_alu_->GetU32() + source_alu_->GetU8());
   return OpcodeAdd();
}

unsigned int M68k::DecodeAddX()
{
   // Depending of sense :
   size_ = ((ird_ >> 6) & 0x3);

   // -(an) / D
   if (ird_ & 8)
   {
      // Memory
      source_alu_ = source_factory_.InitAlu(4, (ird_) & 0x7, size_);
      destination_alu_ = destination_factory_.InitAlu(4, (ird_ >> 9) & 0x7, size_);
   }
   else
   {
      // Register
      source_alu_ = source_factory_.InitAlu(0, (ird_) & 0x7, size_);
      destination_alu_ = destination_factory_.InitAlu(0, (ird_ >> 9) & 0x7, size_);
   }

   return true;
}

unsigned int M68k::OpcodeAddX()
{
   const unsigned int sm = ReadOperand(source_alu_, size_);
   const unsigned int dm = ReadOperand(destination_alu_, size_);
   return WriteResult(AddWithFlags(sm, dm, (sr_ & F_X) ? 1 : 0, size_, true));
}

unsigned int M68k::OpcodeAnd()
{
   const unsigned int sm = ReadOperand(source_alu_, size_);
   const unsigned int dm = ReadOperand(destination_alu_, size_);
   const unsigned int result = sm & dm;
   SetFlagsLogic(result, size_);
   return WriteResult(result);
}

unsigned int M68k::DecodeAndiToCcr()
{
   sr_ &= 0xFF00|(irc_ & 0xFF);

   Fetch();
   return true;
}


unsigned int M68k::DecodeAndToSr()
{
   if (sr_ & 0x2000)
   {
      sr_ &= irc_;
   }
   else
   {
      return TRAP(8);
   }
   Fetch();
   return true;
}

unsigned int M68k::DecodeAsd()
{
   bool right = ((ird_ >> 8) & 0x1) == 0;
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, 1);// Word only
   return true;
}

unsigned int M68k::OpcodeAsd()
{
   return ShiftMemory();
}


unsigned int M68k::DecodeAsd2()
{
   return ShiftRegister();
}


unsigned int M68k::DecodeBcc()
{
   // Decode condition
   conditon_ = (Condition)((ird_ & 0xF00) >> 8);

   // Decode displacement1
   displacement_ = (char)(ird_ & 0xFF);
   time_counter_ = 0;

   EvalCondition();
   return true;
}


unsigned int M68k::OpcodeBcc()
{
   time_counter_++;

   if (time_counter_ == 1 && condition_true_)
   {
      idle_clocks_ += 2;
      // Evaluate the condition
      if (displacement_ == 0)
      {
         // ir_ should value something
         displacement_ = (short)irc_;
         current_phase_ = Phase::STATE_DECODE;
      }
      else
      {
         size_ = 0;
         current_phase_ = Phase::STATE_EXECUTE;
      }
      // PC is updated 
      pc_ = pc_ -2 + displacement_;
      // Fetch new value
      
      Fetch();
      current_function_ = &M68k::CpuFetchInit;
   }
   else if (time_counter_ == 4 && !condition_true_)
   {
      Fetch();
      if (displacement_ == 0)
      {
         current_function_ = &M68k::CpuFetchInit;
         return false;
      }

      return true;
   }
   return false;
}


unsigned int M68k::DecodeBsr()
{
   // Decode displacement
   displacement_ = (char)(ird_ & 0xFF);
   unsigned int pc_write = pc_;
   if (displacement_ == 0)
   {
      displacement_ = irc_;
   }
   else
   {
      pc_write -= 2; // write the next opcode (no extension)
   }
 
   // sp -= 4;
   if (sr_ & 0x2000)
      ssp_ -= 4;
   else
      usp_ -= 4;


   // Write pc to the stack
   source_alu_ = source_factory_.InitAlu(7, 4, 2); // Immediate
   source_alu_->AddWord(pc_write >> 16);
   source_alu_->AddWord(pc_write & 0xFFFF);
   destination_alu_ = destination_factory_.InitAlu(2, 7, 2);

   if (destination_alu_->WriteInput(source_alu_))
   {
      if (!destination_alu_->WriteComplete())
      {
         next_size_ = 1;
         write_end_ = false;
         next_bus_operation_ = &M68k::WriteCycle;
         next_waiting_instruction_ = &M68k::WriteEnd;
         next_data_ = destination_alu_->WriteNextWord(next_address_);
         current_function_ = &M68k::WaitForWriteSourceToDestination;
         return false;
      }
   }
   return true;
}

unsigned int M68k::OpcodeBsr()
{
   // PC is updated 
   pc_ = pc_ - 2 + displacement_;

   // Fetch new value
   Fetch();
   current_function_ = &M68k::CpuFetchInit;
   return false;
}

unsigned int M68k::DecodeDBcc()
{
   // Decode condition
   conditon_ = (Condition)((ird_ & 0xF00) >> 8);

   // Decode register
   dn_ = ird_ & 0x7;

   // Decode displacement1
   displacement_ = (char)(ird_ & 0xFF);
   time_counter_ = 0;

   EvalCondition();


   // If cc, loop is terminated
   if (condition_true_ || conditon_ == Condition::COND_TRUE)
   {
      // The loop ends : the next instruction is fetched (second part of the list)
      idle_clocks_ += 2;
      index_list_ = 3;

   }
   else
   {
      unsigned short value = d_[dn_] & 0xFFFF;
      value--;
      d_[dn_] &= 0xFFFF0000;
      d_[dn_] |= value;
      if (value == 0xFFFF)
      {
         // The counter has expired : the branch target was fetched for nothing
         idle_clocks_ += 4;
         index_list_ = 3;
      }
      else
      {
         // displacement is in IRC
         short displacement = (short)irc_;
         pc_ += displacement - 2;
         Fetch();
      }
   }
   return true;
}

unsigned int M68k::OpcodeDBcc()
{
   // Loop taken : Fetch
   Fetch();
   return true;
}

unsigned int M68k::DecodeDivu()
{
   // Decode , M, Xn
   size_ = 1;  //16 bits destination
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);

   return true;
}

unsigned int M68k::DecodeDivs()
{
   // Decode , M, Xn
   size_ = 1;  //32 bits destination
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);

   return true;
}

unsigned int M68k::OpcodeDivu()
{
   // 32-bit unsigned dividend / 16-bit unsigned divisor
   const unsigned int dividend = d_[(ird_ >> 9) & 0x7];
   const unsigned int divisor = destination_alu_->GetU16();

   if (divisor == 0)
   {
      sr_ &= ~F_C;
      pc_ += 2;   // The next instruction is stacked
      return TRAP(5);
   }
   const unsigned int quotient = dividend / divisor;
   const unsigned int rest = dividend % divisor;

   sr_ &= ~(F_N | F_Z | F_V | F_C);
   if (quotient > 0xFFFF)
   {
      // Overflow : destination unchanged. N/Z undefined in the PRM : real 68000 gives N=1, Z=0
      sr_ |= F_V | F_N;
   }
   else
   {
      d_[(ird_ >> 9) & 0x7] = (rest << 16) | quotient;
      if (quotient & 0x8000) sr_ |= F_N;
      if (quotient == 0) sr_ |= F_Z;
   }

   idle_clocks_ += DivuClocks(dividend, static_cast<unsigned short>(divisor)) - 4;

   // Fetch x1
   Fetch();
   return true;
}

unsigned int M68k::OpcodeDivs()
{
   // 32-bit signed dividend / 16-bit signed divisor
   const int64_t divisor = static_cast<short>(destination_alu_->GetU16());
   const int64_t dividend = static_cast<int32_t>(d_[(ird_ >> 9) & 0x7]);

   if (divisor == 0)
   {
      sr_ &= ~F_C;
      pc_ += 2;   // The next instruction is stacked
      return TRAP(5);
   }
   // 64-bit arithmetic : no undefined behaviour for -2^31 / -1
   const int64_t quotient = dividend / divisor;    // truncated toward zero
   const int64_t rest = dividend % divisor;        // same sign as the dividend

   sr_ &= ~(F_N | F_Z | F_V | F_C);
   if (quotient < -32768 || quotient > 32767)
   {
      // Overflow : destination unchanged. N/Z undefined in the PRM : real 68000 gives N=1, Z=0
      sr_ |= F_V | F_N;
   }
   else
   {
      d_[(ird_ >> 9) & 0x7] = ((static_cast<unsigned int>(rest) & 0xFFFF) << 16) | (static_cast<unsigned int>(quotient) & 0xFFFF);
      if (quotient < 0) sr_ |= F_N;
      if (quotient == 0) sr_ |= F_Z;
   }
   idle_clocks_ += DivsClocks(static_cast<int32_t>(dividend), static_cast<short>(divisor)) - 4;
   Fetch();
   return true;
}


unsigned int M68k::OpcodeEor()
{
   const unsigned int sm = ReadOperand(source_alu_, size_);
   const unsigned int dm = ReadOperand(destination_alu_, size_);
   const unsigned int result = sm ^ dm;
   SetFlagsLogic(result, size_);
   return WriteResult(result);
}

unsigned int M68k::DecodeChk()
{
   source_alu_ = source_factory_.InitAlu((ird_ >> 3) & 0x7, ird_ & 0x7, 1);
   destination_alu_ = destination_factory_.InitAlu(0, (ird_ >> 9) & 0x7, 1);
   return true;
}

unsigned int M68k::OpcodeChk()
{
   const short value = static_cast<short>(d_[(ird_ >> 9) & 0x7]);
   const short bound = static_cast<short>(source_alu_->GetU16());
   sr_ &= ~(F_Z | F_V | F_C);
   if (value == 0) sr_ |= F_Z;
   if (value < 0 || value > bound)
   {
      if (value < 0) sr_ |= F_N; else sr_ &= ~F_N;
      pc_ += 2;   // The next instruction is stacked
      return TRAP(6);
   }
   Fetch();
   return true;
}

unsigned int M68k::DecodeClr()
{
   unsigned int size = (ird_ >> 6) & 0x3;
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, ird_ & 0x7, size);
   return true;
}

unsigned int M68k::OpcodeClr()
{ 
   destination_alu_->WriteInput(static_cast<unsigned int>(0));

   sr_ &= 0xFFF0;
   sr_ |= 4;
   return WriteSourceToDestination();
}

unsigned int M68k::DecodeCmpAL()
{
   // Decode , M, Xn
   size_ = ((ird_ >> 8) & 0x1);
   source_alu_ = source_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_+1);

   // Decode data
   an_ = (ird_ >> 9) & 0x7;

   time_counter_ = 0;

   // Any further read necessary ?
   return true;
   //return (SourceFetch());
}

unsigned int M68k::OpcodeCmpAL()
{
   // The source is sign extended, the comparison is always done on 32 bits
   const unsigned int sm = (size_ == 0) ? static_cast<unsigned int>(static_cast<short>(source_alu_->GetU16())) : source_alu_->GetU32();
   // CMPA (An)+,An compares with the incremented register
   source_alu_->Complete();
   Compare(sm, AddressRegister(an_), 2);
   Fetch();
   return true;
}

unsigned int M68k::DecodeCmpD()
{
   // Decode , M, Xn
   size_ = (ird_ >> 6) & 0x3;
   source_alu_ = source_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);

   // Decode data
   dn_ = (ird_ >> 9) & 0x7;

   time_counter_ = 0;

   return true;
}

unsigned int M68k::OpcodeCmpD()
{
   Compare(ReadOperand(source_alu_, size_), d_[dn_] & MaskZero[size_], size_);
   Fetch();
   return true;
}

unsigned int M68k::DecodeCmpI()
{
   // Decode , M, Xn
   // decode size
   size_ = (ird_ >> 6) & 0x3;
   // Immediate
   source_alu_ = destination_factory_.InitAlu(0x7, 0x4, size_);
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);
   time_counter_ = 0;
   // Decode data
   Fetch();
   return true;
}

unsigned int M68k::OpcodeCmpI()
{
   const unsigned int sm = ReadOperand(source_alu_, size_);
   const unsigned int dm = ReadOperand(destination_alu_, size_);
   Compare(sm, dm, size_);
   Fetch();
   return true;
}

unsigned int M68k::DecodeCmpm()
{
   // CMPM (Ay)+,(Ax)+
   size_ = ((ird_ >> 6) & 0x3);
   source_alu_ = source_factory_.InitAlu(3, ird_ & 0x7, size_);
   destination_alu_ = destination_factory_.InitAlu(3, (ird_ >> 9) & 0x7, size_);
   time_counter_ = 0;
   return true;
}

unsigned int M68k::OpcodeCmpm()
{
   const unsigned int sm = ReadOperand(source_alu_, size_);
   const unsigned int dm = ReadOperand(destination_alu_, size_);
   Compare(sm, dm, size_);
   Fetch();
   return true;
}

unsigned int M68k::DecodeBclr()
{
   // Decode , M, Xn
   // decode size


   size_ = (((ird_ >> 3)&0x7)==0)?2:0; // byte, except for data register

   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);
   time_counter_ = 0;

   if (ird_ & 0x100)
   {
      // register number
      data_ = d_[(ird_ >> 9) & 0x7];
      // shunt the opcode read
      index_list_++;
   }
   else
   {
      data_ = irc_ & 0xFF;
   }
   Fetch();
   return true;
}

unsigned int M68k::OpcodeBclr()
{
   // Do it and adjust the flags
   unsigned int value = destination_alu_->GetU32();
   unsigned int bit_to_test = destination_alu_->IsDataRegister() ? (1 << (data_ & 0x1F)) : (1 << (data_ & 7));
   if (bit_to_test > 0xFFFF) idle_clocks_ += 2;   // High word of a register
   if (value & bit_to_test)
   {
      sr_ = sr_ & ~F_Z;
   }
   else
   {
      sr_ |= F_Z;
   }
   value &= ~bit_to_test;
   destination_alu_->WriteInput(value);
   Fetch();
   return true;
}

unsigned int M68k::DecodeBchg_D()
{
   // Decode , M, Xn
   // decode size

   // Long if destination is a data register, otherwise byte
   if (((ird_ >> 3) & 0x7) == 0)
   {
      size_ = 2;
   }
   else
   {
      size_ = 0;
   }

   source_alu_ = source_factory_.InitAlu(0, (ird_ >> 9) & 0x7, 2);
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);
   time_counter_ = 0;
   Fetch();
   return true;
}

unsigned int M68k::OpcodeBchg()
{
   // Do it and adjust the flags
   unsigned int value = destination_alu_->GetU32();
   unsigned int bit_to_test = destination_alu_->IsDataRegister() ? (1 << (data_ & 0x1F)) : (1 << (data_ & 7));
   if (bit_to_test > 0xFFFF) idle_clocks_ += 2;   // High word of a register
   if (value & bit_to_test)
   {
      sr_ = sr_ & ~F_Z;
      value &= ~bit_to_test;
   }
   else
   {
      sr_ |= F_Z;
      value |= bit_to_test;
   }
   
   destination_alu_->WriteInput(value);
   Fetch();
   return true;
}

unsigned int M68k::OpcodeBchg_D()
{
   // Do it and adjust the flags
   unsigned int value = destination_alu_->GetU32();
   unsigned int bit_to_test = destination_alu_->IsDataRegister() ? (1 << (source_alu_->GetU8() & 0x1F)) : (1 << (source_alu_->GetU8() & 7));
   if (bit_to_test > 0xFFFF) idle_clocks_ += 2;   // High word of a register

   if (value & bit_to_test)
   {
      sr_ = sr_ & ~F_Z;
      value &= ~bit_to_test;
   }
   else
   {
      sr_ |= F_Z;
      value |= bit_to_test;
   }

   destination_alu_->WriteInput(value);
   Fetch();
   return true;
}

unsigned int M68k::OpcodeBclr2()
{
  
   if (!destination_alu_->WriteComplete())
   {
      next_size_ = destination_alu_->GetSize();
      write_end_ = false;
      next_bus_operation_ = &M68k::WriteCycle;
      next_waiting_instruction_ = &M68k::WriteEnd;
      next_data_ = destination_alu_->WriteNextWord(next_address_);

      // If b : Set LDS/UDS

      current_function_ = &M68k::WaitForWriteSourceToDestination;
      return false;
   }
   else
   {
      Fetch();
      return true;
   }
}


unsigned int M68k::OpcodeBset()
{
   // Do it and adjust the flags
   unsigned int value = destination_alu_->GetU32();

   // Destination = memory ?
   unsigned int bit_to_test = destination_alu_->IsDataRegister()? (1 << (data_ & 0x1F)) :(1 << (data_ & 7));
   if (bit_to_test > 0xFFFF) idle_clocks_ += 2;   // High word of a register

   if (value & bit_to_test)
   {
      sr_ = sr_ & ~F_Z;
   }
   else
   {
      sr_ |= F_Z;
   }
   value |= bit_to_test;
   destination_alu_->WriteInput(value);
   Fetch();
   return true;
}

unsigned int M68k::OpcodeBset2()
{

   if (!destination_alu_->WriteComplete())
   {
      next_size_ = destination_alu_->GetSize();
      write_end_ = false;
      next_bus_operation_ = &M68k::WriteCycle;
      next_waiting_instruction_ = &M68k::WriteEnd;
      next_data_ = destination_alu_->WriteNextWord(next_address_);

      // If b : Set LDS/UDS

      current_function_ = &M68k::WaitForWriteSourceToDestination;
      return false;
   }
   else
   {
      Fetch();
      return true;
   }
}

unsigned int M68k::DecodeBtst_D()
{
   // Decode , M, Xn
   if (((ird_ >> 3) & 0x7) == 0)
   {
      size_ = 2;
   }
   else
   {
      size_ = 0;
   }

   source_alu_ = source_factory_.InitAlu(0, (ird_>>9)&0x7, 2);
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);
   time_counter_ = 0;
   Fetch();
   return true;
}

unsigned int M68k::OpcodeBtst_D()
{
   // Do it and adjust the flags
   //destination_alu_->Btst(data_, sr_);
   bool result = false;

   if (destination_alu_->IsDataRegister())
   {
      result = (destination_alu_->GetU32() & (1 << (source_alu_ ->GetU8()& 0x1F)));
   }
   else
   {
      result = (destination_alu_->GetU8() & (1 << (source_alu_->GetU8() & 7)));
   }
   if (result)
   {
      sr_ = sr_ & ~F_Z;
   }
   else
   {
      sr_ |= F_Z;
   }

   // Fetch x1
   Fetch();
   return true;
}

unsigned int M68k::DecodeBtst()
{
   // Decode , M, Xn
   // decode size
   size_ = (ird_ >> 6) & 0x3;
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, (ird_) & 0x7, size_);
   time_counter_ = 0;
   data_ = irc_ & 0xFF;
   Fetch();
   return true;
}

unsigned int M68k::OpcodeBtst()
{
   // Do it and adjust the flags
   //destination_alu_->Btst(data_, sr_);
   bool result = false;

   if (destination_alu_->IsDataRegister())
   {
      result = (destination_alu_->GetU32() & (1 << (data_ & 0x1F)));
   }
   else
   {
      result = (destination_alu_->GetU8() & (1 << (data_ & 7)));
   }
   if (result)
   {
      sr_ = sr_ & ~F_Z;
   }
   else
   {
      sr_ |= F_Z;
   }
   
   // Fetch x1
   Fetch();
   return true;
}


unsigned int M68k::DecodeEoriSr()
{
   if (sr_ & 0x2000)
   {
      sr_ ^= irc_ & SR_MASK;
   }
   else
   {
      return TRAP(8);
   }
   Fetch();
   return true;
}

unsigned int M68k::DecodeEoriToCcr()
{
   sr_ ^= (irc_ & 0x1F);

   Fetch();
   return true;
}

unsigned int M68k::DecodeExg()
{
   unsigned int opmode = (ird_ >> 3) & 0x1F;

   unsigned int* reg2 = 0;
   unsigned int* reg1 = 0;

   // exchange
   switch (opmode)
   {
   case 0x8: // data register
      reg1 = &d_[(ird_ >> 9) & 0x7];
      reg2 = &d_[ird_ & 0x7];
      break;
   case 0x9: // address
   {
      if ((ird_ & 0x7) == 7)
      {
         reg2 = (sr_ & 0x2000) ? &ssp_ : &usp_;
      }
      else
      {
         reg2 = &a_[ird_ & 0x7];
      }

      if (((ird_ >> 9) & 0x7) == 7)
      {
         if (sr_ & 0x2000)
         {
            reg1 = &ssp_;
         }
         else
         {
            reg1 = &usp_;
         }
      }
      else
      {
         reg1 = &a_[(ird_ >> 9) & 0x7];
      }
      break;
   }
   case 0x11: // data / address
      reg1 = &d_[(ird_ >> 9) & 0x7];
      if ((ird_ & 0x7) == 7)
      {
         reg2 = (sr_ & 0x2000) ? &ssp_ : &usp_;
      }
      else
      {
         reg2 = &a_[ird_ & 0x7];
      }
      break;
   default:
      // todo : ERROR !
      break;
   }

   unsigned int tmp = *reg1;
   *reg1 = *reg2;
   *reg2 = tmp;

   Fetch();
   return true;
}

unsigned int M68k::DecodeExt()
{
   unsigned int& reg = d_[ird_ & 0x7];
   if (ird_ & 0x40)
   {
      // word to long : copy bit 15 to 31-16
      reg = static_cast<unsigned int>(static_cast<short>(reg & 0xFFFF));
      SetFlagsLogic(reg, 2);
   }
   else
   {
      // byte to word : copy bit 7 to 15-8
      reg = (reg & 0xFFFF0000) | (static_cast<unsigned int>(static_cast<signed char>(reg & 0xFF)) & 0xFFFF);
      SetFlagsLogic(reg, 1);
   }
   Fetch();
   return true;
}

unsigned int M68k::DecodeJmp()
{
   // The address is taken from the prefetched words : the queue is not filled again before the jump
   const unsigned int mode = (ird_ >> 3) & 0x7;
   const unsigned int reg = ird_ & 0x7;
   const unsigned int extension_words = (mode == 2) ? 0 : ((mode == 7 && reg == 1) ? 2 : 1);
   return_address_ = pc_ - 2 + 2 * extension_words;

   destination_alu_ = destination_factory_.InitAlu(mode, reg, 1);
   destination_alu_->Init();
   if (!destination_alu_->FetchComplete()) destination_alu_->AddWord(irc_);
   if (!destination_alu_->FetchComplete()) Fetch();
   return true;
}

// Second word of an absolute long address
unsigned int M68k::FetchJumpAddress()
{
   if (!destination_alu_->FetchComplete())
   {
      if (!irc_ready_) return false;
      irc_ready_ = false;
      destination_alu_->AddWord(irc_);
   }
   return true;
}

unsigned int M68k::OpcodeJsr()
{
   unsigned int pc_write = return_address_;
   // The address is computed before the stack pointer moves : JSR (A7)
   pc_ = destination_alu_->GetEffectiveAddress();
   AddressRegister(7) -= 4;

   // Write pc to the stack
   source_alu_ = source_factory_.InitAlu(7, 4, 2); // Immediate
   source_alu_->AddWord(pc_write >> 16);
   source_alu_->AddWord(pc_write & 0xFFFF);
   destination_alu_ = destination_factory_.InitAlu(2, 7, 2);

   if (destination_alu_->WriteInput(source_alu_))
   {
      if (!destination_alu_->WriteComplete())
      {
         next_size_ = 1;
         write_end_ = false;
         next_bus_operation_ = &M68k::WriteCycle;
         next_waiting_instruction_ = &M68k::WriteEnd;
         next_data_ = destination_alu_->WriteNextWord(next_address_);
         current_function_ = &M68k::WaitForWriteSourceToDestination;
         return false;
      }
   }
   return true;
}

unsigned int M68k::OpcodeJsr2()
{
   
   // Fetch new value
   Fetch();
   current_function_ = &M68k::CpuFetchInit;
   return false;
}

unsigned int M68k::OpcodeJmp()
{
   pc_ = destination_alu_->GetEffectiveAddress();
   Fetch();
   return true;
}

unsigned int M68k::DecodeTst()
{
   size_ = (ird_ >> 6) & 0x3;
   destination_alu_ = destination_factory_.InitAlu((ird_ >> 3) & 0x7, ird_ & 0x7, size_);

   return true;
}

unsigned int M68k::OpcodeTst()
{
   // TST
   sr_ &= 0xFFF0;
   switch (size_)
   {
   case 0:
   {
      char value = destination_alu_->GetU8();
      if (value == 0) sr_|= 0x4;
      if ((value >> 7) & 0x1) sr_ |= 0x8;
      break;
   }
   case 1:
   {
      short value = destination_alu_->GetU16();
      if (value == 0) sr_ |= 0x4;
      if (value < 0) sr_ |= 0x8;
      break;
   }
   case 2:
   {
      int value = destination_alu_->GetU32();
      if (value == 0) sr_ |= 0x4;
      if (value < 0) sr_ |= 0x8;
      break;
   }
   }
   Fetch();
   return true;
}

unsigned int M68k::DecodeUnlk()
{
   // Decode displacement
   unsigned int An = AddressRegister(ird_ & 0x7);
   AddressRegister(7) = An;

   // Write register to the stack
   source_alu_ = source_factory_.InitAlu(7, 1, 2); // Absolute long
   source_alu_->Init();

   source_alu_->AddWord(An >> 16);
   source_alu_->AddWord(An & 0xFFFF);
   return true;
}

unsigned int M68k::OpcodeUnlk()
{
   AddressRegister(7) += 4;
   AddressRegister(ird_ & 0x7) = source_alu_->GetU32();
   Fetch();
   return true;

}

//////////////////////////////////
// opcode handling
const char* M68k::GetName(unsigned int* data)
{
   if (data == &a_[7]) return "SP";

   return "NOP";
}

unsigned int M68k::INT()
{
   vector_ = int_ + 24;
   idle_clocks_ += 16;   // 44 clocks, with the acknowledge cycle

   sr_trapped_ = sr_;

   sr_ |= 0x2000; // Set S

   // The interrupt mask is replaced by the level being serviced
   sr_ = (sr_ & ~0x0700) | ((int_ & 0x7) << 8);
   

   sr_ &= 0x3FFF; // Remove T

   pc_ -= 4; // Current pc is written

   // Set the execution
   index_list_ = 1;
   current_working_list_ = M68k::IllegalInstruction_;
   current_function_ = M68k::IllegalInstruction_[index_list_];
   return (this->*current_function_)();
}

unsigned int M68k::TRAP( unsigned int vector)
{
   // CHK (An)+ / DIVx (An)+ : the operand was read
   if (source_alu_ != nullptr) source_alu_->Complete();
   if (destination_alu_ != nullptr) destination_alu_->Complete();
   vector_ = vector;
   // 34 clocks (TRAP, TRAPV, privilege), 38 for a division by zero, 40 for CHK
   idle_clocks_ += (vector == 5) ? 10 : 6;

   sr_trapped_ = sr_;

   sr_ |= 0x2000; // Set S
   sr_ &= 0x3FFF; // Remove T

   pc_ -= 4; // Current pc is written

   // Set the execution
   index_list_ = 1;
   current_working_list_ = M68k::IllegalInstruction_;
   current_function_ = M68k::IllegalInstruction_[index_list_];
   return (this->*current_function_)();
}

// Illegal instruction / Line A / Line F : first step of the exception sequence.
unsigned int M68k::DecodeNotSupported()
{
   EnterIllegal();
   return true;
}

void M68k::EnterIllegal()
{
   switch (ird_ & 0xF000)
   {
   case 0xA000: vector_ = 10; break;   // Line 1010 emulator
   case 0xF000: vector_ = 11; break;   // Line 1111 emulator
   default:     vector_ = 4; break;    // Illegal instruction
   }
   idle_clocks_ += 6;   // 34 clocks
   sr_trapped_ = sr_;
   sr_ |= 0x2000;    // Set S
   sr_ &= 0x7FFF;    // Remove T
   pc_ -= 4;         // The stacked PC is the address of the illegal opcode
}

// An addressing mode that does not exist for this instruction was decoded : illegal instruction.
bool M68k::CheckInvalidAddressingMode()
{
   if (!source_factory_.invalid_ && !destination_factory_.invalid_)
      return false;
   source_factory_.invalid_ = false;
   destination_factory_.invalid_ = false;
   EnterIllegal();
   // The main loop goes on with IllegalInstruction_[1] (stack PC, SR, jump to the vector)
   current_working_list_ = M68k::IllegalInstruction_;
   index_list_ = 0;
   return true;
}

// Address error (vector 3). Stacked, from the top : status, address of the access, opcode, SR, PC.
// Some games jump to an odd address on purpose, to go on in their own handler (Shadow of the Beast).
void M68k::AddressError()
{
   const bool fetch = next_waiting_instruction_ == &M68k::FetchEnd;
   const bool read = next_bus_operation_ == &M68k::ReadCycle;
   const bool in_exception = current_working_list_ == AddressError_ || current_working_list_ == IllegalInstruction_;
   // A second fault while the first one is being stacked : the CPU stops
   const bool double_fault = current_working_list_ == AddressError_ || (ssp_ & 1);

   fault_address_ = next_address_;
   // The high bits are the ones of the opcode
   fault_status_ = (ird_ & 0xFFE0) | (read ? 0x10 : 0) | (in_exception ? 0x08 : 0) | ((sr_ & 0x2000) ? 4 : 0) | (fetch ? 2 : 1);

   next_bus_operation_ = nullptr;
   next_waiting_instruction_ = nullptr;
   irc_ready_ = false;
   write_end_ = false;
   source_alu_ = nullptr;
   destination_alu_ = nullptr;

   if (double_fault)
   {
      index_list_ = 0;
      current_working_list_ = Halted_;
      current_function_ = *current_working_list_;
      return;
   }
   // The stacked PC is only near the instruction. After a jump, pc_ is already the target
   pc_ = fetch ? instruction_address_ + 2 : pc_ - 2;
   vector_ = 3;
   idle_clocks_ += 6;   // 50 clocks
   sr_trapped_ = sr_;
   sr_ |= 0x2000;    // Set S
   sr_ &= 0x7FFF;    // Remove T

   index_list_ = 1;
   current_working_list_ = AddressError_;
   current_function_ = current_working_list_[index_list_];
}

// Push a value on the supervisor stack (size : 1 word, 2 long)
unsigned int M68k::StackFault(unsigned int value, unsigned int size)
{
   ssp_ -= 2 * size;
   source_alu_ = source_factory_.InitAlu(7, 4, size); // Immediate
   if (size == 2) source_alu_->AddWord(value >> 16);
   source_alu_->AddWord(value & 0xFFFF);
   destination_alu_ = destination_factory_.InitAlu(7, 1, 2); // Absolute
   destination_alu_->AddWord(ssp_ >> 16);
   destination_alu_->AddWord(ssp_ & 0xFFFF);
   destination_alu_->WriteInput(source_alu_);
   return WriteSourceToDestinationSimple();
}

unsigned int M68k::NotSupported()
{
   // SSP -4; PC -> (SSP)
   ssp_ -= 4;

   // Write pc to the stack

   source_alu_ = source_factory_.InitAlu(7, 4, 2); // Immediate
   source_alu_->AddWord(pc_ >> 16);
   source_alu_->AddWord(pc_ & 0xFFFF);
   
   // Write to the ssp 
   destination_alu_ = destination_factory_.InitAlu(7, 1, 2); // Absolute
   destination_alu_->AddWord(ssp_ >> 16);
   destination_alu_->AddWord(ssp_ & 0xFFFF);

   if (destination_alu_->WriteInput(source_alu_))
   {
      if (!destination_alu_->WriteComplete())
      {
         next_size_ = 1;
         write_end_ = false;
         next_bus_operation_ = &M68k::WriteCycle;
         next_waiting_instruction_ = &M68k::WriteEnd;
         next_data_ = destination_alu_->WriteNextWord(next_address_);
         current_function_ = &M68k::WaitForWriteSourceToDestination;
         return false;
      }
   }
   return true;
}


unsigned int M68k::NotSupported2()
{
   
   // SSP -2; SR -> (SSP)
   ssp_ -= 2;

   // Write pc to the stack
   source_alu_ = source_factory_.InitAlu(7, 4, 1); // Immediate
   source_alu_->AddWord(sr_trapped_);

   // Write to the ssp 
   destination_alu_ = destination_factory_.InitAlu(7, 1, 2); // Absolute
   destination_alu_->AddWord(ssp_ >> 16);
   destination_alu_->AddWord(ssp_ & 0xFFFF);

   if (destination_alu_->WriteInput(source_alu_))
   {
      if (!destination_alu_->WriteComplete())
      {
         next_size_ = 1;
         write_end_ = false;
         next_bus_operation_ = &M68k::WriteCycle;
         next_waiting_instruction_ = &M68k::WriteEnd;
         next_data_ = destination_alu_->WriteNextWord(next_address_);
         current_function_ = &M68k::WaitForWriteSourceToDestination;
         return false;
      }
   }
   return true;
}

unsigned int M68k::NotSupported3()
{
   // pc = vector_ * 4;
// Write pc to the stack
   source_alu_ = source_factory_.InitAlu(7, 1, 2); // Absolute
   source_alu_->AddWord((vector_ * 4) >> 16);
   source_alu_->AddWord((vector_ * 4) & 0xFFFF);
   return true;
}



unsigned int M68k::NotSupported4()
{
   pc_ = source_alu_->GetU32();
   // Fetch new value
   Fetch();
   current_function_ = &M68k::CpuFetchInit;
   return false;
}

unsigned int M68k::OpcodeNop()
{
   return 0;
}

/////////////////////////////////////////////////////////////////////////////
// Snapshot
bool M68k::IsSnapshotPoint() const
{
   const bool waiting = current_waiting_instruction_ == nullptr || current_waiting_instruction_ == &M68k::FetchEnd || current_waiting_instruction_ == &M68k::WriteEnd;
   const bool next = next_waiting_instruction_ == nullptr || next_waiting_instruction_ == &M68k::FetchEnd || next_waiting_instruction_ == &M68k::WriteEnd;
   return new_opcode_ != 0 && index_list_ == 0 && current_working_list_ == working_array_[ird_] && waiting && next;
}

void M68k::SyncState(StateArchive& archive)
{
   static const BusOperation OPERATIONS[] = { nullptr, &M68k::BusIdle, &M68k::ReadCycle, &M68k::WriteCycle };
   static const WaitingInstruction WAITING[] = { nullptr, &M68k::FetchEnd, &M68k::WriteEnd };
   auto sync_pointer = [&archive](auto& pointer, const auto& list)
   {
      const unsigned int count = sizeof(list) / sizeof(list[0]);
      unsigned int index = 0;
      while (archive.IsSaving() && index < count && list[index] != pointer)
         index++;
      archive.Sync(index);
      if (index < count)
         pointer = list[index];
      else
         archive.Fail();
   };

   archive.Tag(0x43505530);      // CPU0
   archive.Sync(d_, a_, usp_, ssp_, pc_, sr_, irc_, ird_, ir_, int_);
   archive.Sync(current_state_, current_data_, new_opcode_, idle_clocks_, irc_ready_, write_end_, bus_granted_, current_address_,
      next_address_, next_data_, next_size_);
   sync_pointer(current_bus_operation_, OPERATIONS);
   sync_pointer(next_bus_operation_, OPERATIONS);
   sync_pointer(current_waiting_instruction_, WAITING);
   sync_pointer(next_waiting_instruction_, WAITING);
   if (!archive.IsSaving())
   {
      starting_ = false;
      instruction_address_ = pc_ - 4;
      current_working_list_ = working_array_[ird_];
      current_function_ = *current_working_list_;
      index_list_ = 0;
   }
}
