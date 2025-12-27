#ifndef AESHELPER_H_
#define AESHELPER_H_

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <openssl/aes.h>
#include <butil/iobuf.h>

extern bool aes_cbc_encrypt(const char* inputData, size_t inputSize, const std::string& aesKey, const std::string& aesIv, std::string& result);

extern bool aes_cbc_decrypt(const char* inputData, size_t inputSize, const std::string& aesKey, const std::string& aesIv, std::string& result);

extern bool aes_cbc_decrypt(butil::IOBuf& inputBuf, const std::string& aesKey, const std::string& aesIv, butil::IOBuf& outputBuf);

#endif /* AESHELPER_H_ */
