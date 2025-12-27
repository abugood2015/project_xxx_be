#include "zigzag.h"

namespace encoder
{

uint64_t encodeZigzag64(int64_t input)
{
    return ((input << 1) ^ (input >> 63));
}

int64_t decodeZigzag64(uint64_t input)
{
    return ((input >> 1) ^ -(input & 1));
}

uint32_t encodeZigzag32(int32_t input)
{
    return ((input << 1) ^ (input >> 31));
}

int32_t decodeZigzag32(uint32_t input)
{
    return ((input >> 1) ^ -(input & 1));
}

size_t encodeInt64(int64_t input, boost::array<uint8_t, 10> &output)
{
    // get the zigzag encoding
    uint64_t val = encodeZigzag64(input);

    // put values in an array of bytes with variable length encoding
    const int mask  = 0x7F;
    output[0] = val & mask;
    size_t bytesOut = 1;
    while( val >>=7 )
    {
        output[bytesOut-1] |= 0x80;
        output[bytesOut++] = (val & mask);
    }

    return bytesOut;
}

size_t encodeInt32(int32_t input, boost::array<uint8_t, 5> &output)
{
    // get the zigzag encoding
    uint32_t val = encodeZigzag32(input);

    // put values in an array of bytes with variable length encoding
    const int mask  = 0x7F;
    output[0] = val & mask;
    size_t bytesOut = 1;
    while( val >>=7 )
    {
        output[bytesOut-1] |= 0x80;
        output[bytesOut++] = (val & mask);
    }

    return bytesOut;
}

} // namespace encoder
