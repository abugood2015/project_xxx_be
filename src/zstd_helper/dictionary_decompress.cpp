// Author: user
#include "dictionary_decompress.h"
#include <butil/logging.h>
#include "common.h"

/* createDict() :
   `dictFileName` is supposed to have been created using `zstd --train` */
ZSTD_DDict* CreateDDict(const char* dict_file_name) {
    size_t dictSize;
    void* const dictBuffer  = mallocAndLoadFile_orDie(dict_file_name, &dictSize);
    ZSTD_DDict* const ddict = ZSTD_createDDict(dictBuffer, dictSize);
    free(dictBuffer);
    return ddict;
}

bool ZstdDecompress(const void* in_buff, size_t in_size, const ZSTD_DDict* ddict, std::string* p_result) {
    // unsigned long long const out_size = ZSTD_findDecompressedSize(in_buff, in_size);  // NOLINT
    unsigned long long const out_size = ZSTD_getFrameContentSize(in_buff, in_size);  // NOLINT
    if (out_size == ZSTD_CONTENTSIZE_ERROR) {
        LOG(ERROR) << "not compressed by zstd: " << in_buff;
        return false;
    }
    if (out_size == ZSTD_CONTENTSIZE_UNKNOWN) {
        LOG(ERROR) << "original size unknown: " << in_buff;
        return false;
    }

    void* const out_buff = malloc(out_size);
    if (!out_buff) return false;

    /* Decompress using the dictionary.
     * If you need to control the decompression parameters, then use the
     * advanced API: ZSTD_DCtx_setParameter(), ZSTD_DCtx_refDDict(), and
     * ZSTD_decompressDCtx().
     */
    ZSTD_DCtx* const dctx = ZSTD_createDCtx();
    if (!dctx) {
        LOG(ERROR) << "ZSTD_createDCtx() failed!";
        free(out_buff);
        return false;
    }

    size_t const d_size = ZSTD_decompress_usingDDict(dctx, out_buff, out_size, in_buff, in_size, ddict);
    if (d_size != out_size) {
        LOG(ERROR) << "error decoding: " << ZSTD_getErrorName(d_size);
        free(out_buff);
        ZSTD_freeDCtx(dctx);
        return false;
    }

    p_result->append(static_cast<const char*>(out_buff), d_size);

    ZSTD_freeDCtx(dctx);
    free(out_buff);
    return true;
}

// std::string Decompress(const void* in_buff, size_t in_size, const ZSTD_DDict* ddict) {
//     /* Read the content size from the frame header. For simplicity we require
//      * that it is always present. By default, zstd will write the content size
//      * in the header when it is known. If you can't guarantee that the frame
//      * content size is always written into the header, either use streaming
//      * decompression, or ZSTD_decompressBound().
//      */
//     unsigned long long const out_size = ZSTD_getFrameContentSize(in_buff, in_size);
//     if (out_size == ZSTD_CONTENTSIZE_ERROR) {
//         LOG(ERROR) << in_buff << "not compressed by zstd!";
//         return "";
//     }
//     if (out_size == ZSTD_CONTENTSIZE_UNKNOWN) {
//         LOG(ERROR) << in_buff << "original size unknown!";
//         return "";
//     }
//     void* out_buff = malloc_orDie((size_t)out_size);
//
//     /* Check that the dictionary ID matches.
//      * If a non-zstd dictionary is used, then both will be zero.
//      * By default zstd always writes the dictionary ID into the frame.
//      * Zstd will check if there is a dictionary ID mismatch as well.
//      */
//     unsigned const expectedDictID = ZSTD_getDictID_fromDDict(ddict);
//     unsigned const actualDictID   = ZSTD_getDictID_fromFrame(in_buff, in_size);
//     if (actualDictID != expectedDictID) {
//         LOG(ERROR) << "DictID mismatch: expected " << expectedDictID << "got " << actualDictID;
//         return "";
//     }
//
//     /* Decompress using the dictionary.
//      * If you need to control the decompression parameters, then use the
//      * advanced API: ZSTD_DCtx_setParameter(), ZSTD_DCtx_refDDict(), and
//      * ZSTD_decompressDCtx().
//      */
//     ZSTD_DCtx* const dctx = ZSTD_createDCtx();
//     if (!dctx) {
//         LOG(ERROR) << "ZSTD_createDCtx() failed!";
//         return "";
//     }
//     size_t const dSize = ZSTD_decompress_usingDDict(dctx, out_buff, out_size, in_buff, in_size, ddict);
//     CHECK_ZSTD(dSize);
//     /* When zstd knows the content size, it will error if it doesn't match. */
//     if (dSize != out_size) {
//         LOG(ERROR) << "Impossible because zstd will check this condition!";
//         return "";
//     }
//
//     // return output
//     std::string output(static_cast<const char*>(out_buff), dSize);
//
//     ZSTD_freeDCtx(dctx);
//     free(out_buff);
//     return output;
// }
