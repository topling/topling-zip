#pragma once
// zstd 内部 FSE 接口的适配层，使用 FSE 的代码应包含本文件，不要直接包含 zstd/lib/common/fse.h
//
// 1. 新版 zstd 的内部头文件不再自带 extern "C"，C++ 直接包含会导致链接失败
// 2. 新版 zstd 删除了 FSE_{create,free}{C,D}Table, FSE_buildDTable, FSE_decompress_usingDTable，
//    FSE_buildCTable 则只剩声明没有实现，这里在 namespace terark 中补齐同名函数，
//    数据格式与 zstd 1.4.5 的同名函数完全相同（DictZipBlobStore 的 kFSE 数据会持久化）

#include <limits.h>
#include <stddef.h>
#include <string.h>

extern "C" {
#include <zstd/lib/common/fse.h>
}

namespace terark {

FSE_CTable* FSE_createCTable(unsigned maxSymbolValue, unsigned tableLog);
void        FSE_freeCTable(FSE_CTable* ct);
size_t      FSE_buildCTable(FSE_CTable* ct, const short* normalizedCounter,
                            unsigned maxSymbolValue, unsigned tableLog);

FSE_DTable* FSE_createDTable(unsigned tableLog);
void        FSE_freeDTable(FSE_DTable* dt);
size_t      FSE_buildDTable(FSE_DTable* dt, const short* normalizedCounter,
                            unsigned maxSymbolValue, unsigned tableLog);

size_t FSE_decompress_usingDTable(void* dst, size_t dstCapacity,
                                  const void* cSrc, size_t cSrcSize,
                                  const FSE_DTable* dt);

} // namespace terark
