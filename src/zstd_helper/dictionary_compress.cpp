// Author: user
#include "dictionary_compress.h"
#include <butil/logging.h>
#include "common.h"

/* createDict() :
   `dictFileName` is supposed to have been created using `zstd --train` */
ZSTD_CDict* CreateCDict(const char* dict_file_name, int c_level) {
    size_t dictSize;
    void* const dictBuffer = mallocAndLoadFile_orDie(dict_file_name, &dictSize);
    ZSTD_CDict* cdict      = ZSTD_createCDict(dictBuffer, dictSize, c_level);
    free(dictBuffer);
    return cdict;
}

// std::string Compress(const void* in_buff, size_t in_size, const ZSTD_CDict* cdict) {
bool ZstdCompress(const void* in_buff, size_t in_size, const ZSTD_CDict* cdict, std::string* p_result) {
    size_t const out_size = ZSTD_compressBound(in_size);
    // void* const out_buff  = malloc_orDie(out_size);
    void* const out_buff = malloc(out_size);
    if (!out_buff) return false;

    /* Compress using the dictionary.
     * This function writes the dictionary id, and content size into the header.
     * But, it doesn't use a checksum. You can control these options using the
     * advanced API: ZSTD_CCtx_setParameter(), ZSTD_CCtx_refCDict(),
     * and ZSTD_compress2().
     */
    ZSTD_CCtx* const cctx = ZSTD_createCCtx();
    if (!cctx) {
        // return "";
        LOG(ERROR) << "ZSTD_createCCtx() failed!";
        free(out_buff);
        return false;
    }
    size_t const c_size = ZSTD_compress_usingCDict(cctx, out_buff, out_size, in_buff, in_size, cdict);
    // CHECK_ZSTD(c_size);
    if (ZSTD_isError(c_size)) {
        LOG(ERROR) << "error compressing: " << ZSTD_getErrorName(c_size);
        free(out_buff);
        ZSTD_freeCCtx(cctx); /* never fails */
        return false;
    }

    // return output
    // std::string output(static_cast<const char*>(out_buff), c_size);
    p_result->append(static_cast<const char*>(out_buff), c_size);

    ZSTD_freeCCtx(cctx); /* never fails */
    free(out_buff);
    // return output;
    return true;
}

