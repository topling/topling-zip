// 先包含系统头文件，避免它们在下面的 extern "C" 中被首次包含
#include <assert.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__SSE2__)
#   include <immintrin.h>
#endif
#if defined(__ARM_NEON)
#   include <arm_neon.h>
#endif
#if defined(__ARM_FEATURE_SVE)
#   include <arm_sve.h>
#endif

#define FSE_STATIC_LINKING_ONLY // for FSE_buildXTable_wksp, FSE_DState_t, BIT_DStream_t ...
#include "zstd_fse.h"

namespace terark {

FSE_CTable* FSE_createCTable(unsigned maxSymbolValue, unsigned tableLog) {
    if (tableLog > FSE_TABLELOG_ABSOLUTE_MAX) tableLog = FSE_TABLELOG_ABSOLUTE_MAX;
    return (FSE_CTable*)malloc(FSE_CTABLE_SIZE(tableLog, maxSymbolValue));
}

void FSE_freeCTable(FSE_CTable* ct) {
    free(ct);
}

size_t FSE_buildCTable(FSE_CTable* ct, const short* normalizedCounter,
                       unsigned maxSymbolValue, unsigned tableLog) {
    if (maxSymbolValue > FSE_MAX_SYMBOL_VALUE) return ERROR(maxSymbolValue_tooLarge);
    if (tableLog > FSE_MAX_TABLELOG) return ERROR(tableLog_tooLarge);
    unsigned wksp[FSE_BUILD_CTABLE_WORKSPACE_SIZE_U32(FSE_MAX_SYMBOL_VALUE, FSE_MAX_TABLELOG)];
    return FSE_buildCTable_wksp(ct, normalizedCounter, maxSymbolValue, tableLog, wksp, sizeof(wksp));
}

FSE_DTable* FSE_createDTable(unsigned tableLog) {
    if (tableLog > FSE_TABLELOG_ABSOLUTE_MAX) tableLog = FSE_TABLELOG_ABSOLUTE_MAX;
    return (FSE_DTable*)malloc(FSE_DTABLE_SIZE(tableLog));
}

void FSE_freeDTable(FSE_DTable* dt) {
    free(dt);
}

size_t FSE_buildDTable(FSE_DTable* dt, const short* normalizedCounter,
                       unsigned maxSymbolValue, unsigned tableLog) {
    if (maxSymbolValue > FSE_MAX_SYMBOL_VALUE) return ERROR(maxSymbolValue_tooLarge);
    if (tableLog > FSE_MAX_TABLELOG) return ERROR(tableLog_tooLarge);
    unsigned wksp[FSE_BUILD_DTABLE_WKSP_SIZE_U32(FSE_MAX_TABLELOG, FSE_MAX_SYMBOL_VALUE)];
    return FSE_buildDTable_wksp(dt, normalizedCounter, maxSymbolValue, tableLog, wksp, sizeof(wksp));
}

// 与 zstd/common/fse_decompress.c 中的 FSE_decompress_usingDTable_generic 逻辑相同，该函数在新版中是 static
template<bool Fast>
static inline size_t
FSE_decompress_usingDTable_tpl(void* dst, size_t dstCapacity,
                               const void* cSrc, size_t cSrcSize,
                               const FSE_DTable* dt) {
    BYTE* const ostart = (BYTE*)dst;
    BYTE* const oend = ostart + dstCapacity;
    BYTE* op = ostart;

    BIT_DStream_t bitD;
    size_t const initResult = BIT_initDStream(&bitD, cSrc, cSrcSize);
    if (FSE_isError(initResult)) return initResult;

    FSE_DState_t state1;
    FSE_DState_t state2;
    FSE_initDState(&state1, &bitD, dt);
    FSE_initDState(&state2, &bitD, dt);
    if (BIT_reloadDStream(&bitD) == BIT_DStream_overflow) return ERROR(corruption_detected);

    auto getSymbol = [&bitD](FSE_DState_t* state) {
        return Fast ? FSE_decodeSymbolFast(state, &bitD) : FSE_decodeSymbol(state, &bitD);
    };
    constexpr size_t containerBits = sizeof(bitD.bitContainer) * 8;

    // 4 symbols per loop
    for (; BIT_reloadDStream(&bitD) == BIT_DStream_unfinished && oend - op > 3; op += 4) {
        op[0] = getSymbol(&state1);
        if (FSE_MAX_TABLELOG*2+7 > containerBits)
            BIT_reloadDStream(&bitD);
        op[1] = getSymbol(&state2);
        if (FSE_MAX_TABLELOG*4+7 > containerBits) {
            if (BIT_reloadDStream(&bitD) > BIT_DStream_unfinished) { op += 2; break; }
        }
        op[2] = getSymbol(&state1);
        if (FSE_MAX_TABLELOG*2+7 > containerBits)
            BIT_reloadDStream(&bitD);
        op[3] = getSymbol(&state2);
    }

    // tail, ends at exactly BIT_DStream_completed
    while (true) {
        if (oend - op < 2) return ERROR(dstSize_tooSmall);
        *op++ = getSymbol(&state1);
        if (BIT_reloadDStream(&bitD) == BIT_DStream_overflow) {
            *op++ = getSymbol(&state2);
            break;
        }
        if (oend - op < 2) return ERROR(dstSize_tooSmall);
        *op++ = getSymbol(&state2);
        if (BIT_reloadDStream(&bitD) == BIT_DStream_overflow) {
            *op++ = getSymbol(&state1);
            break;
        }
    }
    return size_t(op - ostart);
}

size_t FSE_decompress_usingDTable(void* dst, size_t dstCapacity,
                                  const void* cSrc, size_t cSrcSize,
                                  const FSE_DTable* dt) {
    FSE_DTableHeader header;
    memcpy(&header, dt, sizeof(header));
    if (header.fastMode)
        return FSE_decompress_usingDTable_tpl<true >(dst, dstCapacity, cSrc, cSrcSize, dt);
    else
        return FSE_decompress_usingDTable_tpl<false>(dst, dstCapacity, cSrc, cSrcSize, dt);
}

} // namespace terark
