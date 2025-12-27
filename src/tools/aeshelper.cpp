#include "aeshelper.h"

bool aes_cbc_encrypt(const char* inputData, size_t inputSize, const std::string& aesKey, const std::string& aesIv, std::string& result)
{
    AES_KEY aes;
    unsigned char key[AES_BLOCK_SIZE];
    memset(key, 0, AES_BLOCK_SIZE);
    memcpy(key, aesKey.c_str(), AES_BLOCK_SIZE);
    if (AES_set_encrypt_key(key, AES_BLOCK_SIZE * 8, &aes) < 0)
        return false;

    size_t len = 0;
    if ((inputSize + 1) % AES_BLOCK_SIZE == 0)
        len = inputSize + 1;
    else
        len = ((inputSize + 1) / AES_BLOCK_SIZE + 1) * AES_BLOCK_SIZE;

    unsigned char* input_string = NULL;
    input_string = (unsigned char*)calloc(len, sizeof(unsigned char));
    if (input_string == NULL)
        return false;
    strncpy((char*)input_string, inputData, inputSize);

    unsigned char* ciphertext = NULL;
    ciphertext = (unsigned char*)calloc(len, sizeof(unsigned char));
    if (ciphertext == NULL)
    {
        free(input_string);
        return false;
    }

    unsigned char iv[AES_BLOCK_SIZE];
    memset(iv, 0, AES_BLOCK_SIZE);
    memcpy(iv, aesIv.c_str(), AES_BLOCK_SIZE);
    AES_cbc_encrypt(input_string, ciphertext, len, &aes, iv, AES_ENCRYPT);

    result.assign((const char*)ciphertext, (std::string::size_type)len);
    free(input_string);
    free(ciphertext);
    return true;
}


bool aes_cbc_decrypt(const char* inputData, size_t inputSize, const std::string& aesKey, const std::string& aesIv, std::string& result)
{
    AES_KEY aes;
    unsigned char key[AES_BLOCK_SIZE];
    memset(key, 0, AES_BLOCK_SIZE);
    memcpy(key, aesKey.c_str(), AES_BLOCK_SIZE);
    //if (AES_set_encrypt_key(key, AES_BLOCK_SIZE * 8, &aes) < 0)
    //    return false;
    if (AES_set_decrypt_key(key, AES_BLOCK_SIZE * 8, &aes) < 0)
        return false;

    unsigned char* decrypt_string = NULL;
    decrypt_string = (unsigned char*)calloc(inputSize, sizeof(unsigned char));
    if (decrypt_string == NULL)
        return false;

    unsigned char iv[AES_BLOCK_SIZE];
    memset(iv, 0, AES_BLOCK_SIZE);
    memcpy(iv, aesIv.c_str(), AES_BLOCK_SIZE);
    AES_cbc_encrypt((const unsigned char*)inputData, decrypt_string, inputSize, &aes, iv, AES_DECRYPT);
    result.assign((char *)decrypt_string, inputSize);
    free(decrypt_string);
    return true;
}


bool aes_cbc_decrypt(butil::IOBuf& inputBuf, const std::string& aesKey, const std::string& aesIv, butil::IOBuf& outputBuf)
{
    AES_KEY aes;
    unsigned char key[AES_BLOCK_SIZE];
    memset(key, 0, AES_BLOCK_SIZE);
    memcpy(key, aesKey.c_str(), AES_BLOCK_SIZE);
    if (AES_set_decrypt_key(key, AES_BLOCK_SIZE * 8, &aes) < 0)
        return false;

    unsigned char* decrypt_string = NULL;
    decrypt_string = (unsigned char*)calloc(inputBuf.size(), sizeof(unsigned char));
    if (decrypt_string == NULL)
        return false;

    unsigned char iv[AES_BLOCK_SIZE];
    memset(iv, 0, AES_BLOCK_SIZE);
    memcpy(iv, aesIv.c_str(), AES_BLOCK_SIZE);
    AES_cbc_encrypt((const unsigned char*)inputBuf.to_string().c_str(), decrypt_string, inputBuf.size(), &aes, iv, AES_DECRYPT);
    outputBuf.append((void *)decrypt_string, inputBuf.size());
    free(decrypt_string);
    return true;
}
