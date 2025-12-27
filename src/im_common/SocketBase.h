// SocketBase.h: interface for the SocketBase class.
//
//======================================================================================
#ifndef _SOCKET_BASE_
#define _SOCKET_BASE_
//======================================================================================
#include "comm.h"
#include "SocketHandler.h"
#include "protocol.h"
//======================================================================================
class SocketBase
{
public:
    SocketBase():m_iSocket(-1),m_pParam(NULL),m_pHandler(NULL), m_iTimeout(0), m_bEnanbe(true), m_connId(0){};
    SocketBase(uint8 type):m_iSocketType(type),m_iSocket(-1),m_pParam(NULL),m_pHandler(NULL), m_iTimeout(0), m_bEnanbe(true){};
  virtual ~SocketBase(){m_ip = -1; m_iPort = -1; m_iSocketType = -1; m_iSocket = -1; m_pParam = NULL; m_pHandler = NULL;};

public:
    virtual void CloseTimeout(time_t tNow) = 0;
    virtual int onReadSocket() = 0;
    virtual int onWriteSocket() = 0;
    virtual void onError() = 0;
    virtual void CloseSocket() = 0;
    virtual int SendBin(uint32 ip, uint16 port, Marshallable& pPkg, uint32 uri) = 0;
  virtual int SendBin(uint32 ip, uint16 port, const char* data, uint32 len) = 0;
  virtual void setTimeout(uint32_t interval) = 0;

  void  setConnId(uint64_t id) {  m_connId = id; }
  uint64_t getConnId() {    return m_connId; }
public:    
    uint32 m_ip;
    uint16 m_iPort;
    uint8 m_iSocketType;    // 0:udp,1:tcp

    int m_iSocket;
    void *m_pParam;
    SocketHandler *m_pHandler;    
  uint32 m_iTimeout;
  bool m_bEnanbe;
  string m_objectName;
  uint64_t m_connId;
};
//======================================================================================
class WrapForwardBuffer 
{
public:
  WrapForwardBuffer(const char * data, size_t size) :
      m_data(data), m_size(size), m_pos(0) {}
public:

  const char * data() { return m_data + m_pos; }
  size_t size() { return m_size - m_pos; }

  void erase(size_t n) { m_pos += n; assert(m_pos <= m_size); }
  bool empty() const { return m_size == m_pos; }
  size_t offset() const { return m_pos; }

private:
  const char * m_data;
  size_t m_size;
  size_t m_pos;
};
//======================================================================================
#endif







