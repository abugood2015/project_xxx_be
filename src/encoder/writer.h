#ifndef _ENCODER_WRITER_H_
#define _ENCODER_WRITER_H_

#include <boost/noncopyable.hpp>
#include "encoder_streamer.h"
#include "zigzag.h"

namespace encoder
{

struct Null {};

class Writer : private boost::noncopyable
{

public:

    explicit Writer(EncoderStreamer &out) : out_(out) {}
    EncoderStreamer& getStreamer() { return  out_; }

    void writeValue(const Null &) {}

    void writeValue(bool val)
    {
        int8_t byte = (val != 0);
        out_.writeByte(byte);
    }

    void writeValue(int32_t val)
    {
        boost::array<uint8_t, 5> bytes;
        size_t size = encodeInt32(val, bytes);
        out_.writeBytes(bytes.data(), size);
    }

    void writeValue(int64_t val)
    {
        boost::array<uint8_t, 10> bytes;
        size_t size = encodeInt64(val, bytes);
        out_.writeBytes(bytes.data(), size);
    }

    void writeValue(float val)
    {
        union
        {
            float f;
            int32_t i;
        } v;

        v.f = val;
        out_.writeWord(v.i);
    }

    void writeValue(double val)
    {
        union
        {
            double d;
            int64_t i;
        } v;

        v.d = val;
        out_.writeLongWord(v.i);
    }

    void writeValue(const std::string &val)
    {
        writeBytes(reinterpret_cast<const uint8_t *>(val.c_str()), val.size());
    }

    void writeBytes(const uint8_t *val, size_t size)
    {
        this->writeValue(static_cast<int64_t>(size));
        out_.writeBytes(val, size);
    }

    template <size_t N>
    void writeFixed(const uint8_t (&val)[N])
    {
        out_.writeBytes(val, N);
    }

    template <size_t N>
    void writeFixed(const boost::array<uint8_t, N> &val)
    {
        out_.writeBytes(val.data(), val.size());
    }

    void writeRecord() {}

    void writeArrayBlock(int64_t size)
    {
        this->writeValue(static_cast<int64_t>(size));
    }

    void writeArrayEnd()
    {
        out_.writeByte(0);
    }

    void writeMapBlock(int64_t size)
    {
        this->writeValue(static_cast<int64_t>(size));
    }

    void writeMapEnd()
    {
        out_.writeByte(0);
    }

    void writeUnion(int64_t choice)
    {
        this->writeValue(static_cast<int64_t>(choice));
    }

    void writeEnum(int64_t choice)
    {
        this->writeValue(static_cast<int64_t>(choice));
    }

private:

    EncoderStreamer &out_;

};

}

#endif
