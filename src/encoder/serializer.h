#ifndef _ENCODER_SERIALIZER_H_
#define _ENCODER_SERIALIZER_H_

#include <boost/noncopyable.hpp>
#include "writer.h"

namespace encoder
{

template<class Writer>
class Serializer : private boost::noncopyable
{

public:

    explicit Serializer(EncoderStreamer &out) : writer_(out) {}
    Writer& getWriter() { return writer_; }

    void writeNull()
    {
        writer_.writeValue(Null());
    }

    void writeBool(bool val)
    {
        writer_.writeValue(val);
    }

    void writeInt(int32_t val)
    {
        writer_.writeValue(val);
    }

    void writeLong(int64_t val)
    {
        writer_.writeValue(val);
    }

    void writeFloat(float val)
    {
        writer_.writeValue(val);
    }

    void writeDouble(double val)
    {
        writer_.writeValue(val);
    }

    void writeBytes(const uint8_t *val, size_t size)
    {
        writer_.writeBytes(val);
    }

    template <size_t N>
    void writeFixed(const uint8_t (&val)[N])
    {
        writer_.writeFixed(val);
    }

    template <size_t N>
    void writeFixed(const boost::array<uint8_t, N> &val)
    {
        writer_.writeFixed(val);
    }

    void writeString(const std::string &val)
    {
        writer_.writeValue(val);
    }

    void writeRecord()
    {
        writer_.writeRecord();
    }

    void writeArrayBlock(int64_t size)
    {
        writer_.writeArrayBlock(size);
    }

    void writeArrayEnd()
    {
        writer_.writeArrayEnd();
    }

    void writeMapBlock(int64_t size)
    {
        writer_.writeMapBlock(size);
    }

    void writeMapEnd()
    {
        writer_.writeMapEnd();
    }

    void writeUnion(int64_t choice)
    {
        writer_.writeUnion(choice);
    }

    void writeEnum(int64_t choice)
    {
        writer_.writeEnum(choice);
    }

private:

    Writer writer_;

};

} // namespace encoder

#endif
