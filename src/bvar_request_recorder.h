#ifndef SRC_BVAR_REQUEST_RECORDER_H_
#define SRC_BVAR_REQUEST_RECORDER_H_

#include <bvar/bvar.h>

class BvarRequestRecorder {
 public:
    BvarRequestRecorder()
        : _request_succ_count()
        , _request_fail_count()
        , _request_succ_qpm(&_request_succ_count, 60)
        , _request_fail_qpm(&_request_fail_count, 60) {}

    bool Init(const std::string& name) { return Expose(name); }

    bool Expose(const std::string& name) {
        if (_request_succ_count.expose(name + "_request_succ_count") != 0) return false;
        if (_request_succ_qpm.expose(name + "_request_succ_qpm") != 0) return false;

        if (_request_fail_count.expose(name + "_request_fail_count") != 0) return false;
        if (_request_fail_qpm.expose(name + "_request_fail_qpm") != 0) return false;

        return true;
    }

    void AddRequestSucc() { _request_succ_count << 1; }

    void AddRequestFail() { _request_fail_count << 1; }

    int GetRequestSuccLastMin() { return _request_succ_qpm.get_value(); }

    int GetRequestFailLastMin() { return _request_fail_qpm.get_value(); }

 private:
    bvar::Adder<int> _request_succ_count;
    bvar::Adder<int> _request_fail_count;
    bvar::Window<bvar::Adder<int>> _request_succ_qpm;
    bvar::Window<bvar::Adder<int>> _request_fail_qpm;
};

#endif /* SRC_BVAR_REQUEST_RECORDER_H_ */
