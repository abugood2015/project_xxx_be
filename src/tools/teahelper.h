#pragma once
#include <string>
#include <openssl/rand.h>

namespace tea
{
    enum ENUM_TEA_ACTION
    {
        ENUM_TEA_ENCRYPT = 0,
        ENUM_TEA_DECRYPT = 1
    };

    inline void __Encrypt(uint32_t* v, uint32_t*k, uint32_t cnt)
    {
        uint32_t v0 = v[0], v1 = v[1], sum = 0, i;  
        uint32_t delta = 0x9e3779b9;                   
        uint32_t k0 = k[0], k1 = k[1], k2 = k[2], k3 = k[3];  

        for (i = 0; i < cnt; i++)
        {                           
            sum += delta;
            v0 += ((v1<<4) + k0) ^ (v1 + sum) ^ ((v1>>5) + k1);
            v1 += ((v0<<4) + k2) ^ (v0 + sum) ^ ((v0>>5) + k3);
        }
        v[0] = v0; v[1] = v1;
    }
 
    inline void __Decrypt(uint32_t* v, uint32_t* k, uint32_t cnt)
    {    
        uint32_t v0 = v[0], v1 = v[1], sum = 0xC6EF3720, i;
        uint32_t delta = 0x9e3779b9;
        uint32_t k0 = k[0], k1 = k[1], k2 = k[2], k3 = k[3];    
    
        for (i = 0; i < cnt; i++) 
        {                              
            v1 -= ((v0<<4) + k2) ^ (v0 + sum) ^ ((v0>>5) + k3);
            v0 -= ((v1<<4) + k0) ^ (v1 + sum) ^ ((v1>>5) + k1);
            sum -= delta;                
        }
        v[0] = v0; v[1] = v1;
    }

    inline bool Crypt(const char *strIn, size_t strSize, const std::string &strKey, uint32_t nRound, ENUM_TEA_ACTION enAct, std::string &strOut)
    {
        if (strKey.size() < 16)
            return false;

        //padding to N * 8
        size_t nLen = strSize;
        if (nLen % 8 != 0)
        {
            nLen += (8 - nLen % 8);
        }

        char *szData = new char[nLen];
        memset(szData, 0, nLen);
        memcpy(szData, strIn, strSize);

        for (size_t i = 0; i < nLen; i += 8)
        {
            if (enAct == ENUM_TEA_ENCRYPT)
            {
                __Encrypt((uint32_t *)(szData + i), (uint32_t *) strKey.data(), nRound);
            }
            else
            {
                __Decrypt((uint32_t *)(szData + i), (uint32_t *) strKey.data(), nRound);
            }
        }

        strOut.assign(szData, nLen);
        delete [] szData;
        return true;
    }


    inline bool GenarateKey(std::string &strKey)
    {   
        char buf[16];
        if (!RAND_bytes((unsigned char *)buf, sizeof(buf)))
            return false;
        strKey.assign(buf, sizeof(buf));
        return true;
    }

    /*inline bool Encrypt(const std::string &strIn, const std::string &strKey, uint32_t nRound, std::string &strOut)
    {
        return Crypt(strIn, strKey, nRound, ENUM_TEA_ENCRYPT, strOut);
    }

  
    inline bool Decrypt(const std::string &strIn, const std::string &strKey, uint32_t nRound, std::string &strOut)
    {
        return Crypt(strIn, strKey, nRound, ENUM_TEA_DECRYPT, strOut);
    }*/

    inline bool Encrypt(const char *strIn, size_t strSize, const std::string &strKey, uint32_t nRound, std::string &strOut)
    {
        return Crypt(strIn, strSize, strKey, nRound, ENUM_TEA_ENCRYPT, strOut);
    }

    inline bool Decrypt(const char *strIn, size_t strSize, const std::string &strKey, uint32_t nRound, std::string &strOut)
    {
        return Crypt(strIn, strSize, strKey, nRound, ENUM_TEA_DECRYPT, strOut);
    }
}

