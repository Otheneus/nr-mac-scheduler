#pragma once
#include <cstdint>

namespace nrsim {

// Numerology mu = 1: 30 kHz SCS, 14 symbols in a 0.5 ms slot.
inline constexpr double kSlotSec = 0.5e-3;
inline constexpr double kSlotMs = 0.5;
inline constexpr double kScsHz = 30e3;
inline constexpr int kSubcarriersPerPrb = 12;
inline constexpr int kSymbolsPerSlot = 14;
inline constexpr int kMaxPrb = 273;  // 100 MHz @ 30 kHz

// PDSCH: 2 symbols PDCCH, 12 PDSCH symbols, 1 DMRS symbol (type 1, 12 RE/PRB).
inline constexpr int kPdschSymbols = 12;
inline constexpr int kDmrsRePerPrb = 12;
inline constexpr int kRePerPrb = kSubcarriersPerPrb * kPdschSymbols - kDmrsRePerPrb;  // 132
// Resource elements per PRB per slot used for the Shannon bound (all 14 symbols).
inline constexpr int kShannonRePerPrb = kSubcarriersPerPrb * kSymbolsPerSlot;  // 168

inline constexpr int kMaxRbg = 32;            // RBG bitmask fits in uint32_t
inline constexpr int kMaxAllocPerSlot = 64;   // hard cap on DCIs per slot
inline constexpr int kMaxHarq = 16;

enum class TrafficClass : uint8_t { FullBuffer = 0, Voice = 1, Video = 2, Ftp = 3 };

inline const char* to_string(TrafficClass c) {
    switch (c) {
        case TrafficClass::FullBuffer: return "full_buffer";
        case TrafficClass::Voice: return "voice";
        case TrafficClass::Video: return "video";
        case TrafficClass::Ftp: return "ftp";
    }
    return "?";
}

}  // namespace nrsim
