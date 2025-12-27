#ifndef _ENCODER_ENCODING_H_
#define _ENCODER_ENCODING_H_

#include <stdint.h>
#include <boost/array.hpp>

namespace encoder
{

uint64_t encodeZigzag64(int64_t input);
int64_t  decodeZigzag64(uint64_t input);

uint32_t encodeZigzag32(int32_t input);
int32_t  decodeZigzag32(uint32_t input);

// zz encoding, int32_t may be use max 5 bytes to save.
size_t encodeInt32(int32_t input, boost::array<uint8_t, 5> &output);

// zz encoding, int64_t may be use max 10 bytes to save.
size_t encodeInt64(int64_t input, boost::array<uint8_t, 10> &output);

}

#endif
