#ifndef _ENCODER_OUTPUTSTREAMER_H_
#define _ENCODER_OUTPUTSTREAMER_H_

#include <iostream>
#include <sstream>
#include <stdint.h>

namespace encoder
{

class EncoderStreamer
{

public:

    virtual ~EncoderStreamer() { }
    virtual size_t writeByte(uint8_t byte) = 0;
    virtual size_t writeWord(uint32_t word) = 0;
    virtual size_t writeLongWord(uint64_t word) = 0;
    virtual size_t writeBytes(const uint8_t *bytes, size_t size) = 0;
};


class OStringStreamer : public EncoderStreamer
{

public:

    OStringStreamer(std::ostringstream &os):os_(os) {}

    std::ostringstream& getRealStreamer() { return  os_; }

    size_t writeByte(uint8_t byte)
    {
        os_.put(byte);
        return 1;
    }

    size_t writeWord(uint32_t word)
    {
        os_.write(reinterpret_cast<char *>(&word), sizeof(word));
        return sizeof(uint32_t);
    }

    size_t writeLongWord(uint64_t word)
    {
        os_.write(reinterpret_cast<char *>(&word), sizeof(word));
        return sizeof(uint64_t);
    }

    size_t writeBytes(const uint8_t *bytes, size_t size)
    {
        os_.write(reinterpret_cast<const char *>(bytes), size);
        return size;
    }

private:

    std::ostringstream &os_;
};

} // namespace encoder

#endif
