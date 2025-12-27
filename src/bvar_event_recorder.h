#ifndef BVAREVENTRECORDER_H_
#define BVAREVENTRECORDER_H_

#include <bvar/bvar.h>

class BvarEventRecorder {
 public:
    BvarEventRecorder(const std::string& name)
        : _num_count(), _size_count(), _num_qpm(&_num_count, 60), _size_qpm(&_size_count, 60) {
        expose(name);
    }

    int expose(const std::string& name) {
        int res = _num_count.expose(name + "_num_count");
        if (res != 0) {
            return res;
        }
        res = _num_qpm.expose(name + "_num_qpm");
        if (res != 0) {
            return res;
        }
        res = _size_count.expose(name + "_size_count");
        if (res != 0) {
            return res;
        }
        res = _size_qpm.expose(name + "_size_qpm");
        if (res != 0) {
            return res;
        }

        return 0;
    }

    void addnum() { _num_count << 1; }

    void addsize(int size) { _size_count << size; }

    uint32_t getnumlastmin() { return _num_qpm.get_value(); }

    uint64_t getsizelastmin() { return _size_qpm.get_value(); }

 private:
    bvar::Adder<uint32_t> _num_count;
    bvar::Adder<uint64_t> _size_count;
    bvar::Window<bvar::Adder<uint32_t>> _num_qpm;
    bvar::Window<bvar::Adder<uint64_t>> _size_qpm;
};

#endif /* BVAREVENTRECORDER_H_ */
