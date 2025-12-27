

#ifndef _SOCKET_HANDLER_HEADER_
#define _SOCKET_HANDLER_HEADER_

#include "comm.h"


class SocketBase;

class SocketHandler
{
public:
    virtual int SocketRead(SocketBase*) = 0;
    virtual int SocketWrite(SocketBase*) =0; //only for list socket;
  virtual int onDataRecv(const char*, int, SocketBase*) = 0;
  virtual int onClose(SocketBase*) = 0;
  virtual void onConnected(SocketBase*) = 0;
  //virtual int onConnected() = 0;
};


#endif



