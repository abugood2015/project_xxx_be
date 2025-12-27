#ifndef HTTP_FRONTEND_SERVICE_MILTIMERTHREAD_H_
#define HTTP_FRONTEND_SERVICE_MILTIMERTHREAD_H_

#include <time.h>
//#include <boost/thread/thread.hpp>
#include <boost/shared_ptr.hpp>
#include <boost/make_shared.hpp>
#include <butil/threading/simple_thread.h>
#include <bthread/bthread.h>
#include <bthread/condition_variable.h>

template<typename TClass>
class boostMilTimerThread : public butil::SimpleThread
{
public:
    boostMilTimerThread(const std::string& name_prefix) :
        butil::SimpleThread(name_prefix), _ptr(NULL), _interval(0), _delay(0), _lastMils(0), _stop(false){
        bthread_mutex_init(&_mutex, NULL);
    }

    typedef void (TClass::*TMethod)();
    void init(TClass* ptr, TMethod func, int interval, int delay = 1)
    {
        _ptr = ptr;
        _func = func;
        _interval = interval;
        _delay = delay;
        _lastMils = getMils();
    }

    void stop() {
        _stop = true;
        _cond.notify_one();
    }

protected:
    virtual void Run()
    {
        usleep(_delay);
        bool timeout = true;
        while(!_stop)
        {
            if (timeout) {
                (_ptr->*_func)();
                timeout = false;
            }
            unsigned long curMils = getMils();
            int diff = _interval - (curMils-_lastMils);
            if (diff > 0)
            {
                std::unique_lock<bthread_mutex_t> lck(_mutex);
                int rc = _cond.wait_for(lck, diff * 1000L);
                if (rc == ETIMEDOUT) {
                    timeout = true;
                    _lastMils = curMils + diff;
                }
            }
            else{
                timeout = true;
                _lastMils = curMils;
            }

        }
    }

private:
    unsigned long getMils()
    {
        struct timeval stv;
        gettimeofday(&stv, NULL);
        return stv.tv_sec * 1000 + stv.tv_usec/1000;
    }

private:
    TClass*  _ptr;
    TMethod  _func;
    int _interval;
    int _delay;
    unsigned long _lastMils;
    bool _stop;
    bthread::ConditionVariable _cond;
    bthread_mutex_t _mutex;
};



#endif /* HTTP_FRONTEND_SERVICE_MILTIMERTHREAD_H_ */
