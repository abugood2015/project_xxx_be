/* -*- mode: c++; tab-width: 4; c-basic-offset: 4; indent-tabs-mode: nil; -*- */

#ifndef _SIGNALHELPER_H_
#define _SIGNALHELPER_H_

#include <signal.h>

typedef void sig_func_t (int);

sig_func_t *
mysignal(int signo, sig_func_t *func);

#endif /* _SIGNALHELPER_H_ */
