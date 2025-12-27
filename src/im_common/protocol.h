//======================================================================================
#ifndef _PROTOCOL_HEADER_
#define _PROTOCOL_HEADER_
//======================================================================================
#include "comm.h"
#include "packet.h"
#include "const.h"
#include "zip_tpl.h"

enum LinkStat
{
  BROKEN = 0,
  DIRECT = 1,
  MSC_ROUTE = 2,
};

namespace core{
  struct IpType2{
    uint32_t ip;
    uint32_t types;
    bool operator == (const IpType2 &r) const{
      return ip == r.ip;
    }
  };
  struct IPacketBase{
    virtual ~IPacketBase(){}
  };

  struct RouterBase: public Marshallable, public IPacketBase{
    std::string from;
    uint8_t ttl;
    uint32_t ruri;
    uint16_t resCode;
    std::string load;
    RouterBase():ttl(2), resCode(RES_SUCCESS){}

    virtual void marshal(Pack &pk) const{
      pk.push_uint8(ttl);
      pk << from << ruri << resCode;
      pk.push_varstr32(load.data(), load.size());

    }

    virtual void unmarshal(const Unpack &up){
      ttl = up.pop_uint8();
      up >> from >> ruri >> resCode;
      load = up.pop_varstr32();
    }

    void packLoad(const Marshallable &obj){
      PackBuffer pb;
      Pack pk(pb);
      pk << obj;
      load.assign(pk.data(), pk.size());
    }

    //add by kdjie, 2009.12.16
    void packLoad(const std::string &str)
    {
      load.assign(str.data(), str.size());
    }
    //add end

  };
}//namespace core


namespace router{

  struct PRouter: public core::RouterBase{
    enum {uri = 1 << 8 | protocol::ROUTE_SVID};
    std::string to;

    virtual void marshal(Pack &pk) const{
      core::RouterBase::marshal(pk);
      pk << to;
    }
    virtual void unmarshal(const Unpack &up){
      core::RouterBase::unmarshal(up);
      up >> to;
    }

  };
  struct PServerIdRouter: public core::RouterBase{
    enum {uri = 130 << 8 | protocol::ROUTE_SVID};
    uint32_t serverId;

    virtual void marshal(Pack &pk) const{
      core::RouterBase::marshal(pk);
      pk << serverId;
    }
    virtual void unmarshal(const Unpack &up){
      core::RouterBase::unmarshal(up);
      up >> serverId;
    }

  };
}//namespace router

namespace sdaemon{
  enum ServerStatus
  {
    INITIAL,
    WAITING,
    READY,
    RUNNING,
  };

  struct IpTypeMar: public Marshallable, public core::IpType2 
  {
    IpTypeMar(){ip = 0; types = 0;}
    IpTypeMar(const IpType2 & p){
      this->ip = p.ip;
      this->types = p.types;
    }

    virtual void marshal(Pack &pk) const {
      pk << ip << types;
    }
    virtual void unmarshal(const Unpack &up) {
      up >> ip >> types;
    }
  };
  struct FavorStr3 : public Marshallable {
    std::string name;
    uint16_t port;
    uint32_t serverId;
    uint32_t            groupId;        //id
    std::vector<IpTypeMar> ips;
    std::map<std::string, std::string> props;
    bool operator == (const FavorStr3 &right) const{
      return (name == right.name && port == right.port 
        && serverId == right.serverId && groupId == right.groupId && ips.size() == right.ips.size());
    }

    virtual void marshal(Pack &pk) const {
      pk << name << serverId << port << groupId;
      marshal_container(pk, ips);
      marshal_container(pk, props);
    }
    virtual void unmarshal(const Unpack &up) {
      up >> name >> serverId >> port >> groupId;
      ips.clear();
      props.clear();
      unmarshal_container(up, std::back_inserter(ips));
      unmarshal_container(up, std::inserter(props, props.begin()));
    }
  };
  struct FavorStrSV : public Marshallable {
    std::string sstr;
    uint32_t dip;
    uint32_t wip;
    uint16_t port;
    uint32_t serverId;

    uint32_t            groupId;        // 组id
    ServerStatus serverStatus;
    bool operator == (const FavorStrSV &right) const{
      return (sstr == right.sstr && dip == right.dip 
        && wip == right.wip && port == right.port 
        && serverId == right.serverId && groupId == right.groupId
        && serverStatus == right.serverStatus);
    }
    virtual void marshal(Pack &pk) const {
      pk << sstr;
      pk.push_uint32(dip).push_uint32(wip);
      pk << serverId << port;
      pk << groupId;
      pk.push_uint32(serverStatus);
    }
    virtual void unmarshal(const Unpack &up) {
      up >> sstr;
      dip = up.pop_uint32();
      wip = up.pop_uint32();
      up >> serverId >> port;
      up >> groupId;
      serverStatus = (ServerStatus)up.pop_uint32();
    }
  };
  struct PRegisterFavor3: public Voidmable{
    enum {uri = 42 << 8 | protocol::DAEMON_SVID};
  };
  struct PRegisterFavor3Res: public Marshallable{/*the same as PRegFavRecStrResSV, for register*/
    enum {uri = 43 << 8 | protocol::DAEMON_SVID};
    std::vector<FavorStr3> favours;     
    virtual void marshal(Pack &pk) const {
      marshal_container(pk, favours);
    }
    virtual void unmarshal(const Unpack &up) {
      favours.clear();
      unmarshal_container(up, std::back_inserter(favours));
    }
  };

  struct PRegister3 : public Marshallable {
    enum {uri = 36 << 8 | protocol::DAEMON_SVID};
    std::string sstr;
    uint32_t regGroupId;
    uint16_t port;
    std::map<std::string, std::string> props;
    virtual void marshal(Pack &pk) const {
      pk << sstr << regGroupId << port;
      marshal_container(pk, props);
    }
    virtual void unmarshal(const Unpack &up) {
      up >> sstr >> regGroupId >> port;
      props.clear();
      unmarshal_container(up, std::inserter(props, props.begin()));
    }
  };

  struct PRegisterServerRes3 : public Marshallable {
    enum {uri = 37 << 8 | protocol::DAEMON_SVID};
    uint32_t serverId;
    std::vector<IpTypeMar> yourIps;
    string uuid;
    std::vector<FavorStr3> favors;
    virtual void marshal(Pack &pk) const {
      pk << serverId << uuid;
      marshal_container(pk, yourIps);
      marshal_container(pk, favors);
    }
    virtual void unmarshal(const Unpack &up) {
      up >> serverId;
      up >> uuid;
      yourIps.clear();
      favors.clear();
      unmarshal_container(up, std::back_inserter(yourIps));
      unmarshal_container(up, std::inserter(favors, favors.begin()));
    }
  };
  struct PServerStartSV : public Marshallable {
    enum {uri = 24 << 8 | protocol::DAEMON_SVID};
    uint32_t serverId;
    uint16_t port;
    ServerStatus srvRegStatus;        /*server*/

    virtual void marshal(Pack &pk) const {
      pk << serverId << port;
      pk.push_uint32(srvRegStatus);    
    }
    virtual void unmarshal(const Unpack &up) {
      up >> serverId >> port;
      srvRegStatus = (ServerStatus)up.pop_uint32();
    }
  };    

  struct PServerAdd3 : public FavorStr3{
    enum {uri = 38 << 8 | protocol::DAEMON_SVID};
  };
  struct PServerRemove2 : public Marshallable {
    enum {uri = 33 << 8 | protocol::DAEMON_SVID};

    uint32_t serverId;

    virtual void marshal(Pack &pk) const {
      pk << serverId;
    }
    virtual void unmarshal(const Unpack &up) {
      up >> serverId;
    }
  };

  struct PServerPing2: public Marshallable{
    enum {uri = 32 << 8 | protocol::DAEMON_SVID};
    uint32_t serverId;
    virtual void marshal(Pack &pk) const {
      pk << serverId;
    }
    virtual void unmarshal(const Unpack &up) {
      up >> serverId;
    }
  };

  struct PServerPing2Res: public Marshallable{
    enum {uri = 32 << 8 | protocol::DAEMON_SVID};
    uint32_t serverId;
    bool isRecord;

    virtual void marshal(Pack &pk) const {
      pk << serverId;
      pk.push_uint8(isRecord);
    }
    virtual void unmarshal(const Unpack &up) {
      up >> serverId;
      isRecord = (up.pop_uint8() != 0);
    }
  };

  struct PServerRecover3: public Marshallable{
    enum {uri = 35 << 8 | protocol::DAEMON_SVID};
    uint32_t        serverId;
    uint16_t        port;
    std::string        name;
    string        uuid;
    uint32_t        groupId;        // 
    uint32_t        seq;            //
    std::map<std::string, std::string> props;

    virtual void marshal(Pack &pk) const {
      pk << serverId << port << name << uuid << groupId << seq;
      marshal_container(pk, props);
    }
    virtual void unmarshal(const Unpack &up) {
      up >> serverId >> port >> name >> uuid >> groupId >> seq;
      props.clear();
      unmarshal_container(up, std::inserter(props, props.begin()));
    }
  };
  struct PRecoverRes3: public Marshallable{
    enum {uri = 39 << 8 | protocol::DAEMON_SVID};
    std::vector<FavorStr3> favours;     
    virtual void marshal(Pack &pk) const {
      marshal_container(pk, favours);
    }
    virtual void unmarshal(const Unpack &up) {
      favours.clear();
      unmarshal_container(up, std::back_inserter(favours));
    }
  };

  struct PAllowIps: public Marshallable{
    enum {uri = 20 << 8 | protocol::DAEMON_SVID};
    std::vector<uint32_t> allowIps;
    virtual void marshal(Pack &pk) const {
      marshal_container(pk, allowIps);
    }
    virtual void unmarshal(const Unpack &up) {
      allowIps.clear();
      unmarshal_container(up, std::back_inserter(allowIps));
    }
  };
} //namespace sdaemon


//======================================================================================
// Session向SessionDaemon注册
struct PRegisterSrv: public Marshallable{
  enum{uri = (185 << 8 | protocol::SESSION_SVID)};
  uint16_t port[4];  // Session服务端口
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &p) const {
    for(int i=0;i<4;i++)p<<port[i];
    p << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &up) {
    for(int i=0;i<4;i++)up>>port[i];
    up >> reserver1 >> reserver2;
  }
};

//======================================================================================
struct PRegisterSrvRes : public Marshallable
{
  enum{uri = (186 << 8 | protocol::SESSION_SVID)};
  uint32_t ctlIp;  // Session电信Ip
  uint32_t cncIp;  // Session网通Ip
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &pak) const {
    pak << ctlIp << cncIp << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> ctlIp >> cncIp >> reserver1 >> reserver2;
  }
};

//======================================================================================
struct ChannelInfo : public Marshallable {
  uint32_t sid;
  uint32_t ctlUsers;
  uint32_t cncUsers;
  uint32_t reserver1;
  uint32_t reserver2;
  ChannelInfo():sid(0), ctlUsers(0), cncUsers(0)
    , reserver1(0), reserver2(0) {}
  virtual void marshal(Pack &pak) const {
    pak << sid << ctlUsers << cncUsers << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> sid >> ctlUsers >> cncUsers >> reserver1 >> reserver2;
  }
};

struct ChannelInfo2 : public Marshallable {
  uint32_t sid;
  uint32_t pcNum;
  uint32_t ipNum;
  std::map<ISPType, uint32_t> ispUsers;
  uint32_t reserver1;
  uint32_t reserver2;
  ChannelInfo2():sid(0), reserver1(0), reserver2(0) {}
  virtual void marshal(Pack &pak) const {
    pak << sid << pcNum << ipNum << reserver1 << reserver2;
    pak.push_uint8(ispUsers.size());
    for(std::map<ISPType, uint32_t>::const_iterator it = ispUsers.begin();it != ispUsers.end();++it)
    {
      pak.push_uint8(uint8_t(it->first));
      pak.push_uint32(it->second);
    }
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> sid >> pcNum >> ipNum >> reserver1 >> reserver2;
    for(uint32_t i = pak.pop_uint8();i > 0;--i)
    {
      ISPType isp = ISPType(pak.pop_uint8());
      ispUsers[isp] = pak.pop_uint32();
    }
  }
};

//======================================================================================
// SessionDaemon Ping包
struct PSessDaemonPing : public Marshallable
{
  enum{uri = (187 << 8 | protocol::SESSION_SVID)};
  std::vector<ChannelInfo> sinfos;
  virtual void marshal(Pack &pak) const {
    marshal_container(pak, sinfos);;
  }
  virtual void unmarshal(const Unpack &pak) {
    unmarshal_container(pak, std::back_inserter(sinfos));
  }
};

//======================================================================================
struct PSessDaemonPingRes : public Marshallable
{
  enum{uri = (188 << 8 | protocol::SESSION_SVID)};
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &pak) const {
    pak << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> reserver1 >> reserver2;
  }
};

//======================================================================================
// 前端向SessionDaemon注册
struct PSubscribeSrv : public Marshallable
{
  enum{uri = (189 << 8 | protocol::SESSION_SVID)};
  uint32_t reserver1;
  uint32_t sessGrpId;
  virtual void marshal(Pack &pak) const {
    pak << reserver1 << sessGrpId;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> reserver1 >> sessGrpId;
  }
};

//======================================================================================
struct PRequireProxyRes : public Marshallable
{
  enum{uri = (192 << 8 | protocol::SESSION_SVID)};
  uint32_t count;   // 通知前端数
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &pak) const {
    pak << count << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> count >> reserver1 >> reserver2;
  }
};

//======================================================================================
// SessionDaemon通知前端
struct PSessionRequire : public Marshallable
{
  enum{uri = (193 << 8 | protocol::SESSION_SVID)};
  uint8_t netType;  // Session网络类型
  uint32_t ip;      // 前端IP
  uint16_t port[4]; // 端口
  uint32_t reserver1;
  uint32_t serviceType;
  virtual void marshal(Pack &pak) const {
    pak.push_uint8(netType);
    pak << ip;
    for(int i=0;i<4;i++) pak << port[i];
    pak << reserver1 << serviceType;
  }
  virtual void unmarshal(const Unpack &pak) {
    netType = pak.pop_uint8();
    pak >> ip;
    for(int i=0;i<4;i++) pak >> port[i];
    pak >> reserver1 >> serviceType;
  }
};

//======================================================================================
// SessionDaemon Ping包
struct PProxyDaemonPing : public Marshallable
{
  enum{uri = (194 << 8 | protocol::SESSION_SVID)};
  uint8_t status; // 0 - IDLE, 1 - STANDBY, 2 - BUSY
  uint32_t users;
  uint32_t sessionIp;
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &pak) const {
    pak.push_uint8(status);
    pak << users << sessionIp << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &pak) {
    status = pak.pop_uint8();
    pak >> users >> sessionIp >> reserver1 >> reserver2;
  }
};

//======================================================================================
struct PProxyDaemonPingRes : public Marshallable
{
  enum{uri = (195 << 8 | protocol::SESSION_SVID)};
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &pak) const {
    pak << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> reserver1 >> reserver2;
  }
};

//======================================================================================
struct PSubscribeSrvRes : public Marshallable
{
  enum{uri = (196 << 8 | protocol::SESSION_SVID)};
  uint32_t ctlIp;  // 前端电信Ip
  uint32_t cncIp;  // 前端网通Ip
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &pak) const {
    pak << ctlIp << cncIp << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> ctlIp >> cncIp >> reserver1 >> reserver2;
  }
};

//======================================================================================
// Session向SessionProxy请求前端
struct PRequireProxy : public Marshallable
{
  enum{uri = (197 << 8 | protocol::SESSION_SVID)};
  uint8_t netType;  // 请求的前端网络类型
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &pak) const {
    pak.push_uint8(netType);
    pak << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &pak) {
    netType = pak.pop_uint8();
    pak >> reserver1 >> reserver2;
  }
};
// Session向AppDaemon请求前端,分区版本
struct PRequireProxy2 : public Marshallable
{
  enum{uri = (4020 << 8 | protocol::SESSION_SVID)};
  uint32_t areaType;  // 请求的前端网络分区类型
  uint32_t proxyType;
  uint32_t reserver1;
  virtual void marshal(Pack &pak) const {
    pak << areaType << proxyType << reserver1;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> areaType >> proxyType >> reserver1;
  }
};
//======================================================================================
// 丢包测试packet loss test

struct PPLTPingRes: public Voidmable
{
  enum{uri = (601 << 8 | protocol::SESSION_SVID)};
};

struct PPLTHostReg: public Marshallable
{
  enum{uri = (602 << 8 | protocol::SESSION_SVID)};
  uint32_t groupid;
  uint32_t ip;
  uint16_t udpPort;
  virtual void marshal(Pack& pk) const
  {
    pk << groupid << ip << udpPort;
  }
  virtual void unmarshal(const Unpack& up)
  {
    up >> groupid >> ip >> udpPort;
  }
};

struct PLTHost: public Marshallable
{
  uint32_t groupid;
  uint32_t dip;
  uint32_t wip;
  uint16_t udpPort;
  virtual void marshal(Pack& pk) const
  {
    pk << groupid << dip << wip << udpPort;
  }
  virtual void unmarshal(const Unpack& up)
  {
    up >> groupid >> dip >> wip >> udpPort;
  }
};

struct PLTHost2: public Marshallable
{
  uint32_t groupid;
  uint32_t dip;
  uint32_t wip;
  uint16_t udpPort;

  PLTHost2(): groupid(0),dip(0),wip(0),udpPort(0) {};

  virtual void marshal(Pack& pk) const
  {
    pk << groupid << dip << wip << udpPort;
  }
  virtual void unmarshal(const Unpack& up)
  {
    up >> groupid >> dip >> wip >> udpPort;
  }
};

struct PPLTHostList: public Marshallable
{
  enum{uri = (603 << 8 | protocol::SESSION_SVID)};
  std::vector<PLTHost> pltHosts;
  virtual void marshal(Pack& pk) const
  {
    marshal_container(pk, pltHosts);
  }
  virtual void unmarshal(const Unpack& up)
  {
    unmarshal_container(up, std::back_inserter(pltHosts));
  }
};

struct PDropPLTHost: public PPLTHostList
{
  enum{uri = (604 << 8 | protocol::SESSION_SVID)};
};
//======================================================================================
struct PPLTPing2 : public Marshallable
{
  enum{uri = (610 << 8 | protocol::SESSION_SVID)};
  std::vector<uint32_t> groups;
  std::vector<uint16_t> loss;
  std::vector<uint16_t> rtt;

  virtual void marshal(Pack &pk) const
  {
    marshal_container(pk, groups);
    marshal_container(pk, loss);
    marshal_container(pk, rtt);
  }

  virtual void unmarshal( const Unpack & up )
  {
    unmarshal_container(up, std::back_inserter(groups));
    unmarshal_container(up, std::back_inserter(loss));
    unmarshal_container(up, std::back_inserter(rtt));
  }
};

struct PPLTHostRegRes: public Marshallable
{
  enum{uri = (622 << 8 | protocol::SESSION_SVID)};
  uint16_t isp; // 1 - 电信; 2 - 网通; 3 -  双线
  uint32_t groupId;

  PPLTHostRegRes(): isp(0) {};

  virtual void marshal(Pack& pk) const
  {
    pk << isp << groupId;
  }
  virtual void unmarshal(const Unpack& up)
  {
    up >> isp >> groupId;
  }
};

struct PPLTHostList2: public Marshallable
{
  enum{uri = (623 << 8 | protocol::SESSION_SVID)};
  std::vector<PLTHost2> pltHosts;
  virtual void marshal(Pack& pk) const
  {
    marshal_container(pk, pltHosts);
  }
  virtual void unmarshal(const Unpack& up)
  {
    unmarshal_container(up, std::back_inserter(pltHosts));
  }
};

//======================================================================================
enum ExceptionReason
{
  SYN_ATTACK_FOUND = 1,
  DOS_ATTACK_FOUND = 2,
  CPU_OVERLOAD = 4,
  MEM_OVERLOAD = 8,
};

struct HostTraffic: public Marshallable
{
  uint32_t host;
  uint32_t traffic;
  virtual void marshal( Pack &pk ) const
  {
    pk << host << traffic;
  }
  virtual void unmarshal( const Unpack &up )
  {
    up >> host >> traffic;
  }
};

struct PTrafficInfo: public Marshallable
{
  enum{ uri = (502 << 8 | protocol::SESSION_SVID ) };
  uint16_t reason;// 1 = overload | 0 = normal
  std::vector<HostTraffic> ht;
  virtual void marshal( Pack &pk ) const
  {
    pk << reason;
    marshal_container( pk, ht );
  }
  virtual void unmarshal( const Unpack& up )
  {
    up >> reason;
    unmarshal_container( up, std::back_inserter(ht) );
  }
};

// attack checking ping
/*struct PTcpAtcPing: public Voidmable
{
    enum{ uri = (202 << 8 | protocol::SESSION_SVID ) };
};

struct PTcpAtcPingRes: public Voidmable
{
    enum{ uri = (203 << 8 | protocol::SESSION_SVID ) };
};*/

struct PProxyException: public Marshallable
{
  enum{ uri = (502 << 8 | protocol::SESSION_SVID ) };
  ExceptionReason reason;
  uint32_t proxy_id;
  virtual void marshal( Pack& pk ) const
  {
    pk.push_uint16( reason );
    pk << proxy_id;
  }
  virtual void unmarshal( const Unpack& up )
  {
    reason = (ExceptionReason)up.pop_uint16();
    up >> proxy_id;
  }
};

struct PProxyRecover: public Marshallable
{
  enum{ uri = (503 << 8 | protocol::SESSION_SVID ) };
  ExceptionReason reason;
  uint32_t proxy_id;
  virtual void marshal( Pack& pk ) const
  {
    pk.push_uint16( reason );
    pk << proxy_id;
  }
  virtual void unmarshal( const Unpack& up )
  {
    reason = (ExceptionReason)up.pop_uint16();
    up >> proxy_id;
  }
};

struct PProxyDaemonPing2: public PProxyDaemonPing
{
  enum{ uri = (504 << 8 | protocol::SESSION_SVID ) };
  uint32_t proxy_id;
  virtual void marshal( Pack &pk ) const
  {
    PProxyDaemonPing::marshal( pk );
    pk << proxy_id;
  }
  virtual void unmarshal( const Unpack& up )
  {
    PProxyDaemonPing::unmarshal( up );
    up >> proxy_id;
  }
};

struct PProxyException2: public Marshallable
{
  enum{ uri = (505 << 8 | protocol::SESSION_SVID ) };
  ExceptionReason reason;
  uint64_t proxy_id;
  virtual void marshal( Pack& pk ) const
  {
    pk.push_uint16( reason );
    pk << proxy_id;
  }
  virtual void unmarshal( const Unpack& up )
  {
    reason = (ExceptionReason)up.pop_uint16();
    up >> proxy_id;
  }
};

struct PProxyRecover2: public Marshallable
{
  enum{ uri = (506 << 8 | protocol::SESSION_SVID ) };
  ExceptionReason reason;
  uint64_t proxy_id;
  virtual void marshal( Pack& pk ) const
  {
    pk.push_uint16( reason );
    pk << proxy_id;
  }
  virtual void unmarshal( const Unpack& up )
  {
    reason = (ExceptionReason)up.pop_uint16();
    up >> proxy_id;
  }
};

struct PProxyDaemonPing3: public PProxyDaemonPing
{
  enum{ uri = (507 << 8 | protocol::SESSION_SVID ) };
  uint64_t proxy_id;
  virtual void marshal( Pack &pk ) const
  {
    PProxyDaemonPing::marshal( pk );
    pk << proxy_id;
  }
  virtual void unmarshal( const Unpack& up )
  {
    PProxyDaemonPing::unmarshal( up );
    up >> proxy_id;
  }
};

//======================================================================================
struct DaemonPingProxyInfo : public Marshallable {

  uint64_t peerProxyId;
  uint32_t proxyType;
  uint32_t lossRate;
  uint32_t Packet;
  uint32_t relayPacket;
  uint32_t reserver1;
  uint32_t reserver2;
  DaemonPingProxyInfo():peerProxyId(0), proxyType(0), lossRate(0), Packet(0)
    , reserver1(0), reserver2(0) {}
  virtual void marshal(Pack &pak) const {
    pak << peerProxyId << proxyType << lossRate << Packet << relayPacket << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> peerProxyId >> proxyType >> lossRate >> Packet >> relayPacket >> reserver1 >> reserver2;
  }
};

struct ownerStats : public Marshallable
{
    enum { uri = (101 << 8 | protocol::AUDIO_SVID) };
    
    uint32_t appId;
    uint32_t uid;
    uint8_t platform;    // Android -1 /iOS
    uint8_t netType;    // 网络类型
    uint32_t clientVersionCode; // (客户端版本号)
    uint32_t sdkVersionCode; // (MediaSDK版本号)
    uint64_t statId; //(对应某条统计的唯一ID)
    
    uint8_t statVersion;  //统计协议版本号
    std::string countryCode; // “CN”/“US"
    std::string language;    // “zh”/“en"
    std::string model;    // 设备型号
    std::string osVersion;    // 系统版本
    std::string channel;    // 版本渠道号
    
    uint16_t heartCount; //(点心数)
    uint16_t msgCount; //(公屏消息数)
    uint16_t giftCount; // (礼物数)
    uint16_t barrageCount; // (弹幕数) 
    
    uint64_t gid; // 房间id, 低32bit是sid
    std::string topic; //(直播主题)
    std::string location; // 直播地理位置城市
    uint8_t shareType; // 分享类型，1-FB, 2-Twitter, 按位与
    
    uint8_t linkdState; // (进入时的linkd连接状态)
    uint8_t networkAvailable; //(进入时的系统网络状态)
    uint32_t startTimestamp; // (进入的时间点，当前系统时间，单位1s)
    uint16_t sessionLoginTs; // (房间信令登录成功ts-进房间startTs, 单位10ms)
    uint16_t mediaLoginTs; // (房间媒体登录成功ts-startTs, 单位10ms)
    uint16_t sdkBoundTs; //(SDK启动成功ts, 单位10ms)
    uint16_t msConnectedTs; //(MS登录ts, 单位10ms)
    uint16_t vsConnectedTs; //(VS登录ts, 单位10ms)
    uint16_t startUploadMediaTs; //(开始上发音视频的ts, 单位10ms)
    uint8_t stopReason; // (退出直播的原因)
    uint16_t totalTime; //(观看直播的总时间，单位1s)
    uint8_t absentTimes; //(暂时离开的次数)
    uint16_t absentTotal; //(暂时离开的时间)，单位1s）
    uint8_t cpuUsageAvg; //(cpu平均使用率的百分比)
    uint8_t memUsageAvg; //(平均内存使用PSS，单位MB)
    uint8_t checkCanLiveTs; //(准备直播页检查开播权限的信令耗时，单位10ms)
    
    //uint8_t beautifyOn; //(是否开启美颜)
    //uint8_t videoQualityLv; //(直播所选的视频质量)     

    uint16_t beautifyOnTotal; //(开启美颜总时间，单位1s)
    uint16_t beautifyOffTotal; //(关闭美颜总时间，单位1s)
    uint16_t videoQualityHDTotal; //(开启高清的总时间，单位1s)
    uint16_t videoQualityStandardTotal; //(开启标准的总时间，单位1s)

    // added 1
    uint8_t captureError; // - byte (1-采集出错 0-正常)

    virtual void marshal(Pack &p) const
    {
        p << appId << uid << platform << netType << clientVersionCode << sdkVersionCode << statId << statVersion ;
        p << countryCode << language << model << osVersion << channel << heartCount << msgCount << giftCount << barrageCount;
        p << gid << topic << location << shareType << linkdState << networkAvailable << startTimestamp << sessionLoginTs;
        p << mediaLoginTs << sdkBoundTs << msConnectedTs << vsConnectedTs << startUploadMediaTs << stopReason << totalTime;
        p << absentTimes << absentTotal << cpuUsageAvg << memUsageAvg << checkCanLiveTs << beautifyOnTotal << beautifyOffTotal;
        p << videoQualityHDTotal << videoQualityStandardTotal;
        p << captureError;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> appId >> uid >> platform >> netType >> clientVersionCode >> sdkVersionCode >> statId >> statVersion >> countryCode;
        p >> language >> model >> osVersion >> channel >> heartCount >> msgCount >> giftCount >> barrageCount >> gid >> topic;
        p >> location >> shareType >> linkdState >> networkAvailable >> startTimestamp >> sessionLoginTs >> mediaLoginTs >> sdkBoundTs;
        p >> msConnectedTs >> vsConnectedTs >> startUploadMediaTs >> stopReason >> totalTime >> absentTimes >> absentTotal >> cpuUsageAvg;
        p >> memUsageAvg >> checkCanLiveTs >> beautifyOnTotal >> beautifyOffTotal >> videoQualityHDTotal >> videoQualityStandardTotal;

        // added 1
        captureError = 0;
        if (p.size() > 0)
        {
            p >> captureError;
        }

    }
    
};


struct audienceStats : public Marshallable
{
    enum { uri = (102 << 8 | protocol::AUDIO_SVID) };
    
    uint32_t appId;
    uint32_t uid;
    uint8_t platform;
    uint8_t netType;
    uint32_t clientVersionCode; // (客户端版本号)
    uint32_t sdkVersionCode; // (MediaSDK版本号)
    uint64_t statId; //(对应某条统计的唯一ID)
    
    uint8_t statVersion;  //统计协议版本号
    std::string countryCode; // “CN”/“US"
    std::string language;    // “zh”/“en"
    std::string model;    // 设备型号
    std::string osVersion;    // 系统版本
    std::string channel;    // 版本渠道号
    
    uint16_t heartCount; //(点心数)
    uint16_t msgCount; //(公屏消息数)
    uint16_t giftCount; // (礼物数)
    uint16_t barrageCount; // (弹幕数) 
    
    uint64_t gid; // (房间id, 低32bit是sid)
    uint8_t entryType; //(正常进入、push消息进入、快速切房间)
    uint8_t prefetchedMs ; //(是否使用了预申请的媒体信息)
    uint8_t linkdState;// (进入时的linkd连接状态)
    uint8_t networkAvailable;// (进入时的系统网络状态)
    uint32_t startTimestamp ; // (进入的时间点，当前系统时间，单位1s)
    uint16_t sessionLoginTs ; // (房间信令登录成功ts-进房间startTs, 单位10ms)
    uint16_t mediaLoginTs;// - short (房间媒体登录成功ts-startTs, 单位10ms)
    uint16_t sdkBoundTs ; //- short (SDK启动成功ts, 单位10ms)
    uint16_t msConnectedTs;// - short (MS登录ts, 单位10ms)
    uint16_t vsConnectedTs;// - short (VS登录ts, 单位10ms)
    uint16_t firstIFrameTs;// - short (第一个视频iframe收到的ts, 单位10ms)
    uint8_t ownerStatus;// - byte (进入时的房主状态，0已结束,1正常,2暂时离开)
    uint8_t stopReason;// - byte (退出直播的原因)
    uint16_t totalTime;// - short (观看直播的总时间，单位1s)
    uint8_t cpuUsageAvg;// - byte (cpu平均使用率的百分比)
    uint8_t memUsageAvg;// - byte (平均内存使用PSS，单位MB)

    uint32_t backgroundTotal; //(切到后台时长, 单位1s)
    uint32_t foregroundTotal; //(切到前台时长, 单位1s)

    uint16_t firstVideoPackTs; // - short (收到第一个视频包的ts,单位10ms) , add, 2016.03.28

    /* add, 2016.05.05 */
    uint16_t firstVoiceRecvTs; // - short (收到第一个语音包的ts,单位10ms)
    uint16_t firstVoicePlayTs; // - short (播放第一个语音包的ts,单位10ms)

    /* 2016.7.16 */
    uint16_t firstIFrameAssembleTs; // - short (收齐第一个视频iframe的ts,单位10ms)
    
    virtual void marshal(Pack &p) const
    {
        p << appId << uid << platform << netType << clientVersionCode << sdkVersionCode << statId << statVersion;
        p << countryCode << language << model << osVersion << channel << heartCount << msgCount << giftCount << barrageCount;
        p << gid << entryType << prefetchedMs << linkdState << networkAvailable << startTimestamp << sessionLoginTs << mediaLoginTs;
        p << sdkBoundTs << msConnectedTs << vsConnectedTs << firstIFrameTs << ownerStatus << stopReason << totalTime << cpuUsageAvg;
        p << memUsageAvg << backgroundTotal << foregroundTotal << firstVideoPackTs;
        p << firstIFrameAssembleTs;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> appId >> uid >> platform >> netType >> clientVersionCode >> sdkVersionCode >> statId >> statVersion;
        p >> countryCode >> language >> model >> osVersion >> channel >> heartCount >> msgCount >> giftCount >> barrageCount;
        p >> gid >> entryType >> prefetchedMs >> linkdState >> networkAvailable >> startTimestamp >> sessionLoginTs >> mediaLoginTs;
        p >> sdkBoundTs >> msConnectedTs >> vsConnectedTs >> firstIFrameTs >> ownerStatus >> stopReason >> totalTime >> cpuUsageAvg;
        p >> memUsageAvg >> backgroundTotal >> foregroundTotal;

        /* add 1 */
        firstVideoPackTs = 0;
        if (p.size() > 0)
        {
            p >> firstVideoPackTs;
        }

        /* add 2 */
        firstVoiceRecvTs = 0;
        firstVoicePlayTs = 0;
        if (p.size() > 0)
        {
            p >> firstVoiceRecvTs >> firstVoicePlayTs;
        }

        /* add 3 */
        firstIFrameAssembleTs = 0;
        if (p.size() > 0)
        {
            p >> firstIFrameAssembleTs;
        }
        
    }
};

class VideoConnectorTrace : public Marshallable
{
public:
    static const uint16_t OP_UNKNOWN = 0;
    static const uint16_t OP_UDP_CONNECT = 1;                            // 开始udp连接 target1:udp连接建立的数量 target2:是否使用代理
    static const uint16_t OP_ON_CONNECTED = 2;                            // 连接成功(udp:返回check,tcp:socket连接成功） target1:ip target2:port
    static const uint16_t OP_GET_UDP_PRIMARY_SOCKET_AND_LOGIN = 3;        // 获取到主连接并发送登录包  target1:ip target2:port
    static const uint16_t OP_GET_TCP_PRIMARY_SOCKET_AND_LOGIN = 4;        // 同OP_GET_UDP_PRIMARY_SOCKET_AND_LOGIN
    static const uint16_t OP_GET_SECONDARY_SOCKET = 5;                    // 获取到从连接 target1:ip target2:port
    static const uint16_t OP_LOGIN_TIMEOUT = 6;                         // 登录超时primary socket target:如果主连接被设置target1:ip target2:port 否则:0
    static const uint16_t OP_RECONNECDT_TIMEOUT = 7;                    // 重连超时,target1:isMaxTimeout
    static const uint16_t OP_NOTIFY_REGET_VS = 8;                        // 请求reget,主从连接都断开之后发送次请求
    static const uint16_t OP_NOTIFY_REGET_VS2 = 9;                        // 请求reget,从连接断开之后发送此请求
    static const uint16_t OP_REGET_RES = 10;                            // reget res target1:|ip数量(8b)|udp端口数量(8b)|tcp端口数量(8b)| target2:0
    static const uint16_t OP_PRIMARY_CHANNEL_BREAK = 11;                // 主连接断开 target1:ip target2:port
    static const uint16_t OP_SECONDARY_CHANNEL_BREAK = 12;                // 从连接断开 target1:ip target2:port
    static const uint16_t OP_ON_CLOSE = 13;                             // 关闭连接 target1:ip target2:port
    static const uint16_t OP_LOGIN_SUC = 14;                            // 登录成功 target1:ip target2:port
    static const uint16_t OP_LOGIN_FAIL = 15;                            // 登录失败 target1:ip target2:port
    static const uint16_t OP_LEAVE = 16;                                // 发送leave包 target1:ip target2:port
    static const uint16_t OP_JOIN_CHANNEL = 17;                         // joinChannel target1:|ip数量(8b)|udp端口数量(8b)|tcp端口数量(8b)| target2:0
    static const uint16_t OP_LEAVE_CHANNEL = 18;                        // leaveChannel
    static const uint16_t OP_PREPARE = 19;                                // prepare target1:|ip数量(8b)|udp端口数量(8b)|tcp端口数量(8b)| target2:0

private:
    struct TraceItem
    {
        uint16_t seq;
        uint16_t op;
        uint32_t ts;
        uint32_t target1;
        uint16_t target2;
        TraceItem() : seq(0), op(0), ts(-1), target1(0), target2(0) {}
        void toString(std::stringstream& ss) const {
            ss << "seq:" << seq << ",op" << op << ",ts:" << ts << ",t1:" << target1 << ",t2:" << target2;
        }
    };

    std::list<TraceItem> mTraceItems;

public:
    virtual void marshal(Pack& pk) const
    {
        std::list<TraceItem> tmpTraceItems;
        
        tmpTraceItems = mTraceItems;
    
        if(tmpTraceItems.empty()) {
            pk << (uint16_t)0 << (uint16_t) 0;
        } else {
            uint16_t firstSeq = tmpTraceItems.front().seq;
            uint16_t size = tmpTraceItems.size();
            pk << firstSeq << size;
    
            std::list<TraceItem>::const_iterator it;
            for(it=tmpTraceItems.begin(); it!=tmpTraceItems.end(); ++it) {
                pk << it->op << it->ts << it->target1 << it->target2;
            }
        }
    }
    
    virtual void unmarshal(const Unpack& up)
    {
        mTraceItems.clear();

        if(up.size() < 2) {
            return ;
        }
        
        uint16_t packSize = 0;
        up >> packSize;
    
        if(up.size() < 4 || packSize < 4) {
            return ;
        }
    
        std::list<TraceItem> tmpTraceItems;
    
        uint16_t firstSeq = 0;
        uint16_t size = 0;
        up >> firstSeq >> size;
        for(int i=0; i < size; ++i) {
            TraceItem item;
            if(up.size() >= sizeof(item)-2) {
                item.seq = firstSeq + i;
                up >> item.op >> item.ts >> item.target1 >> item.target2;
            }
            tmpTraceItems.push_back(item);
        }
    
        mTraceItems = tmpTraceItems;
    }

    std::string toString() const
    {
        std::stringstream ss;
        size_t size = mTraceItems.size();
        ss << "VC Trace size:" << size;

        std::list<TraceItem>::const_iterator it;
        for(it=mTraceItems.begin(); it!=mTraceItems.end(); ++it) {
            ss << "[";
            it->toString(ss);
            ss << "] ";
        }
        return ss.str();
    }

};

struct mediaStats : public Marshallable
{
    enum { uri = (103 << 8 | protocol::AUDIO_SVID) };
    
    uint32_t appId;
    uint32_t uid;
    uint8_t platform;
    uint8_t netType;
    uint32_t clientVersionCode; // (客户端版本号)
    uint32_t sdkVersionCode; // (MediaSDK版本号)
    uint64_t statId; //(对应某条统计的唯一ID)

    uint16_t brokenVoiceTotalTime; //  - short (单位1s)
    uint8_t brokenVoiceTimes; //  - byte (次数)
    uint16_t msDisconnectedTime; //  -short (MS断开累计时间，单位1s)
    uint16_t msPlayVoiceTime; //  -short (播放语音总时间，单位1s)
    uint16_t msPlaySilentTime; //  -short (播放静音时间，单位1s)
    uint16_t msSendVoiceTime; //  -short (发送语音时间，单位1s)
    uint16_t msSendSilentTime; //  -short (发送静音时间，单位s)
    uint16_t recorderBytes; //  -short (从录音模块收到的字节数，单位10KB)
    uint32_t msSendPkgs; //  - int (向MS发送的包数)
    uint16_t msSendBytes; //  - short (向MS发送的字节数，单位KB)
    uint16_t recorderDiscardBytes; //  - short (从录制到编码损失的字节数，单位KB)
    uint16_t jitterAvg; //  - short  (平均jitter长度)
    uint16_t jitterMax; //  - short
    uint16_t jitterMin; //  - short
    uint32_t msRecvPkgs; //  - int  (从MS收到的包数)
    uint32_t msRecvLossPkgs; //  - int  (从MS接收丢包数)
    uint32_t playPkgs; //  - int  (向播放模块发送包数)
    uint16_t msRecvBytes; //  - short  (从MS收到的字节数，单位KB)
    uint16_t playBytes; //  - short  (向播放模块发送的字节数，单位KB)
    uint16_t msRTTAvg; //  - short  (平均MS RTT)
    uint16_t msRTTMax; //  - short
    uint16_t msRTTMin; //  - short
    uint32_t msIP; //  - int  (连接的MS IP地址)
    uint32_t videoRecvBytes; //  - int (视频收到的字节数，单位KB)
    uint32_t videoSendBytes; //  - int (视频发送的字节数，单位KB)
    uint16_t videoRecvRateAvg; //  - short (视频平均接收码率，单位kbps)
    uint16_t videoSendRateAvg; //  - short (视频平均发送码率，单位kbps)
    uint8_t videoFrameRateAvg; //  - byte(视频平均帧率)
    uint16_t videoWidth; //  - short (视频宽)
    uint16_t videoHeight; //  - short (视频高)
    uint16_t videoBrokenTimes; //  - short (视频卡顿次数？) 
    uint16_t videoBrokenTimeTotal; // (单位1s) 
    uint8_t videoBlackFramePercentage;    // added, 2016.3.8

    VideoConnectorTrace videoConnectorTrace;

    /* 2016.06.21 */
    uint8_t msConnectState;
    uint8_t vsConnectState;

    /* 2016.07.18 */
    uint32_t vsIP; // - int (连接的VS IP地址)

    // added 
    uint8_t isOwner;  // -byte (1-主播 0-观众)  
    
    virtual void marshal(Pack &p) const
    {
        p << appId << uid << platform << netType << clientVersionCode << sdkVersionCode << statId;
        p << brokenVoiceTotalTime << brokenVoiceTimes << msDisconnectedTime << msPlayVoiceTime << msPlaySilentTime;
        p << msSendVoiceTime << msSendSilentTime << recorderBytes << msSendPkgs << msSendBytes << recorderDiscardBytes;
        p << jitterAvg << jitterMax << jitterMin << msRecvPkgs << msRecvLossPkgs << playPkgs << msRecvBytes << playBytes;
        p << msRTTAvg << msRTTMax << msRTTMin << msIP << videoRecvBytes << videoSendBytes << videoRecvRateAvg << videoSendRateAvg;
        p << videoFrameRateAvg << videoWidth << videoHeight << videoBrokenTimes << videoBrokenTimeTotal << videoBlackFramePercentage;
        p << videoConnectorTrace;
        p << msConnectState << vsConnectState;
        p << vsIP;
        p << isOwner;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> appId >> uid >> platform >> netType >> clientVersionCode >> sdkVersionCode >> statId;
        p >> brokenVoiceTotalTime >> brokenVoiceTimes >> msDisconnectedTime >> msPlayVoiceTime >> msPlaySilentTime;
        p >> msSendVoiceTime >> msSendSilentTime >> recorderBytes >> msSendPkgs >> msSendBytes >> recorderDiscardBytes;
        p >> jitterAvg >> jitterMax >> jitterMin >> msRecvPkgs >> msRecvLossPkgs >> playPkgs >> msRecvBytes >> playBytes;
        p >> msRTTAvg >> msRTTMax >> msRTTMin >> msIP >> videoRecvBytes >> videoSendBytes >> videoRecvRateAvg >> videoSendRateAvg;
        p >> videoFrameRateAvg >> videoWidth >> videoHeight >> videoBrokenTimes >> videoBrokenTimeTotal;

        /* add 1 */
        videoBlackFramePercentage = 0;
        if (p.size() > 0)
        {
            p >> videoBlackFramePercentage;
        }
        if(p.size() >= 4) {
            p >> videoConnectorTrace;
        }

        /* 2016.06.21 */
        if (p.size()>0)
        {
            p >> msConnectState >> vsConnectState;
        }

        /* 2016.07.18 */
        if (p.size()>0)
        {
            p >> vsIP;
        }

        // added
        if (p.size()>0)
        {
            p >> isOwner;
        }
        
    }
    
};



struct ProtoStat : public Marshallable
{
    uint16_t reqCount;
    uint16_t resCount;
    uint16_t avgTime;

    ProtoStat() : reqCount(0), resCount(0), avgTime(0) {};

    virtual void marshal(Pack &p) const
    {
        p << reqCount << resCount << avgTime;
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> reqCount >> resCount >> avgTime;
    }
};

struct ProtoStatMap : public Marshallable
{
    uint8_t netType;
    uint32_t clientIp;
    std::map<uint32_t, ProtoStat> protoData; //uri -> ProtoStat

    ProtoStatMap() : netType(0), clientIp(0) {};
    
    virtual void marshal(Pack &p) const
    {
        p << netType << clientIp;
        marshal_container(p, protoData);
    }
    
    virtual void unmarshal(const Unpack &p)
    {
        p >> netType >> clientIp;
        unmarshal_container(p, std::inserter(protoData, protoData.begin()));
    }
};

struct ProtoStat2 : public Marshallable
{
    uint8_t countTotal;
    uint8_t countDistA; //(0-200ms]
    uint8_t countDistB; //(200-500ms]
    uint8_t countDistC; //(500-2000ms]
    uint8_t countDistD; //(2000-timeout]
    uint16_t avgTimeDistA; //ms
    uint16_t avgTimeDistB; //ms
    uint16_t avgTimeDistC; //ms
    uint16_t avgTimeDistD; //ms

    ProtoStat2() : countTotal(0), countDistA(0), countDistB(0), countDistC(0), countDistD(0), avgTimeDistA(0), avgTimeDistB(0), avgTimeDistC(0), avgTimeDistD(0) {};

    virtual void marshal(Pack &p) const
    {
        p << countTotal << countDistA << countDistB << countDistC << countDistD << avgTimeDistA << avgTimeDistB << avgTimeDistC << avgTimeDistD;
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> countTotal >> countDistA >> countDistB >> countDistC >> countDistD >> avgTimeDistA >> avgTimeDistB >> avgTimeDistC >> avgTimeDistD;
    }
};

struct ProtoStatMap2 : public Marshallable
{
    uint8_t netType;
    uint32_t clientIp;
    std::map<uint32_t, ProtoStat2> protoData;

    ProtoStatMap2() : netType(0), clientIp(0) {};

    virtual void marshal(Pack &p) const
    {
        p << netType << clientIp;
        marshal_container(p, protoData);
    }
    
    virtual void unmarshal(const Unpack &p)
    {
        p >> netType >> clientIp;
        unmarshal_container(p, std::inserter(protoData, protoData.begin()));
    }
};

struct PProtoStatReport : public Marshallable
{
    enum { uri = (104 << 8 | protocol::AUDIO_SVID) };

    uint32_t appId;
    uint32_t uid;
    uint8_t platform; 
    uint32_t clientVersionCode; 
    std::string countryCode;
    std::string networkOperatorCode;
    std::string model; 
    std::string osVersion; 
    std::vector<ProtoStatMap> protoReport; 
    std::vector<ProtoStatMap2> protoReport2;

    PProtoStatReport() : appId(0), uid(0), platform(0), clientVersionCode(0) {};

    virtual void marshal(Pack &p) const
    {
        p << appId << uid << platform << clientVersionCode << countryCode << networkOperatorCode << model << osVersion;
        marshal_container(p, protoReport);
        marshal_container(p, protoReport2);    
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> appId >> uid >> platform >> clientVersionCode >> countryCode >> networkOperatorCode >> model >> osVersion;
        unmarshal_container(p, std::inserter(protoReport, protoReport.begin()));
        if( p.size() > 0)
        {
            unmarshal_container(p, std::inserter(protoReport2, protoReport2.begin()));
        }
    }
};


struct PProtoEvent : public Marshallable
{
    uint32_t uri;
    std::vector<uint16_t> resTime; //0 means fail

    PProtoEvent() : uri(0) {};

    virtual void marshal(Pack &p) const
    {
        p << uri;
        marshal_container(p, resTime);
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> uri;
        unmarshal_container(p, std::inserter(resTime, resTime.begin()));
    }
};

struct PProtoEventReport : public Marshallable
{
    enum { uri = (105 << 8 | protocol::AUDIO_SVID) };

    uint32_t uid;
    uint8_t platform;
    uint8_t netType;
    std::string countryCode;
    std::vector<PProtoEvent> eventList;

    PProtoEventReport() : uid(0), platform(0), netType(0) {};

    virtual void marshal(Pack &p) const
    {
        p << uid << platform << netType << countryCode;
        marshal_container(p, eventList);
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> uid >> platform >> netType >> countryCode;
        unmarshal_container(p, std::inserter(eventList, eventList.begin()));
    }
};


// public static final String TAG = "PDnsIpStat";
struct PCS_PDnsIpStat : public Marshallable    
{
    enum {uri=(106 << 8)|protocol::AUDIO_SVID};
    uint32_t appId;
    uint32_t uid;
    uint8_t platform;    //0：Android 1:iOS
    uint8_t netType;
    uint32_t clientVersionCode; // (客户端版本号)
    std::string countryCode; // “CN”/“US"
    std::string hostName;         //域名
    std::vector<std::string> ipsFromLinkd;  // 从linkd拿到的ip集合
    std::vector<std::string> ipsFromDns;    // 默认Dns解析的ip集合
    std::string clientIp;        // 客户端ip
    std::vector<std::string> dnsServers;    // dns服务器ip
    
    virtual void marshal(Pack &p) const
    {
        p << appId << uid << platform << netType << clientVersionCode << countryCode << hostName;
        marshal_container(p, ipsFromLinkd);
        marshal_container(p, ipsFromDns);
        p << clientIp;
        marshal_container(p, dnsServers);
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> appId >> uid >> platform >> netType >> clientVersionCode >> countryCode >> hostName;
        unmarshal_container(p, std::back_inserter(ipsFromLinkd));
        unmarshal_container(p, std::back_inserter(ipsFromDns));
        p >> clientIp;
        unmarshal_container(p, std::back_inserter(dnsServers));
    }
};



struct PAudienceSessionStat : public Marshallable
{
    uint32_t micUid;
    uint16_t beginTime; //主播上麦时间点，相对于进房间时间的秒数
    uint16_t endTime; //相对于进房间时间的秒数
    uint16_t firstVideoPackTs; //相对于beginTime, 单位10ms
    uint16_t firstIFrameAssembledTs;
    uint16_t firstIFrameTs;
    uint16_t firstVoiceRecvTs;
    uint16_t firstVoicePlayTs;
    std::map<std::string, std::string> extras;

    virtual void marshal(Pack &p) const
    {
        p << micUid << beginTime << endTime << firstVideoPackTs << firstIFrameAssembledTs << firstIFrameTs << firstVoiceRecvTs << firstVoicePlayTs;
        marshal_container(p, extras);
    }
    
    virtual void unmarshal(const Unpack &p)
    {
        p >> micUid >> beginTime >> endTime >> firstVideoPackTs >> firstIFrameAssembledTs >> firstIFrameTs >> firstVoiceRecvTs >> firstVoicePlayTs;
        unmarshal_container(p, std::inserter(extras, extras.begin()));
    }
    
};

struct PBroadcastSessionStat : public Marshallable
{
    uint16_t beginTime;
    uint16_t endTime;
    uint16_t startUploadMediaTs;
    uint16_t beautifyOnTotal;
    uint16_t videoQualityHDTotal; //(开启高清的总时间，单位1s)
    uint8_t absentTimes; //(暂时离开的次数)
    uint16_t absentTotal; //(暂时离开的时间)，单位1s）
    uint8_t captureError; //byte (1-音频采集出错 0-正常)
    std::map<std::string, std::string> extras;

    virtual void marshal(Pack &p) const
    {
        p << beginTime << endTime << startUploadMediaTs << beautifyOnTotal << videoQualityHDTotal << absentTimes << absentTotal << captureError;
        marshal_container(p, extras);
    }
    
    virtual void unmarshal(const Unpack &p)
    {
        p >> beginTime >> endTime >> startUploadMediaTs >> beautifyOnTotal >> videoQualityHDTotal >> absentTimes >> absentTotal >> captureError;
        unmarshal_container(p, std::inserter(extras, extras.begin()));
    }

};


struct PThemeLiveStat : public Marshallable
{
    enum {uri=(107 << 8)|protocol::AUDIO_SVID};
    uint32_t appId;
    uint32_t uid;
    uint8_t platform;
    uint8_t netType;
    uint32_t clientVersionCode; // (客户端版本号)
    uint32_t sdkVersionCode; // (MediaSDK版本号)
    uint64_t statId; //(对应某条统计的唯一ID)

    uint8_t statVersion; //统计协议版本号
    std::string countryCode;
    std::string language;
    std::string model;
    std::string osVersion;
    std::string channel;

    uint16_t heartCount; //(点心数)
    uint16_t msgCount; //(公屏消息数)
    uint16_t giftCount; // (礼物数)
    uint16_t bulletCount; // (弹幕数)

    uint64_t gid; // 房间id, 低32bit是sid

    uint8_t entryType; //(正常进入、push消息进入、快速切房间)
    uint8_t prefetchedMs ; //(是否使用了预申请的媒体信息)
    uint8_t linkdState;// (进入时的linkd连接状态)
    uint8_t networkAvailable;// (进入时的系统网络状态)
    uint32_t startTimestamp ; // (进入的时间点，当前系统时间，单位1s)
    uint16_t sessionLoginTs ; // (房间信令登录成功ts-进房间startTs, 单位10ms)
    uint16_t mediaLoginTs;// - short (房间媒体登录成功ts-startTs, 单位10ms)
    uint16_t sdkBoundTs ; //- short (SDK启动成功ts, 单位10ms)
    uint16_t msConnectedTs;// - short (MS登录ts, 单位10ms)
    uint16_t vsConnectedTs;// - short (VS登录ts, 单位10ms)

    uint8_t stopReason;// - byte (退出直播的原因)
    uint16_t totalTime;// - short (观看直播的总时间，单位1s)
    std::vector<PAudienceSessionStat> audienceSessions;
    std::vector<PBroadcastSessionStat> broadcastSessions;

    virtual void marshal(Pack &p) const
    {
        p << appId << uid << platform << netType << clientVersionCode << sdkVersionCode << statId << statVersion;
        p << countryCode << language << model << osVersion << channel << heartCount << msgCount << giftCount << bulletCount;
        p << gid << entryType << prefetchedMs << linkdState << networkAvailable << startTimestamp << sessionLoginTs << mediaLoginTs;
        p << sdkBoundTs << msConnectedTs << vsConnectedTs << stopReason << totalTime;
        marshal_container(p, audienceSessions);
        marshal_container(p, broadcastSessions);
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> appId >> uid >> platform >> netType >> clientVersionCode >> sdkVersionCode >> statId >> statVersion;
        p >> countryCode >> language >> model >> osVersion >> channel >> heartCount >> msgCount >> giftCount >> bulletCount;
        p >> gid >> entryType >> prefetchedMs >> linkdState >> networkAvailable >> startTimestamp >> sessionLoginTs >> mediaLoginTs;
        p >> sdkBoundTs >> msConnectedTs >> vsConnectedTs >> stopReason >> totalTime;        

        unmarshal_container(p, std::back_inserter(audienceSessions));
        unmarshal_container(p, std::back_inserter(broadcastSessions));
    }
    
};



struct BLReplayUploadStat : public Marshallable
{
    enum {uri=(108 << 8)|protocol::AUDIO_SVID};
    uint32_t uid;
    uint8_t platform;
    uint8_t netType;
    uint32_t clientVersionCode;

    uint8_t uploadType;
    uint32_t uploadRes;
    uint32_t fileSize;
    uint32_t useTime;
    uint32_t clientIP;
    
    std::string countryCode;

    virtual void marshal(Pack &p) const
    {
        p << uid << platform << netType << clientVersionCode << uploadType << uploadRes << fileSize << useTime << clientIP << countryCode;
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> uid >> platform >> netType >> clientVersionCode >> uploadType >> uploadRes >> fileSize >> useTime >> clientIP >> countryCode;
    }    
    
};



struct BLReplayDownstreamStat : public Marshallable
{
    enum {uri=(109 << 8)|protocol::AUDIO_SVID};
    uint32_t uid;
    uint8_t platform;
    uint8_t netType;
    uint32_t clientVersionCode;
    uint32_t videoPrepareTime;
    uint32_t videoBeginPlayTime;
    uint32_t protoDownloadTime;
    uint32_t playTime;
    uint8_t videoStatus;
    uint8_t protoStatus;
    std::string m3u8Url;
    std::string protoUrl;
    uint32_t clientIP;
    std::string countryCode;

     virtual void marshal(Pack &p) const
    {
        p << uid << platform << netType << clientVersionCode << videoPrepareTime;
        p << videoBeginPlayTime << protoDownloadTime << playTime << videoStatus;
        p << protoStatus << m3u8Url << protoUrl << clientIP << countryCode;
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> uid >> platform >> netType >> clientVersionCode >> videoPrepareTime;
        p >> videoBeginPlayTime >> protoDownloadTime >> playTime >> videoStatus;
        p >> protoStatus >> m3u8Url >> protoUrl >> clientIP >> countryCode;
    }

};




//======================================================================================
// SessionDaemon2 Ping包
struct PSessDaemonPing2 : public Marshallable
{
  enum{uri = (509 << 8 | protocol::SESSION_SVID)};
  uint16_t isMaster;// 1 master session ; 0 slave session
  uint32_t peerSessSrvId;
  std::vector<ChannelInfo> sinfos;
  uint32_t reserver1;
  uint32_t reserver2;

  virtual void marshal(Pack &pak) const {
    pak << isMaster << peerSessSrvId << reserver1 << reserver2;
    marshal_container(pak, sinfos);;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> isMaster >> peerSessSrvId >> reserver1 >> reserver2;
    unmarshal_container(pak, std::back_inserter(sinfos));
  }
};

struct PProxyEventReport: public Marshallable
{
  enum{ uri = (510 << 8 | protocol::SESSION_SVID ) };
  uint64_t proxyId;
  std::string report;

  virtual void marshal(Pack &pk) const
  {
    pk << proxyId;
    pk.push_varstr32(report.data(), report.length());
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> proxyId;
    report = up.pop_varstr32();
  }
};

struct PSessionEventReport: public Marshallable
{
  enum{ uri = (511 << 8 | protocol::SESSION_SVID ) };
  uint32_t serverId;
  std::string report;

  virtual void marshal(Pack &pk) const
  {
    pk << serverId;
    pk.push_varstr32(report.data(), report.length());
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> serverId;
    report = up.pop_varstr32();
  }
};

struct PChannelMediaProxy: public Marshallable
{
  enum{uri = (834 << 8 | protocol::SESSION_SVID)};
  uint32_t topSid;
  std::vector<std::pair<uint64_t, uint32_t> > cncProxyUser;
  std::vector<std::pair<uint64_t, uint32_t> > ctlProxyUser;
  virtual void marshal(Pack &p) const
  {
    p << topSid;
    marshal_container(p, cncProxyUser);
    marshal_container(p, ctlProxyUser);
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> topSid;
    unmarshal_container(up, std::back_inserter(cncProxyUser));
    unmarshal_container(up, std::back_inserter(ctlProxyUser));
  }
};

//Service Manager 相关协议

enum ServiceType{WEIDENG = 1, JIFEN = 2, GONGGAO = 3 };
struct PServiceAddr: public Marshallable
{
    //enum{uri = (33 << 8 | protocol::SERVICE_SVID)};
    uint32_t serviceIp;
    std::vector<uint16_t> servicePort;
    virtual void marshal(Pack &pak) const {
        pak << serviceIp;
        marshal_container(pak, servicePort);
    }
    virtual void unmarshal(const Unpack &pak) {
        pak >> serviceIp;
        unmarshal_container(pak, std::back_inserter(servicePort));
    }
};

struct PServiceAddrList: public Marshallable
{
    enum{uri = (34 << 8 | protocol::SERVICE_SVID)};
    std::vector<PServiceAddr> cncIpList;
    std::vector<PServiceAddr> ctlIpList;
    virtual void marshal(Pack &pak) const {
        marshal_container(pak, cncIpList);
        marshal_container(pak, ctlIpList);
    }
    virtual void unmarshal(const Unpack &pak) {
        unmarshal_container(pak, std::back_inserter(cncIpList));
        unmarshal_container(pak, std::back_inserter(ctlIpList));
    }
};

struct PAppMsg: public Marshallable 
{
    enum{uri = (36 << 8 | protocol::SERVICE_SVID)};

    std::map<uint32_t, PServiceAddrList> serviceAddr;

    virtual void marshal(Pack &p) const {
            marshal_container(p, serviceAddr);
    }
    virtual void unmarshal(const Unpack &p) {
        unmarshal_container(p, std::inserter(serviceAddr, serviceAddr.begin()));
    }
};
struct PServiceMgr2Sess: public Marshallable //Service Manager 通知Session 禁止/启用某功能
{
    enum{uri = (37 << 8 | protocol::SERVICE_SVID)};
    uint32_t serverId;
    ServiceType serviceType;
    bool toStop;
    virtual void marshal(Pack &p) const {
        p.push_uint32(serviceType);
        p << serverId << toStop;
    }
    virtual void unmarshal(const Unpack &p) {
        p.pop_uint32();
        p >> serverId >> toStop;
    }
};
struct PServiceAddr2Sess: public Marshallable //Service 列表变化的时候 ServiceManager 通知 AppDaemon
{
    enum{uri = (39 << 8 | protocol::SERVICE_SVID)};
    uint64_t SmgrId;
    uint32_t timestamp;
    std::map<uint32_t, PServiceAddrList> serviceAddr;

    virtual void marshal(Pack &p) const {
        p << SmgrId << timestamp;
        marshal_container(p, serviceAddr);
    }
    virtual void unmarshal(const Unpack &p) {
        p >> SmgrId >> timestamp;
        unmarshal_container(p, std::inserter(serviceAddr, serviceAddr.begin()));
    }
};

struct PServiceMgr2AppD: public Marshallable //Service Manager 切换AppDaemon 汇报所有Service列表
{
    enum{uri = (40 << 8 | protocol::SERVICE_SVID)};
    std::map<uint32_t, PServiceAddrList> serviceAddr;
    virtual void marshal(Pack &p) const {
        marshal_container(p, serviceAddr);
    }
    virtual void unmarshal(const Unpack &p) {
        unmarshal_container(p, std::inserter(serviceAddr, serviceAddr.begin()));
    }
};

struct PServiceMgrReg: public Marshallable
{
    enum{uri = (41 << 8 | protocol::SERVICE_SVID)};
    uint64_t serviceMgrId;
    virtual void marshal(Pack &p) const
    {
        p  << serviceMgrId;
    }
    virtual void unmarshal(const Unpack &up)
    {
        up >> serviceMgrId;
    }
};

struct PServiceMgrRegRes:public Marshallable
{
    enum{uri = (42 << 8 | protocol::SERVICE_SVID)};
    bool isAllow;

    virtual void marshal(Pack &p) const
    {
        p << isAllow ;
    }
    virtual void unmarshal(const Unpack &up)
    {
        up >> isAllow;
    }
};


struct PServiceMgr2AppDPing:public Marshallable
{
    enum{uri = (43 << 8 | protocol::SERVICE_SVID)};
    uint32_t stampc;
    uint64_t serviceMgrId;
    virtual void marshal(Pack &p) const
    {
        p << stampc << serviceMgrId ;
    }
    virtual void unmarshal(const Unpack &up)
    {
        up >> stampc >> serviceMgrId ;
    }
};


struct PServiceMgr2AppDPingRes:public PServiceMgr2AppDPing
{
    enum{uri = (44 << 8 | protocol::SERVICE_SVID)};
};

struct PServiceMgrReg2: public PServiceMgrReg
{
    enum{uri = (300 << 8 | protocol::SERVICE_SVID)};
};

struct PServiceMgrRegRes2: public PServiceMgrRegRes
{
    enum{uri = (301 << 8 | protocol::SERVICE_SVID)};
    std::vector<uint32_t> serverIds;
    virtual void marshal(Pack &pak) const {
        PServiceMgrRegRes::marshal(pak);
        marshal_container(pak, serverIds);
    }
    virtual void unmarshal(const Unpack &upak) {
        PServiceMgrRegRes::unmarshal(upak);
        unmarshal_container(upak, std::back_inserter(serverIds));
    }
};

struct PSessionStatusUpdated: public Marshallable
{
    enum{uri = (302 << 8 | protocol::SERVICE_SVID)};
    uint32_t serverId;
    bool isRunning;
    virtual void marshal(Pack &p) const
    {
        p << serverId << isRunning;
    }
    virtual void unmarshal(const Unpack &up)
    {
        up >> serverId >> isRunning;
    }
};

struct PServiceList2Sess: public Marshallable
{
    enum{uri = (303 << 8 | protocol::SERVICE_SVID)};
    uint32_t sessId;
    string senderOfPServiceAddr2Sess;
    virtual void marshal(Pack &p) const
    {
        p << sessId << senderOfPServiceAddr2Sess;
    }
    virtual void unmarshal(const Unpack &up)
    {
        up >> sessId >> senderOfPServiceAddr2Sess;
    }
};



//======================================================================================
// Session向SessionDaemon注册
struct PRegisterSrv2: public Marshallable{
  enum{uri = (513 << 8 | protocol::SESSION_SVID)};
  uint16_t ports[4];  // Session服务端口
  uint32_t serverId;// serverId
  uint32_t controlPort;// 控制台端口
  uint32_t sessionSvnV;//svn session版本号
  std::string sessionV;//session程序名字
  uint32_t sessGrpId; 
  uint32_t isMaster;
  virtual void marshal(Pack &p) const {
    for(int i=0; i < 4; i++)p << ports[i];
    p << serverId << controlPort << sessionSvnV << sessionV;
    p << sessGrpId << isMaster;
  }
  virtual void unmarshal(const Unpack &up) {
    for(int i=0; i<4 ; i++)up >> ports[i];
    up >> serverId >> controlPort >> sessionSvnV >> sessionV;
    up >> sessGrpId >> isMaster;
  }
};


//======================================================================================
// SessionDaemon3 Ping包
struct PSessDaemonPing3 : public Marshallable
{
  enum{uri = (514 << 8 | protocol::SESSION_SVID)};
  uint16_t isMaster;// 1 master session ; 0 slave session
  uint32_t peerSessSrvId;
  std::vector<ChannelInfo> sinfos;
  uint32_t doubleUser;
  uint32_t totalUser;
  uint32_t backupStatus; // session 备份状态, 1,备份完成 0 备份中 
  uint32_t reserver1;
  uint32_t reserver2;

  virtual void marshal(Pack &pak) const {
    pak << isMaster << peerSessSrvId << doubleUser << totalUser;
    pak << backupStatus << reserver1 << reserver2;
    marshal_container(pak, sinfos);;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> isMaster >> peerSessSrvId >> doubleUser >> totalUser;
    pak >> backupStatus >> reserver1 >> reserver2;
    unmarshal_container(pak, std::back_inserter(sinfos));
  }
};

struct PStatisticsReport : public Marshallable
{
  enum{uri = (870 << 8 | protocol::SESSION_SVID)};
  uint32_t uid;
  std::map<uint16_t, uint32_t> staticData;

  virtual void marshal(Pack &pak) const {
    pak << uid;
    marshal_container(pak, staticData);
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> uid;
    unmarshal_container(pak, std::inserter(staticData,staticData.begin()));
  }
};


struct PSidMediaProxyInfo: public Marshallable
{
  enum{uri = (2070 << 8 | protocol::SESSION_SVID)};
  std::vector<PChannelMediaProxy> sidMp;
  virtual void marshal(Pack &pk) const
  {
    marshal_container(pk, sidMp);
  }
  virtual void unmarshal(const Unpack &up)
  {
    unmarshal_container(up, std::back_inserter(sidMp));
  }
};

//======================================================================================
// 跟中继相关的消息定义
struct PRelayReg: public Marshallable
{
  enum{uri = (2011 << 8 | protocol::SESSION_SVID)};
  uint16_t udpPort;
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &pk) const
  {
    pk << udpPort << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> udpPort >> reserver1 >> reserver2;
  }
};

struct PRelayRegRes: public Marshallable
{
  enum{uri = (2012 << 8 | protocol::SESSION_SVID)};
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &pk) const
  {
    pk << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> reserver1 >> reserver2;
  }
};

struct PRelayDaemonPing: public Voidmable
{
  enum{uri = (2017 << 8 | protocol::SESSION_SVID)};
};

struct PRelayDaemonPingRes: public Voidmable
{
  enum{uri = (2018 << 8 | protocol::SESSION_SVID)};
};

//======================================================================================
struct PRelayDaemonPing2: public Marshallable
{
  enum{uri = (2030 << 8 | protocol::SESSION_SVID)};
  uint32_t  flows;
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &pak) const {
    pak << flows  << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> flows >> reserver1 >> reserver2;
  }
  ;
};

struct PSessDaemonPing4 : public Marshallable
{
  enum{uri = (2205 << 8 | protocol::SESSION_SVID)};
  uint16_t isMaster;    // 1 master session ; 0 slave session
  uint32_t peerSessSrvId;
  std::vector<ChannelInfo2> sinfos;
  uint32_t doubleUser;
  uint32_t totalUser;
  uint32_t backupStatus;// session 备份状态, 1,备份完成 0 备份中 
  uint32_t reserver1;
  uint32_t sessGrpId;

  virtual void marshal(Pack &pak) const {
    pak << isMaster << peerSessSrvId << doubleUser << totalUser;
    pak << backupStatus << reserver1 << sessGrpId;
    marshal_container(pak, sinfos);
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> isMaster >> peerSessSrvId >> doubleUser >> totalUser;
    pak >> backupStatus >> reserver1 >> sessGrpId;
    unmarshal_container(pak, std::back_inserter(sinfos));
  }
};

// 前端间丢包率统计结果
struct PPkgStaticResult : public Marshallable
{
    enum{ uri = (5003 << 8 | protocol::SESSION_SVID ) };

    uint64_t                        fromProxyId;
    uint64_t                        toProxyId;
    uint32_t                        timeStamp;
    uint32_t                        sentLinkCount;
    uint32_t                        recvLinkCount;
    uint32_t                        sentVoiceCount;
    uint32_t                        recvVoiceCount;

    virtual void marshal(Pack &p) const
    {
        p << fromProxyId << toProxyId << timeStamp;
        p << sentLinkCount << recvLinkCount << sentVoiceCount << recvVoiceCount;
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> fromProxyId >> toProxyId >> timeStamp;
        p >> sentLinkCount >> recvLinkCount >> sentVoiceCount >> recvVoiceCount;
    }
};

// 前端与中继间丢包率统计结果
struct PPkgStaticResult2 : public PPkgStaticResult 
{
    enum { uri = (5004 << 8 | protocol::SESSION_SVID ) };
};
struct UserPkgLostResult : public Marshallable
{
    uint32_t                    uid;
    uint32_t                    upSentCount;
    uint32_t                    upRecvCount;
    uint32_t                    downSentCount;
    uint32_t                    downRecvCount;

    virtual void marshal(Pack &p) const
    {
        p << uid << upSentCount << upRecvCount << downSentCount << downRecvCount;
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> uid >> upSentCount >> upRecvCount >> downSentCount >> downRecvCount;        
    }
};


// 客户端与前端间丢包率统计结果
struct PClientPkgStaticResult : public Marshallable
{
    enum{ uri = (5010 << 8 | protocol::SESSION_SVID ) };

    uint64_t                        fromProxyId;
    uint32_t                        timeStamp;
    uint32_t                        upSentCountTotal;
    uint32_t                        upRecvCountTotal;
    uint32_t                        downSentCountTotal;
    uint32_t                        downRecvCountTotal;
    std::vector<UserPkgLostResult>  userPkgResult;

    virtual void marshal(Pack &p) const
    {
        p << fromProxyId << timeStamp << upSentCountTotal <<  upRecvCountTotal << downSentCountTotal << downRecvCountTotal;
        marshal_container(p, userPkgResult);
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> fromProxyId >> timeStamp >> upSentCountTotal >>  upRecvCountTotal >> downSentCountTotal >> downRecvCountTotal;
        unmarshal_container(p, std::back_inserter(userPkgResult));
    }
};

struct UserPkgLostResult2 : public Marshallable
{
    uint32_t                    uid;
    uint32_t                    ip;
    uint16_t                    upSentCount;
    uint16_t                    upRecvCount;
    uint16_t                    downSentCount;
    uint16_t                    downRecvCount;

    virtual void marshal(Pack &p) const
    {
        p << uid << ip << upSentCount << upRecvCount << downSentCount << downRecvCount;
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> uid >> ip >> upSentCount >> upRecvCount >> downSentCount >> downRecvCount;
    }
};

struct PClientPkgStaticResult2 : public Marshallable
{
    enum{ uri = (5011 << 8 | protocol::SESSION_SVID ) };

    uint64_t                        fromProxyId;
    uint32_t                        timeStamp;
    uint32_t                        upSentCountTotal;
    uint32_t                        upRecvCountTotal;
    uint32_t                        downSentCountTotal;
    uint32_t                        downRecvCountTotal;
    std::vector<UserPkgLostResult2> userPkgResult;

    virtual void marshal(Pack &p) const
    {
        p << fromProxyId << timeStamp << upSentCountTotal <<  upRecvCountTotal << downSentCountTotal << downRecvCountTotal;
        marshal_container(p, userPkgResult);
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> fromProxyId >> timeStamp >> upSentCountTotal >>  upRecvCountTotal >> downSentCountTotal >> downRecvCountTotal;
        unmarshal_container(p, std::back_inserter(userPkgResult));
    }
};

struct UserPkgLostResult3: public Marshallable
{
  uint32_t uid;
  uint32_t ip;
  uint16_t upSentCount;
  uint16_t upRecvCount;
  uint16_t downSentCount;
  uint16_t downRecvCount;

  uint32_t topSid;
  uint16_t voicePlayCount;
  uint16_t voiceLossCount;
  uint16_t voiceRecvCount;
  uint16_t voiceSendCount;
  virtual void marshal(Pack& pk) const
  {
    pk << uid << ip << upSentCount << upRecvCount << downSentCount << downRecvCount
      << topSid << voicePlayCount << voiceLossCount << voiceRecvCount << voiceSendCount;
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> uid >> ip >> upSentCount >> upRecvCount >> downSentCount >> downRecvCount
      >> topSid >> voicePlayCount >> voiceLossCount >> voiceRecvCount >> voiceSendCount;
  }
};

struct PClientPkgStaticResult3 : public Marshallable
{
  enum{ uri = (5013 << 8 | protocol::SESSION_SVID ) };

  uint64_t                        fromProxyId;
  uint32_t                        timeStamp;
  uint32_t                        upSentCountTotal;
  uint32_t                        upRecvCountTotal;
  uint32_t                        downSentCountTotal;
  uint32_t                        downRecvCountTotal;
  std::vector<UserPkgLostResult3> userPkgResult;

  virtual void marshal(Pack &p) const
  {
    p << fromProxyId << timeStamp << upSentCountTotal <<  upRecvCountTotal << downSentCountTotal << downRecvCountTotal;
    marshal_container(p, userPkgResult);
  }

  virtual void unmarshal(const Unpack &p)
  {
    p >> fromProxyId >> timeStamp >> upSentCountTotal >>  upRecvCountTotal >> downSentCountTotal >> downRecvCountTotal;
    unmarshal_container(p, std::back_inserter(userPkgResult));
  }
};

typedef ZipMarshal<PClientPkgStaticResult3, 5014 << 8 | protocol::SESSION_SVID> PClientPkgStaticResult3Zip;


struct UserPkgLostResult4: public Marshallable
{
  uint32_t uid;
  uint32_t ip;
  uint16_t upSentCount;
  uint16_t upRecvCount;
  uint16_t downSentCount;
  uint16_t downRecvCount;

  uint32_t topSid;
  uint16_t voicePlayCount;
  uint16_t voiceLossCount;
  uint16_t voiceRecvCount;
  uint16_t voiceSendCount;
  uint16_t userRtt;
  uint16_t talkRtt;
  uint16_t userICMPRtt;
  virtual void marshal(Pack& pk) const
  {
    pk << uid << ip << upSentCount << upRecvCount << downSentCount << downRecvCount
      << topSid << voicePlayCount << voiceLossCount << voiceRecvCount << voiceSendCount 
      << userRtt << talkRtt << userICMPRtt;
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> uid >> ip >> upSentCount >> upRecvCount >> downSentCount >> downRecvCount
      >> topSid >> voicePlayCount >> voiceLossCount >> voiceRecvCount >> voiceSendCount 
      >> userRtt >> talkRtt >> userICMPRtt;
  }
};
struct PClientPkgStaticResult4 : public Marshallable
{
  enum{ uri = (5015 << 8 | protocol::SESSION_SVID ) };

  uint64_t                        fromProxyId;
  uint32_t                        timeStamp;
  std::map<uint32_t, uint32_t> dataStatic;
  std::vector<UserPkgLostResult4> userPkgResult;

  virtual void marshal(Pack &p) const
  {
    p << fromProxyId << timeStamp ;
    marshal_container(p, dataStatic);
    marshal_container(p, userPkgResult);
  }

  virtual void unmarshal(const Unpack &p)
  {
    p >> fromProxyId >> timeStamp;
    unmarshal_container(p, std::inserter(dataStatic, dataStatic.begin()));
    unmarshal_container(p, std::back_inserter(userPkgResult));
  }
};
typedef ZipMarshal<PClientPkgStaticResult4, 5016 << 8 | protocol::SESSION_SVID> PClientPkgStaticResult4Zip;


struct UserPkgLostResult5: public UserPkgLostResult4
{
    uint32_t subSid;
    uint32_t voiceFramePlayNum;
    uint32_t voiceFrameLossNum;
    uint32_t voiceFrameDiscardNum;
    virtual void marshal(Pack &p) const
    {
        UserPkgLostResult4::marshal(p);
        p << subSid << voiceFramePlayNum << voiceFrameLossNum << voiceFrameDiscardNum;
    }

    virtual void unmarshal(const Unpack &p)
    {
        UserPkgLostResult4::unmarshal(p);
        p >> subSid >> voiceFramePlayNum >> voiceFrameLossNum >> voiceFrameDiscardNum;
    }
};

struct PClientPkgStaticResult5 : public Marshallable
{
    enum{ uri = (5018 << 8 | protocol::SESSION_SVID ) };

    uint64_t                        fromProxyId;
    uint32_t                        timeStamp;
    std::map<uint32_t, uint32_t>    dataStatic;
    std::vector<UserPkgLostResult5> userPkgResult;

    virtual void marshal(Pack &p) const
    {
        p << fromProxyId << timeStamp ;
        marshal_container(p, dataStatic);
        marshal_container(p, userPkgResult);
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> fromProxyId >> timeStamp;
        unmarshal_container(p, std::inserter(dataStatic, dataStatic.begin()));
        unmarshal_container(p, std::back_inserter(userPkgResult));
    }
};

typedef ZipMarshal<PClientPkgStaticResult5, 5019 << 8 | protocol::SESSION_SVID> PClientPkgStaticResult5Zip;


struct UserPkgLostResult6: public UserPkgLostResult5
{
    bool bMobile;
    virtual void marshal(Pack &p) const
    {
        UserPkgLostResult5::marshal(p);
        p<<bMobile;
    }
    
    virtual void unmarshal(const Unpack &p)
    {
        UserPkgLostResult5::unmarshal(p);
        p >> bMobile;
    }
};

struct PClientPkgStaticResultPublic : public Marshallable
{
    uint64_t                        fromProxyId;
    uint32_t                        timeStamp;
    std::map<uint32_t, uint32_t>    dataStatic;
    
    virtual void marshal(Pack &p) const
    {
        p << fromProxyId << timeStamp ;
        marshal_container(p, dataStatic);
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> fromProxyId >> timeStamp;
        unmarshal_container(p, std::inserter(dataStatic, dataStatic.begin()));
    }
    
};

struct PClientPkgStaticResult6 : public PClientPkgStaticResultPublic
{
    enum{ uri = (5020 << 8 | protocol::SESSION_SVID ) };
    std::vector<UserPkgLostResult6> userPkgResult;
    
    virtual void marshal(Pack &p) const
    {
        PClientPkgStaticResultPublic::marshal(p);
        marshal_container(p, userPkgResult);
    }

    virtual void unmarshal(const Unpack &p)
    {
        PClientPkgStaticResultPublic::unmarshal(p);
        unmarshal_container(p, std::back_inserter(userPkgResult));
    }
};

typedef ZipMarshal<PClientPkgStaticResult6, 5021 << 8 | protocol::SESSION_SVID> PClientPkgStaticResult6Zip;
typedef ZipMarshal<PClientPkgStaticResult6, 5022 << 8 | protocol::SESSION_SVID> PClientPkgStaticResultMiZip;

struct PClientStaticData : public Marshallable {
  uint32_t uid;
  uint32_t sid;
  uint32_t ip;
  std::map<uint16_t, uint32_t> staticData;

  virtual void marshal(Pack &pak) const {
    pak << uid << sid << ip ;
    marshal_container(pak, staticData);
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> uid >> sid >> ip;
    unmarshal_container(pak, std::inserter(staticData, staticData.begin()));
  }
};


struct PClientPkgStaticResult7 : public Marshallable
{
  enum{ uri = (868 << 8 | protocol::SESSION_SVID ) };
  uint64_t fromProxyId;
  uint8_t  mediaType;  // 1 -- audio; 2 -- video
  std::map<uint32_t, uint32_t>    proxyStatic;
  std::vector<PClientStaticData> userStaticResult;
  uint16_t serverType;
  std::map<uint16_t, string>    type2DevName;// 手机设备类型对应的值

  virtual void marshal(Pack &p) const
  {
    p << fromProxyId << mediaType;
    marshal_container(p, proxyStatic);
    marshal_container(p, userStaticResult);
    p << serverType;
    marshal_container(p, type2DevName);
  }

  virtual void unmarshal(const Unpack &p)
  {
    p >> fromProxyId >> mediaType;
    unmarshal_container(p, std::inserter(proxyStatic, proxyStatic.begin()));
    unmarshal_container(p, std::back_inserter(userStaticResult));
    if (p.size() >= 2)
    {
      p >> serverType;
    }
    else
    {
      serverType = 0;
    }
    if (p.size() > 0)
    {
      unmarshal_container(p, std::inserter(type2DevName, type2DevName.begin()));
    }
  }
};

typedef ZipMarshal<PClientPkgStaticResult7, 869 << 8 | protocol::SESSION_SVID> PClientPkgStaticResult7Zip;



struct ServerPkgLoss : public Marshallable
{
  uint64_t hopId;//ip - port
  uint32_t recv_from_pre;
  uint32_t send_to_next;
  //std::map<uint64_t,uint32_t> send_to_next;
  uint32_t reserver;
  virtual void marshal(Pack &pak) const{
    pak << hopId << recv_from_pre << send_to_next << reserver;
    //marshal_container(pak, send_to_next);
    //pak << reserver;
  }
  virtual void unmarshal(const Unpack &unpak){
    unpak >> hopId >> recv_from_pre >> send_to_next >> reserver;
    //unmarshal_container(unpak, std::inserter(send_to_next, send_to_next.begin()));
    //unpak >> reserver;
  }
};

struct PServerPkgLossPing : public Marshallable {
    enum{uri = (4033 << 8 | protocol::SESSION_SVID)};
    uint32_t seq;      //序号
    uint32_t sid;        //sid
    uint32_t from;
    uint8_t flag; //0x1 无效包
    std::vector<ServerPkgLoss> loss_values;

    virtual void marshal(Pack &pak) const{
      pak << seq << sid << from << flag;
      marshal_container(pak, loss_values);
    }

    virtual void unmarshal(const Unpack &unpak){
      unpak >> seq >> sid >> from >> flag;
      unmarshal_container(unpak, std::back_inserter(loss_values));
    }
};

struct PServerPkgLossPingZip : public Marshallable{
    enum{uri = (4034 << 8 | protocol::SESSION_SVID)};
    std::vector<PServerPkgLossPing> loss_pings;

    virtual void marshal(Pack &pak) const{
    marshal_container(pak, loss_pings);
    }

    virtual void unmarshal(const Unpack &unpak){
    unmarshal_container(unpak, std::back_inserter(loss_pings));
    }
};


struct PVoicePacketLossStatic : public Marshallable
{
  enum{ uri = (5017 << 8 | protocol::SESSION_SVID ) };
  uint32_t clientBusy;
  std::map<uint32_t, uint32_t> user2MpLossNum;
  std::map<uint32_t, uint32_t> user2MpLossCounters;

  virtual void marshal(Pack &p) const
  {
    p << clientBusy;
    marshal_container(p, user2MpLossNum);
    marshal_container(p, user2MpLossCounters);
  }

  virtual void unmarshal(const Unpack &p)
  {
    p >> clientBusy;
    unmarshal_container(p, std::inserter(user2MpLossNum, user2MpLossNum.begin()));
    unmarshal_container(p, std::inserter(user2MpLossCounters, user2MpLossCounters.begin()));
  }
};

// media proxy inform statistics process of the user status change(s)
struct PMediaUserStatus : public Marshallable
{
  enum {uri = (5025 << 8 | protocol::SESSION_SVID) };
  enum
  {
    splitFrameStatus = 1
  };

  uint32_t uid;
  uint32_t reserved1;
  uint32_t reserved2;
  std::map<uint16_t, uint32_t> statusMap;

  virtual void marshal(Pack &p) const 
  {
    p << uid << reserved1 << reserved2;
    marshal_container(p, statusMap);
  }
  virtual void unmarshal(const Unpack &up) 
  {
    up >> uid >> reserved1 >> reserved2;
    unmarshal_container(up, std::inserter(statusMap, statusMap.begin()));
  }
};

// 开放平台相关
struct PAppMgrStartUp : public Marshallable
{
    enum {uri = (10000 << 8 | protocol::SESSION_SVID)};
    virtual void marshal(Pack &pk) const {}
    virtual void unmarshal(const Unpack &up) {}
};

struct Ip
{
  enum{ DEFAULT_GROUP = 0xffffffff };

  typedef std::map<ISPType, uint32_t> ISP2Ip_t;
  ISP2Ip_t isp2Ip;
  uint32_t groupId;
  Ip()
  {
    groupId = DEFAULT_GROUP;
  }
  uint32_t getIp(ISPType isp) const
  {
    ISP2Ip_t::const_iterator it = isp2Ip.find(isp);
    if(it != isp2Ip.end())
      return it->second;
    return 0;
  }
  void setIp(ISPType isp, uint32_t ip)
  {
    isp2Ip[isp] = ip;
  }
  ISPType getIsp()
  {
    ISPType isp = AUTO_DETECT;

    if (isp2Ip.find(BGP) != isp2Ip.end())
      isp = BGP;
    else
    {
      for(ISP2Ip_t::iterator it = isp2Ip.begin();it != isp2Ip.end();++it)
        isp = ISPType(isp | it->first);
    }

    return isp;
  }
  bool isGroupConfig()
  {
    return groupId != DEFAULT_GROUP;
  }
};

struct SessionInfo
{
  Ip ip;
  uint16_t isMaster;
  uint32_t myServerId;
  uint32_t peerSessSrvId;
  uint16 port[4];
  uint16 controlPort;
  uint32 doubleUser;
  uint32 totalUser;
  uint32_t sessionSvnV;  // svn session版本号
  std::string sessionV;  // session程序版本
  uint32_t backupStatus; // session备份状态, 1,备份完成 0 备份中 
  bool   bSendToAppMgr;
  uint32_t channelNum;
  uint32_t sInfoSize;    // 临时统计下行频道信息的流量
  uint32_t sessGrpId;
  SessionInfo()
  {
    sInfoSize = 0;
  }
  void operator = (const SessionInfo &info)
  {
    ip = info.ip;
    isMaster = info.isMaster;
    myServerId = info.myServerId;
    peerSessSrvId = info.peerSessSrvId;
    port[0] = info.port[0];
    port[1] = info.port[1];
    port[2] = info.port[2];
    port[3] = info.port[3];
    controlPort = info.controlPort;
    doubleUser = info.doubleUser;
    totalUser = info.totalUser;
    bSendToAppMgr = info.bSendToAppMgr;
    sessionSvnV = info.sessionSvnV;
    sessionV = info.sessionV;
    backupStatus = info.backupStatus;
    channelNum = info.channelNum;
    sessGrpId = info.sessGrpId;
  }
};

struct MSCInfo
{
    Ip ip;
    uint32_t myServerId;
    uint32_t groupId;
    uint16 port;
    uint16 controlPort;
    uint32 doubleUser;
    uint32 totalUser;
    uint32_t sessionSvnV;  // svn session版本号
    std::string sessionV;  // session程序版本
    uint32_t channelNum;
    uint32_t metric;     //权值，暂时填ms数量
    uint16_t consultStatus;
    uint16_t backupStatus;
    vector<uint16_t> services;
    uint16_t serverType;

    MSCInfo()
    {
        metric = 0;
        groupId = 0;
        doubleUser = 0;
        totalUser = 0;
    }
    void operator = (const MSCInfo &info)
    {
        ip = info.ip;
        myServerId = info.myServerId;
        port = info.port;
        controlPort = info.controlPort;
        doubleUser = info.doubleUser;
        totalUser = info.totalUser;
        sessionSvnV = info.sessionSvnV;
        sessionV = info.sessionV;
        channelNum = info.channelNum;
        metric = info.metric;
        services = info.services;
        groupId = info.groupId;
        consultStatus = info.consultStatus;
        backupStatus = info.backupStatus;
    }
};

struct VMSCInfo
{
    Ip ip;
    uint32_t myServerId;
    uint16 port;
    uint16 controlPort;
    uint32 doubleUser;
    uint32 totalUser;
    uint32_t sessionSvnV;  // svn session版本号
    std::string sessionV;  // session程序版本
    uint32_t channelNum;
    uint32_t metric;     //权值，暂时填ms数量
    vector<uint16_t> services;

    VMSCInfo()
    {
        metric = 0;
    }
    void operator = (const VMSCInfo &info)
    {
        ip = info.ip;
        myServerId = info.myServerId;
        port = info.port;
        controlPort = info.controlPort;
        doubleUser = info.doubleUser;
        totalUser = info.totalUser;
        sessionSvnV = info.sessionSvnV;
        sessionV = info.sessionV;
        channelNum = info.channelNum;
        metric = info.metric;
        services = info.services;
    }
};

struct SessionInfoMapSid : public Marshallable
{
    SessionInfo                         sessInfo;
    std::vector<uint32_t>               sids;

    virtual void marshal(Pack &p) const {
        uint64_t cncIp = sessInfo.ip.getIp(CNC);
        uint64_t ctlIp = sessInfo.ip.getIp(CTL);
        p << cncIp << ctlIp << sessInfo.myServerId;
        for (uint32_t i = 0;i < 4;i++)
            p << sessInfo.port[i];
        marshal_container(p, sids);
    }
    virtual void unmarshal(const Unpack &p) {
        uint64_t cncIp = 0;
        uint64_t ctlIp = 0;
        p >> cncIp >> ctlIp >> sessInfo.myServerId;
        sessInfo.ip.setIp(CNC, cncIp);
        sessInfo.ip.setIp(CTL, ctlIp);
        for (uint32_t i = 0;i < 4;i++)
            p >> sessInfo.port[i];
        unmarshal_container(p, std::back_inserter(sids));
    }
};

struct PSyncSessInfo : public Marshallable
{
    enum {uri = (10010 << 8 | protocol::SESSION_SVID)};

    uint16_t    type;  //0 = full, 1 = fragment
    uint32_t                            seqNum;
    std::vector<SessionInfoMapSid>      sessionMapSids;

    virtual void marshal(Pack &p) const {
        p << type << seqNum;
        marshal_container(p, sessionMapSids);
    }
    virtual void unmarshal(const Unpack &p) {
        p >> type >> seqNum;
        unmarshal_container(p, std::back_inserter(sessionMapSids));
    }
};

struct PSyncSessInfoRes : public Marshallable
{
    enum {uri = (10020 << 8 | protocol::SESSION_SVID)};

    uint32_t                        seqNum;
    virtual void marshal(Pack &p) const {
        p << seqNum;
    }
    virtual void unmarshal(const Unpack &p) {
        p >> seqNum;
    }
};

struct PAppMgrPing: public Voidmable
{
    enum{uri = (10021 << 8 | protocol::SESSION_SVID)};
};

struct PAppMgrPingRes: public Voidmable
{
    enum{uri = (10022 << 8 | protocol::SESSION_SVID)};
};


struct PStaticMgrRegister : public Marshallable
{
    enum {uri = (11000 << 8 | protocol::SESSION_SVID)};

    uint32_t                    reserve1;
    uint32_t                    reserve2;
    virtual void marshal(Pack &p) const {
        p << reserve1 << reserve2;
    }
    virtual void unmarshal(const Unpack &p) {
        p >> reserve1 >> reserve2;
    }
};

struct PPkgStaticMgrRegister : public Marshallable
{
    enum {uri = (110000 << 8 | protocol::SESSION_SVID)};

    uint32_t                    reserve1;
    uint32_t                    reserve2;
    virtual void marshal(Pack &p) const {
        p << reserve1 << reserve2;
    }
    virtual void unmarshal(const Unpack &p) {
        p >> reserve1 >> reserve2;
    }
};


struct PQueryUserPkglost : public Marshallable
{
    enum {uri = (11001 << 8 | protocol::SESSION_SVID)};
    uint32_t                    uid;
    uint64_t                    proxyId;
    uint64_t                    reserve1;
    uint64_t                    reserve2;
    virtual void marshal(Pack &p) const {
        p << uid << proxyId << reserve1 << reserve2;
    }
    virtual void unmarshal(const Unpack &p) {
        p >> uid >> proxyId >> reserve1 >> reserve2;
    }
};

struct userProxyInfo : public Marshallable
{
    uint64_t                    proxyId;
    uint32_t                    cpuUsage;
    uint32_t                    upSendCount;
    uint32_t                    upRecvCount;
    uint32_t                    downSendCount;
    uint32_t                    downRecvCount;
    uint64_t                    reserve1;
    uint64_t                    reserve2;
    virtual void marshal(Pack &p) const {
        p << proxyId << cpuUsage << upSendCount << upRecvCount << downSendCount << downRecvCount;
        p << reserve1 << reserve2;
    }
    virtual void unmarshal(const Unpack &p) {
        p >> proxyId >> cpuUsage >> upSendCount >> upRecvCount >> downSendCount >> downRecvCount;
        p >> reserve1 >> reserve2;
    }
};

struct PQueryUserPkglostRes : public Marshallable
{
    enum {uri = (11002 << 8 | protocol::SESSION_SVID)};
    uint32_t                    uid;
    std::vector<userProxyInfo>  pkgLostInfos;
    uint64_t                    reserve1;
    uint64_t                    reserve2;
    virtual void marshal(Pack &p) const {
        p << uid;
        marshal_container(p, pkgLostInfos);
        p << reserve1 << reserve2;
    }
    virtual void unmarshal(const Unpack &p) {
        p >> uid;
        unmarshal_container(p, std::back_inserter(pkgLostInfos));
        p >> reserve1 >> reserve2;
    }
};

struct PQueryCpuUsage : public Marshallable
{
    enum {uri = (11003 << 8 | protocol::SESSION_SVID)};
    uint64_t                    proxyId;

    virtual void marshal(Pack &p) const {
        p << proxyId;
    }
    virtual void unmarshal(const Unpack &p) {
        p >> proxyId;
    }
};

struct PQueryCpuUsageRes : public Marshallable
{
    enum {uri = (11004 << 8 | protocol::SESSION_SVID)};
    uint64_t                    proxyId;
    uint32_t                    cpuUsage;

    virtual void marshal(Pack &p) const {
        p << proxyId << cpuUsage;
    }
    virtual void unmarshal(const Unpack &p) {
        p >> proxyId >> cpuUsage;
    }
};

enum{
  SIGNAL_TCP_SEND,
  MEDIA_TCP_SEND,
  MEDIA_UDP_SEND,
  TEXT_TO_USER,
  TEXT_TO_PROXY,
  VOICE_TO_USER,
  VOICE_TO_PROXY,
  APP_DATA_SEND,
  CLIENT_VOICE,
  CLIENT_TEXT,
  VALID_CLIENT_VOICE,
  APP_DATA_RECV,
  APP_PACKET,
  PUSHDATA_SIZE,
  CHANNELINFO_SIZE,
  PARNERTINFO_SIZE,
  MEDIA_RELAY_SEND,
  MEDIA_RELAY_RECV,
  CHANINFO_FROM_PROXY = 18,
  CHANINFO_FROM_SESS  = 19,
//  SRINFO_TO_SESS      = 20, // PSignalRelayInfo send to session
//  SRINFO_TO_RELAY     = 21, // PSignalRelayInfo send to signal relay
//  SRINFO_FROM_SESS    = 22, // PSignalRelayInfo recieve from session
//  SRINFO_FROM_RELAY   = 23, // PSignalRelayInfo recieve from signal relay
  CMDDBRC_ACCEPTED    = 24, // PCommandBroadcast recieved and accpted
  BRCIMGURL_ACCEPTED  = 25, // PBroadcastImageUrl recieved and accpted 
  PROXY_SYNC_COUNT    = 26,
  BUFFER_OVERFLOW     = 27,
  // for big channel
  CLIENT_UP           = 100,
  CLIENT_DOWN         = 101,
  PROXY_UP            = 102,
  PROXY_DOWN          = 103,
  SESSION_UP          = 104,
  SESSION_DOWN        = 105,
};

struct PProxyDataStatic: public Marshallable
{
  enum{uri = (5012 << 8 | protocol::SESSION_SVID)};
  std::map<uint32_t, uint32_t> dataStatic;
  virtual void marshal(Pack& pk) const
  {
    marshal_container(pk, dataStatic);
  }
  virtual void unmarshal(const Unpack& up)
  {
    unmarshal_container(up, std::inserter(dataStatic, dataStatic.begin()));
  }
};

struct PForbiddenGroup: public Marshallable
{
  enum{uri = (2090 << 8 | protocol::SESSION_SVID)};
  std::set<uint32_t> forbids;
  virtual void marshal(Pack &pak) const
  {
    marshal_container(pak, forbids);
  }
  virtual void unmarshal(const Unpack &pak)
  {
    unmarshal_container(pak, std::inserter(forbids, forbids.end()));
  }
};

struct PRelayUse: public Marshallable
{
  enum{uri = (2091 << 8 | protocol::SESSION_SVID)};
  std::set<uint32_t> forbidUp;
  std::set<uint32_t> forbidDown;
  virtual void marshal(Pack &pak) const
  {
    marshal_container(pak, forbidUp);
    marshal_container(pak, forbidDown);
  }
  virtual void unmarshal(const Unpack &pak)
  {
    unmarshal_container(pak, std::inserter(forbidUp, forbidUp.end()));
    unmarshal_container(pak, std::inserter(forbidDown, forbidDown.end()));
  }
};

struct PNotifyChannelStartUp : public Marshallable{
  enum {uri = (4005 << 8 | protocol::SESSION_SVID)};
  uint32_t sid;
  uint32_t serverId;

  virtual void marshal(Pack &p) const {
    p << sid << serverId;
  }
  virtual void unmarshal(const Unpack &p) {
    p >> sid >> serverId;
  }
};

struct PHostNodeStatus: public Marshallable
{
  enum{ uri = (512 << 8 | protocol::SESSION_SVID ) };
  uint32_t loads[3];
  uint32_t flows[4];

  virtual void marshal(Pack &pk) const
  {
    for(int i = 0; i<3; i++) pk << loads[i];
    for(int i = 0; i<4; i++) pk << flows[i];
  }
  virtual void unmarshal(const Unpack &up)
  {
    for(int i = 0; i<3; i++) up >> loads[i];
    for(int i = 0; i<4; i++) up >> flows[i];
  }
};

struct PGetSessRoleList : public Marshallable {
  enum{uri = (4002 << 8 | protocol::SESSION_SVID)};
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &p) const {
    p << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &up) {
    up >> reserver1 >> reserver2;
  }
};


struct appChannelInfo {
  uint32_t  serverId;
  uint32_t  users;
  uint32_t  lastUpdateTime;
  bool      isSent2AppMgr;
};

struct PStopChannel: public Marshallable
{
  enum{uri = (12041 << 8 | protocol::SESSION_SVID)};
  uint32_t sessGrpId;
  uint32_t sid;
  virtual void marshal(Pack &pk) const
  {
    pk << sessGrpId << sid;
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> sessGrpId >> sid;
  }
};

struct PRebuildSession: public Marshallable
{
  enum{uri = (12042 << 8 | protocol::SESSION_SVID)};
  uint32_t sessGrpId;
  uint32_t ip;
  std::vector<uint16_t> ports;
  virtual void marshal(Pack &pk) const
  {
    pk << sessGrpId << ip;
    marshal_container(pk, ports);
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> sessGrpId >> ip;
    unmarshal_container(up, std::back_inserter(ports));
  }
};

struct PRequireRebuild: public Voidmable
{
  enum{uri = (12043 << 8 | protocol::SESSION_SVID)};
};


struct PP2PByRelay: public Marshallable
{
  enum{uri = (15003 << 8 | protocol::SESSION_SVID)};
  uint64_t srcProxy;
  std::set<uint64_t> dstProxys;
  std::string msg;
  virtual void marshal(Pack &pk) const
  {
    pk << srcProxy;
    pk.push_varstr32(msg.data(), msg.length());
    marshal_container(pk, dstProxys);
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> srcProxy;
    msg = up.pop_varstr32();
    unmarshal_container(up, std::inserter(dstProxys, dstProxys.begin()));
  }
};

struct PP2PSerialPack: public Marshallable
{
  enum{uri = (15005 << 8 | protocol::SESSION_SVID)};
  uint32_t serial;
  std::string msg;
  virtual void marshal(Pack &pk) const
  {
    pk << serial;
    pk.push_varstr32(msg.data(), msg.length());
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> serial;
    msg = up.pop_varstr32();
  }
};

// V4 proxy manaagement
struct PPingAppDaemon : public Voidmable {
  enum { uri = (319 << 8 | protocol::SMANAGER_SVID) };
};

struct PPingAppDaemon2 : public Marshallable {
  enum { uri = (321 << 8 | protocol::SMANAGER_SVID) };

  uint32_t ip;
  uint32_t port;
  uint32_t reserved1;

  PPingAppDaemon2() :  reserved1(0) {}

  virtual void marshal( Pack & p ) const {
    p << ip << port << reserved1;
  }

  virtual void unmarshal( const Unpack & up ) {
    up >> ip >> port >> reserved1;
  }
};

struct SmproxyAdmin: public Marshallable 
{
  uint32_t ip;
  uint32_t port;
  uint32_t reserved1;

  SmproxyAdmin() : reserved1(0) {}

  void marshal(Pack &p) const{
    p << ip << port << reserved1;
  }
  void unmarshal(const Unpack &up){
    up >> ip >> port >> reserved1;
  }
};

struct PRemoveChannels : public Marshallable
{
    enum{uri = (2000003 << 8 | protocol::SESSION_SVID)};

    std::vector<uint32_t>   sids;
    uint32_t                seqNum;

    virtual void marshal(Pack &p) const 
    {
        marshal_container( p, sids );
        p << seqNum;
    }

    virtual void unmarshal(const Unpack &p) 
    {
        unmarshal_container(p, std::back_inserter(sids));
        p >> seqNum;
    }
};


struct PRemoveChannelsRes : public Marshallable
{
    enum{uri = (2000004 << 8 | protocol::SESSION_SVID)};

    uint32_t                seqNum;


    virtual void marshal(Pack &p) const 
    {
        p << seqNum ;
    }

    virtual void unmarshal(const Unpack &p) 
    {
        p >> seqNum;
    }
};

struct PSessDaemonPing5: public PSessDaemonPing4
{
  enum{uri = (12049 << 8 | protocol::SESSION_SVID)};
  uint32_t signalRelayVersion;
  uint64_t signalRelayId;
  virtual void marshal(Pack &pak) const {
    PSessDaemonPing4::marshal(pak);
    pak << signalRelayVersion << signalRelayId;
  }
  virtual void unmarshal(const Unpack &pak) {
    PSessDaemonPing4::unmarshal(pak);
    pak >> signalRelayVersion >> signalRelayId;
  }
};

struct PPreAllocateSignalRelay:public Marshallable
{
  enum{uri = (12048 << 8 | protocol::SESSION_SVID)};
  uint32_t sessionGroupId; 
  uint32_t version; // 预分配的版本
  uint64_t signalRelayId; // 预分配使用前端

  virtual void marshal(Pack &pk) const
  {
    pk << sessionGroupId << version << signalRelayId;
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> sessionGroupId >> version >> signalRelayId;
  }
};

enum PreAllocateSRResType{ SUCCESS=0, WRONG_GROUPID=1, NOT_MASTER_SESSION=2, REFRESH_VERSION=3, UNKNOWN=4};
struct PPreAllocateSignalRelayRes:public Marshallable
{
  enum{uri = (12044 << 8 | protocol::SESSION_SVID)};
  uint32_t resType;
  uint32_t sessionGroupId;
  uint32_t version; // 信令前端分配版本
  uint64_t preSignalRelayId; // 预分配的中继ID
  uint64_t useSignalRelayId; // 实际分配的中继邋ID

  virtual void marshal(Pack &pk) const
  {
    pk << resType << sessionGroupId << version << preSignalRelayId << useSignalRelayId;
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> resType >> sessionGroupId >> version >> preSignalRelayId >> useSignalRelayId;
  }
};

//======================================================================================
// 前端向SessionDaemon注册
struct PSubscribeSrv2 : public Marshallable
{
  enum{uri = (12045 << 8 | protocol::SESSION_SVID)};
  uint32_t reserver1;
  uint32_t sessGrpId;
  uint32_t proxytype;
  uint64_t proxyId;
  string proxyVersion;
  uint32_t reserver2;
  uint32_t reserver3;

  virtual void marshal(Pack &pak) const {
    pak << reserver1 << sessGrpId << proxytype << proxyId << proxyVersion << reserver2 << reserver3;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> reserver1 >> sessGrpId >> proxytype >> proxyId >> proxyVersion >> reserver2 >> reserver3;
  }
};

struct PSignalRelayReg2: public Marshallable
{
    enum{uri = (12053 << 8 | protocol::SESSION_SVID)};
    uint16_t port;
    uint32_t dip;
    uint32_t wip;
    uint32_t reserver1;
    uint32_t reserver2;
    virtual void marshal(Pack &pk) const
    {
        pk << port << dip << wip;
        pk << reserver1 << reserver2;
    }
    virtual void unmarshal(const Unpack &up)
    {
        up >> port >> dip >> wip;
        up >> reserver1 >> reserver2;
    }
};

struct PSignalRelayDaemonPing2 : public Marshallable
{
    enum{uri = (12054 << 8 | protocol::SESSION_SVID)};
    uint32_t  flows;
    uint32_t reserver1;
    uint32_t reserver2;
    virtual void marshal(Pack &p) const 
    {
        p << flows << reserver1 << reserver2;
    }
    virtual void unmarshal(const Unpack &p) 
    {
        p >> flows >> reserver1 >> reserver2;
    }
};

struct PSignalRelayRegBig: public Marshallable
{
  enum{uri = (12055 << 8 | protocol::SESSION_SVID)};
  uint16_t port;
  uint32_t dip;
  uint32_t wip;
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &pk) const
  {
    pk << port << dip << wip;
    pk << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> port >> dip >> wip;
    up >> reserver1 >> reserver2;
  }
};

struct PSignalRelayDaemonPingBig : public Marshallable
{
  enum{uri = (12056 << 8 | protocol::SESSION_SVID)};
  uint32_t  flows;
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &p) const 
  {
    p << flows << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &p) 
  {
    p >> flows >> reserver1 >> reserver2;
  }
};

struct PGetSignalRelayForBigChannel : public Marshallable
{
  enum{uri = (12057 << 8 | protocol::SESSION_SVID)};

  uint64_t proxyId;
  uint32_t sessGrpId;
  uint32_t srVersion; // 大频道信令前端版本，timestamp

  PGetSignalRelayForBigChannel(): proxyId(0),sessGrpId(0),srVersion(0) {}

  virtual void marshal(Pack &p) const 
  {
    p << proxyId << sessGrpId << srVersion;
  }
  virtual void unmarshal(const Unpack &p) 
  {
    p >> proxyId >> sessGrpId >> srVersion;
  }
};

struct SDBProxyInfo : public Marshallable {
  uint32_t ctlIp;
  uint32_t cncIp;
  uint32_t consoleport;
  uint32_t serviceport;
  uint32_t serverid;
  std::map<uint32_t, uint32_t> parser;
  virtual void marshal(Pack &p) const {
    p << ctlIp << cncIp << consoleport << serviceport << serverid;
    marshal_container(p, parser);
  }
  virtual void unmarshal(const Unpack &up) {
    up >> ctlIp >> cncIp >> consoleport >> serviceport >> serverid;
    unmarshal_container(up, std::inserter(parser, parser.begin()));
  }
};
struct PSDBProxyReg: public Marshallable
{
    enum{uri = (12061 << 8 | protocol::SESSION_SVID)};
    uint32_t servicePort;
    uint32_t controlPort;
    uint32_t serverId;
    uint32_t sdbProxySvnV;
    std::string sdbProxyName;
    uint32_t reserver1; 
    uint32_t reserver2;
    virtual void marshal(Pack &p) const {
      p << servicePort << controlPort << serverId << sdbProxySvnV << sdbProxyName;
      p << reserver1 << reserver2;
    }
    virtual void unmarshal(const Unpack &up) {
      up >> servicePort >> controlPort >> serverId >> sdbProxySvnV >> sdbProxyName;
      up >> reserver1 >> reserver2;
    }
};
struct PSDBProxyRegRes: public Marshallable
{
    enum{uri = (12062 << 8 | protocol::SESSION_SVID)};
    uint32_t ctlIp; 
    uint32_t cncIp; 
    uint32_t reserver1;
    uint32_t reserver2;
    virtual void marshal(Pack &pak) const {
      pak << ctlIp << cncIp << reserver1 << reserver2;
    }
    virtual void unmarshal(const Unpack &pak) {
      pak >> ctlIp >> cncIp >> reserver1 >> reserver2;
    }
};
struct PSDBProxyDaemonPing: public Marshallable
{
    enum{uri = (12063 << 8 | protocol::SESSION_SVID)};
    uint32_t serverId;
    uint32_t reserver1;
    uint32_t reserver2;
    virtual void marshal(Pack &pak) const {
      pak << serverId << reserver1 << reserver2;
    }
    virtual void unmarshal(const Unpack &pak) {
      pak >> serverId >> reserver1 >> reserver2;
    }
};
struct PSDBProxyDaemonPingRes: public Marshallable
{
    enum{uri = (12064 << 8 | protocol::SESSION_SVID)};
    uint32_t serverId;
    uint32_t reserver1;
    uint32_t reserver2;
    virtual void marshal(Pack &pak) const {
      pak << serverId << reserver1 << reserver2;
    }
    virtual void unmarshal(const Unpack &pak) {
      pak >> serverId >> reserver1 >> reserver2;
    }  
};
struct PGetSDBProxyList: public Marshallable
{
    enum{uri = (12065 << 8 | protocol::SESSION_SVID)};
    uint32_t sessGrp;
    uint32_t reserver1;
    uint32_t reserver2;
    virtual void marshal(Pack &p) const {
      p << sessGrp << reserver1 << reserver2;
    }
    virtual void unmarshal(const Unpack &up) {
      up >> sessGrp >> reserver1 >> reserver2;
    }
};
struct PGetSDBProxyListRes: public Marshallable
{
    enum{uri = (12066 << 8 | protocol::SESSION_SVID)};
    std::vector<SDBProxyInfo> sdbProxyList;
    virtual void marshal(Pack &p) const {
      marshal_container(p, sdbProxyList);
    }
    virtual void unmarshal(const Unpack &up) {
      unmarshal_container(up, std::back_inserter(sdbProxyList));
    }
};
/*
struct PSDBProxyLogin: public Marshallable
{
    enum{uri = (12067 << 8 | protocol::SESSION_SVID)};
    uint64_t proxyId;
    uint32_t sessGrp;
    uint16_t tcpPort;
    uint32_t reserver1;
    uint32_t reserver2;
    virtual void marshal(Pack &p) const {
      p << proxyId << sessGrp << tcpPort << reserver1 << reserver2;
    }
    virtual void unmarshal(const Unpack &up) {
      up >> proxyId >> sessGrp >> tcpPort >> reserver1 >> reserver2;
    }
    
};

struct PSDBProxyLoginRes: public Marshallable
{
    enum{uri = (12068 << 8 | protocol::SESSION_SVID)};
    uint32_t reserver1;
    uint32_t reserver2;
    virtual void marshal(Pack &p) const {
      p << reserver1 << reserver2;
    }
    virtual void unmarshal(const Unpack &up) {
      up >> reserver1 >> reserver2;
    }
};
*/
struct PSDBProxyProxyPing: public Marshallable
{
    enum{uri = (12069 << 8 | protocol::SESSION_SVID)};
    uint64_t proxyId;
    uint32_t sessGrp;
    uint32_t ip;
    uint16_t tcpPort;
    uint32_t time;
    uint32_t reserver1;
    uint32_t reserver2;
    virtual void marshal(Pack &p) const {
      p << proxyId << sessGrp << time;
    }
    virtual void unmarshal(const Unpack &up) {
      up >> proxyId >> sessGrp >> time;
    }
};
struct PSDBProxyProxyPingRes: public PSDBProxyProxyPing
{
    enum{uri = (12070 << 8 | protocol::SESSION_SVID)};
};

struct PMaixuServerList: public Marshallable
{
  enum{uri = (12107 << 8 | protocol::SESSION_SVID)};
  std::map<uint32_t, uint64_t> mslist;
  virtual void marshal(Pack &pk) const
  {
    marshal_container(pk, mslist);
  }
  virtual void unmarshal(const Unpack &up)
  {
    unmarshal_container(up, std::inserter(mslist, mslist.end()));
  }
};

struct PMaixuSrvReg: public Marshallable
{
  enum{uri = (12117 << 8 | protocol::SESSION_SVID)};
  virtual void marshal(Pack &pk) const
  {
  }
  virtual void unmarshal(const Unpack &up)
  {
  }
};

struct PMaixuSrvRegRes: public Marshallable
{
  enum{uri = (12118 << 8 | protocol::SESSION_SVID)};
  uint32_t msid;
  virtual void marshal(Pack &pk) const
  {
    pk << msid;
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> msid;
  }
};

struct PMaixuDaemonPing: public Marshallable
{
  enum{uri = (12119 << 8 | protocol::SESSION_SVID)};
  virtual void marshal(Pack &pk) const
  {
  }
  virtual void unmarshal(const Unpack &up)
  {
  }
};

struct PMaixuDaemonPingRes: public Marshallable
{
  enum{uri = (12120 << 8 | protocol::SESSION_SVID)};
  virtual void marshal(Pack &pk) const
  {
  }
  virtual void unmarshal(const Unpack &up)
  {
  }
};


struct pkgInfoLite : public Marshallable
{
    uint32_t    userReqTime;
    uint32_t    proxyReqTime;
    uint32_t    userArriveTime;
    uint32_t    proxyArriveTime;

    pkgInfoLite()
    {
        userReqTime = 0;
        proxyReqTime = 0;
        userArriveTime = 0;
        proxyArriveTime = 0;
    }

    virtual void marshal(Pack& p) const
    {
        p << userReqTime << proxyReqTime << userArriveTime << proxyArriveTime;
    }

    virtual void unmarshal(const Unpack& up) 
    {
        up >> userReqTime >> proxyReqTime >> userArriveTime >> proxyArriveTime;
    }
};

struct pkgInfo : public pkgInfoLite
{
    uint32_t uid;
    uint32_t sid;
    uint32_t subSid;
    uint32_t seq;

    virtual void marshal(Pack& p) const
    {
        pkgInfoLite::marshal(p);
        p << uid << sid << subSid << seq;
    }

    virtual void unmarshal(const Unpack& up) 
    {
        pkgInfoLite::unmarshal(up);
        up >> uid >> sid >> subSid >> seq;
    }
};

struct PPkgResendInfo : public Marshallable
{
    enum{uri = (18810 << 8 | protocol::SESSION_SVID)};

    std::vector<pkgInfo>        pkgResendInfo;
    std::map<uint64_t, std::map<uint32_t, uint32_t> >       pkgNum; // <topSid + subSid, <user, sent pkgNum> >

    virtual void marshal(Pack& p) const
    {
        marshal_container(p, pkgResendInfo);
        p << pkgNum.size();
        for (std::map<uint64_t, std::map<uint32_t, uint32_t> >::const_iterator it = pkgNum.begin();
            it != pkgNum.end();++it)
        {
            marshal_container(p, it->second);
        }        
    }

    virtual void unmarshal(const Unpack& up) 
    {
        unmarshal_container(up, std::back_inserter(pkgResendInfo));
        uint32_t size = up.pop_uint32();

        for (uint32_t i = 0;i < size;++i)
        {
            uint64_t key = up.pop_uint64();
            std::map<uint32_t, uint32_t> & xxx = pkgNum[key];
            unmarshal_container(up, std::inserter(xxx, xxx.begin()));
        }
    }

};


struct PMSCSubscribeAppDaemon : public Marshallable
{
    enum{uri = (2510 << 8 | protocol::SESSION_SVID)};
    uint32_t serverId;   // serverId
    uint16_t port;       // voice call, media server, 
    uint16_t controlPort;// 控制台端口
    uint32_t sessionSvnV;//svn 版本号
    std::string sessionV;//session程序名字
    std::vector<uint16_t> services;
    uint32_t reserver1; 
    uint32_t reserver2;
    virtual void marshal(Pack &p) const {
        p << serverId << port << controlPort << sessionSvnV << sessionV;
        marshal_container(p, services);
        p  << reserver1 << reserver2;
    }
    virtual void unmarshal(const Unpack &up) {
        up >> serverId >> port >> controlPort >> sessionSvnV >> sessionV;
        unmarshal_container(up, std::back_inserter(services));
        up>> reserver1 >> reserver2;
    }
};

struct PMSCPingAppDaemon : public Marshallable
{
  enum{uri = (2511 << 8 | protocol::SESSION_SVID)};
  uint32_t serverId;   // serverId
  uint32_t metric;     //权值，暂时填ms数量
  bool     isMaster;
  uint16_t backupStatus;
  uint32_t serGrpId;
  uint32_t totalUser;
  uint32_t reserver1;
  uint32_t reserver2;
  std::vector<ChannelInfo2> sinfos;
  map<uint16_t, uint32_t> srvInfo;

  virtual void marshal(Pack &p) const {
    p << serverId << metric << isMaster << backupStatus << serGrpId 
      << totalUser << reserver1 << reserver2;
    marshal_container(p, sinfos);
    marshal_container(p, srvInfo);
  }
  virtual void unmarshal(const Unpack &up) {
    up >> serverId >> metric >> isMaster >> backupStatus >> serGrpId 
      >> totalUser >> reserver1 >> reserver2;
    unmarshal_container(up, std::back_inserter(sinfos));
    unmarshal_container(up, std::inserter(srvInfo, srvInfo.end()));
  }
};


struct PMSCPingAppDaemonRes : public Marshallable
{
    enum{uri = (2512 << 8 | protocol::SESSION_SVID)};

    virtual void marshal(Pack &p) const {
    }
    virtual void unmarshal(const Unpack &up) {
    }
};

struct PRequireMS : public Marshallable
{
    enum{uri = (2513 << 8 | protocol::SESSION_SVID)};
    uint16_t svrType;
    uint32_t areaType;  // 请求的前端网络分区类型
    uint32_t proxyType;
    uint32_t reserver1;
    virtual void marshal(Pack &pak) const {
        pak << svrType << areaType << proxyType << reserver1;
    }
    virtual void unmarshal(const Unpack &pak) {
        pak >> svrType >> areaType >> proxyType >> reserver1;
    }
};


struct PMSCSubscribeAppDaemon2 : public Marshallable
{
    enum{uri = (2515 << 8 | protocol::SESSION_SVID)};
    uint32_t serverId;   // serverId
    uint16_t port;       // voice call, media server, 
    uint16_t controlPort;// 控制台端口
    uint32_t sessionSvnV;//svn 版本号
    uint32_t groutId;
    std::string sessionV;//session程序名字
    std::vector<uint16_t> services;
    uint32_t reserver1; 
    uint32_t reserver2;
    virtual void marshal(Pack &p) const {
        p << serverId << port << controlPort << sessionSvnV << groutId << sessionV;
        marshal_container(p, services);
        p  << reserver1 << reserver2;
    }
    virtual void unmarshal(const Unpack &up) {
        up >> serverId >> port >> controlPort >> sessionSvnV >> groutId >> sessionV;
        unmarshal_container(up, std::back_inserter(services));
        up>> reserver1 >> reserver2;
    }
};


struct PMSCPingAppDaemon2 : public Marshallable
{
    enum{uri = (2516 << 8 | protocol::SESSION_SVID)};
    uint32_t serverId;   // serverId
    uint32_t metric;     //权值，暂时填ms数量
    uint16_t consultStatus;
    uint16_t backupStatus;
    uint32_t serGrpId;
    uint32_t totalUser;
    uint32_t reserver1;
    uint32_t reserver2;
    std::vector<ChannelInfo2> sinfos;
    map<uint16_t, uint32_t> srvInfo;

    virtual void marshal(Pack &p) const {
        p << serverId << metric << consultStatus << backupStatus << serGrpId 
            << totalUser << reserver1 << reserver2;
        marshal_container(p, sinfos);
        marshal_container(p, srvInfo);
    }
    virtual void unmarshal(const Unpack &up) {
        up >> serverId >> metric >> consultStatus >> backupStatus >> serGrpId 
            >> totalUser >> reserver1 >> reserver2;
        unmarshal_container(up, std::back_inserter(sinfos));
        unmarshal_container(up, std::inserter(srvInfo, srvInfo.end()));
    }
};
//-----------------------------------------------------------------------------
// MS-AppDaemon interfaces
struct MscInfo : public Marshallable
{
  uint32_t serverid;
  uint32_t metric;
  uint16_t port; // 端口
  map<uint32_t, uint32_t> ipInfo;      // MSC IP
  virtual void marshal(Pack &pak) const {
    pak << serverid << metric << port;
    marshal_container(pak, ipInfo);
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> serverid >> metric  >> port;
    unmarshal_container(pak, std::inserter(ipInfo, ipInfo.end()));
  }
};

struct PConnectMscRequest : public Marshallable
{
  enum{uri = (293 << 8 | protocol::SESSION_SVID)};
  std::vector<MscInfo> mscs;
  uint16_t serviceType;  // Service Type
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &pak) const {
    marshal_container(pak, mscs);
    pak << serviceType << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &pak) {
    unmarshal_container(pak, std::back_inserter(mscs));
    pak >> serviceType >> reserver1 >> reserver2;
  }
};

struct PAddMSCInfo : public Marshallable
{
  enum{uri = (297 << 8 | protocol::SESSION_SVID)};
  MscInfo info;
  uint32_t reserver1;
  uint32_t reserver2;
  virtual void marshal(Pack &pak) const {
    info.marshal(pak);
    pak << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &pak) {
    info.unmarshal(pak);
    pak >> reserver1 >> reserver2;
  }
};

struct PSyncMSCInfo : public Marshallable
{
    enum{uri = (298 << 8 | protocol::SESSION_SVID)};
    vector<MscInfo> infos;
    uint32_t reserver1;
    uint32_t reserver2;
    virtual void marshal(Pack &pak) const {
        marshal_container(pak, infos); 
        pak << reserver1 << reserver2;
    }
    virtual void unmarshal(const Unpack &pak) {
        unmarshal_container(pak, std::back_inserter(infos));
        pak >> reserver1 >> reserver2;
    }
};

struct PMSRegisterDeamon : public Marshallable
{
    enum{uri = (22045 << 8 | protocol::SESSION_SVID)};
    uint64_t proxyId;
    uint32_t consolePort;
    uint32_t proxytype;
    uint32_t svnver; // svn版本
    string   proxyVersion;
    uint32_t sessGrpId; // not used currently, for future use

    virtual void marshal(Pack &pak) const
    {
        pak << proxyId << consolePort << proxytype
            << svnver << proxyVersion << sessGrpId;
    }

    virtual void unmarshal(const Unpack &pak)
    {
        pak >> proxyId >> consolePort >> proxytype
            >> svnver >> proxyVersion >> sessGrpId;
    }
};

struct PMSRegisterDeamonRes : public Marshallable
{
    enum{uri = (296 << 8 | protocol::SESSION_SVID)};
    uint32_t ctlIp;  // 前端电信Ip
    uint32_t cncIp;  // 前端网通Ip
    uint32_t groupId; // groupId
    uint32_t isp; // ISP

    virtual void marshal(Pack &pak) const
    {
        pak << ctlIp << cncIp << groupId << isp;
    }

    virtual void unmarshal(const Unpack &pak)
    {
        pak >> ctlIp >> cncIp >> groupId >> isp;
    }
};

struct ConnectMscStatus : public Marshallable
{
  uint32_t serverid;
  uint8_t  status; // 0 - disconnected; 1 - connected

  virtual void marshal(Pack &pak) const
  {
      pak << serverid << status;
  }

  virtual void unmarshal(const Unpack &pak)
  {
      pak >> serverid >> status;
  }
};

struct PMSPingDaemon : public Marshallable
{
  enum{ uri = (22046 << 8 | protocol::SESSION_SVID ) };
  uint64_t proxyId;
  uint8_t  kerStatus; // kernel module status: 0 running , 1 fail
  uint8_t status; // 0 - IDLE, 1 - STANDBY, 2 - BUSY
  uint32_t proxyType; // 0 - signal, 1 master media , 2 slave media
  uint32_t mediaUser;
  uint16_t toClientLossRate;
  uint16_t fromClientLossRate;
  uint32_t virtualMediaUser;
  uint32_t channelNum;
  uint64_t signalRelayId;
  uint32_t signalRelayVersion;
  uint16_t serviceType;         // 新增
  std::vector<ConnectMscStatus> mscStatus;

  virtual void marshal( Pack &pk ) const
  {
    pk << proxyId << kerStatus << status << proxyType << mediaUser
      << toClientLossRate << fromClientLossRate
      << virtualMediaUser << channelNum << signalRelayId
      << signalRelayVersion << serviceType;

    marshal_container(pk, mscStatus);
  }
  virtual void unmarshal( const Unpack& up )
  {
    up >> proxyId >> kerStatus >> status >> proxyType >> mediaUser
      >> toClientLossRate >> fromClientLossRate
      >> virtualMediaUser >> channelNum >> signalRelayId
      >> signalRelayVersion >> serviceType;

    unmarshal_container(up, std::inserter(mscStatus, mscStatus.end()));
  }
};


struct PMSPingDaemonRes : public Marshallable
{
    enum{uri = (295 << 8 | protocol::SESSION_SVID)};
    uint32_t groupBandwidth;
    uint32_t reserver2;
    virtual void marshal(Pack &pak) const
    {
        pak << groupBandwidth << reserver2;
    }
    virtual void unmarshal(const Unpack &pak)
    {
        pak >> groupBandwidth >> reserver2;
    }
};

struct PRemoveMsc : public Marshallable
{
  enum{uri = (294 << 8 | protocol::SESSION_SVID)};
  uint32_t serverid;
  virtual void marshal(Pack &pak) const {
    pak << serverid;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> serverid;
  }
};
// end MS-AppDaemon interfaces
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// begin VoiceCall-AppDaemon interfaces
struct VoiceCallInfo
{
    Ip ip;
    uint32_t serverId;
    uint32_t groupId;
    uint16_t listenPort;
    uint16_t consolePort;
    uint8_t status;
    uint32 serviceType;
    uint32_t svnVersion;
    std::string procName;
};

struct PVCRegisterAppDaemon : public Marshallable
{
    enum{uri = (2610 << 8 | protocol::SESSION_SVID)};
    uint32_t serverId;
    uint16_t listenPort;
    uint16_t consolePort;
    uint32_t svnVersion;
    std::string procName;
    uint32_t serviceType;
    uint32_t groupId;
    uint32_t reserver2;
    virtual void marshal(Pack &p) const {
        p << serverId << listenPort << consolePort ;
        p << svnVersion << procName << serviceType << groupId << reserver2;
    }
    virtual void unmarshal(const Unpack &up) {
      up >> serverId >> listenPort >> consolePort ;
      up >> svnVersion >> procName >> serviceType >> groupId >> reserver2;
    }
};

struct PVCPingAppDaemon : public Marshallable
{
    enum{uri = (2611 << 8 | protocol::SESSION_SVID)};
    uint32_t serverId;   // serverId
    uint8_t  status;

    virtual void marshal(Pack &p) const {
        p << serverId << status;
    }
    virtual void unmarshal(const Unpack &up) {
        up >> serverId >> status;
    }
};

struct PVCPingAppDaemonRes : public Marshallable
{
    enum{uri = (2612 << 8 | protocol::SESSION_SVID)};

    virtual void marshal(Pack &p) const {
    }
    virtual void unmarshal(const Unpack &up) {
    }
};

struct PVCStatus : public Marshallable
{
    enum{uri = (2613 << 8 | protocol::SESSION_SVID)};
    uint32_t serverId;   // serverId
    uint8_t  status;
    uint32_t online_users;
    uint32_t reqch_count;
    uint32_t reqch_failure;
    uint32_t joinch_count;
    uint32_t joinch_failure;
    uint32_t joinch_notexist;
    uint32_t leavech_count;
    uint32_t leavech_notexist;
    uint32_t dropch_count;
    uint32_t dropch_notexist;
    uint32_t online_sessions;
    uint32_t msreq_succeed;
    uint32_t msreq_timeout;
    uint32_t msreq_failure;
    uint32_t reqSidTimeout;
    uint32_t reqUidTimeout;

    virtual void marshal(Pack &p) const {
        p << serverId << status << online_users << reqch_count << reqch_failure
          << joinch_count << joinch_failure << joinch_notexist << leavech_count 
          << leavech_notexist << dropch_count << dropch_notexist << online_sessions
          << msreq_succeed << msreq_timeout << msreq_failure << reqSidTimeout << reqUidTimeout;
    }
    virtual void unmarshal(const Unpack &up) {
        up >> serverId >> status >> online_users >> reqch_count >> reqch_failure
           >> joinch_count >> joinch_failure >> joinch_notexist >> leavech_count 
           >> leavech_notexist >> dropch_count >> dropch_notexist >> online_sessions
           >> msreq_succeed >> msreq_timeout >> msreq_failure >> reqSidTimeout >> reqUidTimeout;
    }
};

struct PVCStatus2 : public PVCStatus
{
    enum{uri = (2614 << 8 | protocol::SESSION_SVID)};
    std::vector<uint32_t> online;
    std::map<uint32_t, uint32_t> leave_users;

    virtual void marshal(Pack &p) const {
        PVCStatus::marshal(p);
        marshal_container(p, online);
        marshal_container(p, leave_users);
    }
    virtual void unmarshal(const Unpack &up) {
        PVCStatus::unmarshal(up);
        unmarshal_container(up, std::back_inserter(online));
        unmarshal_container(up, std::inserter(leave_users, leave_users.begin()));
    }
};

//------------------------------------------------------------------------------
struct IPCollisionInfo: public Marshallable {
  uint32_t sid;
  uint32_t uid;
  uint32_t nMediaIP;
  uint32_t nSignalIP;
  virtual void marshal(Pack &p) const {
    p << sid << uid << nMediaIP << nSignalIP;
  }
  virtual void unmarshal(const Unpack &up) {
    up >> sid >> uid >> nMediaIP >> nSignalIP;
  }
};

struct PIPCollisionReport: public Marshallable {
  enum {uri = (2400 << 8 | protocol::SESSION_SVID)};
  std::vector<struct IPCollisionInfo> vecCollisionInfos;
  virtual void marshal(Pack &p) const {
    marshal_container(p, vecCollisionInfos);
  }
  virtual void unmarshal(const Unpack &up) {
    unmarshal_container(up, std::back_inserter(vecCollisionInfos));
  }
};
// end VoiceCall-AppDaemon interfaces
//-----------------------------------------------------------------------------
struct VideoUserPkgLostResult: public Marshallable
{
  uint32_t uid;
  uint32_t appid;
  uint32_t topSid;
  uint32_t ip;

  uint16_t upSentCount;
  uint16_t upRecvCount;
  uint16_t downSentCount;
  uint16_t downRecvCount;

  uint16_t upVideoSend;
  uint16_t upVideoLoss;

  uint16_t videoPlayCount;
  uint16_t videoLossCount;
  uint32_t videoDelay;
  uint16_t voicePlayCount;
  uint16_t voiceLossCount;
  uint32_t voiceDelay;

  uint16_t userRtt;
  uint16_t talkRtt;
  uint16_t userICMPRtt;
  virtual void marshal(Pack& pk) const
  {
    pk << uid << appid << topSid << ip
      << upSentCount << upRecvCount << downSentCount << downRecvCount
      << upVideoSend << upVideoLoss << videoPlayCount << videoLossCount << videoDelay
      << voicePlayCount << voiceLossCount << voiceDelay
      << userRtt << talkRtt << userICMPRtt;
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> uid >> appid >> topSid >> ip
      >> upSentCount >> upRecvCount >> downSentCount >> downRecvCount
      >> upVideoSend >> upVideoLoss >> videoPlayCount >> videoLossCount >> videoDelay
      >> voicePlayCount >> voiceLossCount >> voiceDelay
      >> userRtt >> talkRtt >> userICMPRtt;
  }
};

struct PVideoClientPkgStaticResult : public Marshallable
{
  enum{ uri = (10067 << 8 | protocol::SESSION_SVID ) };

  uint64_t                        fromProxyId;
  uint32_t                        timeStamp;
  std::map<uint32_t, uint32_t> dataStatic;
  std::vector<VideoUserPkgLostResult> userPkgResult;

  virtual void marshal(Pack &p) const
  {
    p << fromProxyId << timeStamp ;
    marshal_container(p, dataStatic);
    marshal_container(p, userPkgResult);
  }

  virtual void unmarshal(const Unpack &p)
  {
    p >> fromProxyId >> timeStamp;
    unmarshal_container(p, std::inserter(dataStatic, dataStatic.begin()));
    unmarshal_container(p, std::back_inserter(userPkgResult));
  }
};

typedef ZipMarshal<PVideoClientPkgStaticResult, 10068 << 8 | protocol::SESSION_SVID> PVideoClientPkgStaticResultZip;

struct PVideoClientPkgStaticResult2 : public Marshallable
{
  enum{ uri = (10070 << 8 | protocol::SESSION_SVID ) };

  uint64_t                        fromProxyId;
  uint32_t                        timeStamp;
  std::map<uint32_t, uint32_t> dataStatic;
  std::map<uint32_t, uint32_t> sendStatic;
  std::map<uint32_t, uint32_t> recvStatic;
  std::vector<VideoUserPkgLostResult> userPkgResult;

  virtual void marshal(Pack &p) const
  {
    p << fromProxyId << timeStamp ;
    marshal_container(p, dataStatic);
    marshal_container(p, sendStatic);
    marshal_container(p, recvStatic);
    marshal_container(p, userPkgResult);
  }

  virtual void unmarshal(const Unpack &p)
  {
    p >> fromProxyId >> timeStamp;
    unmarshal_container(p, std::inserter(dataStatic, dataStatic.begin()));
    unmarshal_container(p, std::inserter(sendStatic, sendStatic.begin()));
    unmarshal_container(p, std::inserter(recvStatic, recvStatic.begin()));
    unmarshal_container(p, std::back_inserter(userPkgResult));
  }
};

typedef ZipMarshal<PVideoClientPkgStaticResult2, 10071 << 8 | protocol::SESSION_SVID> PVideoClientPkgStaticResult2Zip;

struct PMutilOpenUserStat: public Marshallable
{
  enum{uri = (18050 << 8 | protocol::SESSION_SVID)};
  uint32_t serverid;
  uint32_t topSid;
  uint32_t ip;
  std::set<uint32_t> uids;
  uint32_t threshold;
  virtual void marshal(Pack &pk) const
  {
    pk << serverid << topSid << ip << threshold;
    marshal_container(pk, uids);
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> serverid >> topSid >> ip >> threshold;
    unmarshal_container(up, std::inserter(uids, uids.end()));
  }
};

struct PTrafficStat: public Marshallable
{
  enum{uri = (18051 << 8 | protocol::SESSION_SVID)};
  uint32_t serverid;
  std::map<uint32_t, uint32_t> tUp;
  std::map<uint32_t, uint32_t> tDown;
  virtual void marshal(Pack &pk) const
  {
    pk << serverid;
    marshal_container(pk, tUp);
    marshal_container(pk, tDown);
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> serverid;
    unmarshal_container(up, std::inserter(tUp, tUp.end()));
    unmarshal_container(up, std::inserter(tDown, tDown.end()));
  }
};


struct ChannelInfo3 : public Marshallable {
  uint32_t appid;
  uint32_t sid;
  uint32_t users;
  virtual void marshal(Pack &pak) const {
    pak << appid << sid << users;
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> appid >> sid >> users;
  }
};
struct StatisticsServerInfo : public Marshallable
{
  uint64_t statisticsId;
  uint32_t servicePort;
  uint32_t controlPort; 
  uint32_t reserver;
  map<uint32_t, uint32_t> ipInfo;
  virtual void marshal(Pack &pak) const {
    pak << statisticsId << servicePort << controlPort << reserver;
    marshal_container(pak, ipInfo);
  }
  virtual void unmarshal(const Unpack &pak) {
    pak >> statisticsId >> servicePort >> controlPort  >> reserver;
    unmarshal_container(pak, std::inserter(ipInfo, ipInfo.begin()));
  }
};

struct PStatisticServerReg: public Marshallable
{
    enum{uri = (10600 << 8 | protocol::SESSION_SVID)};
    uint64_t statisticsId;
    uint32_t servicePort;
    uint32_t controlPort;
    uint32_t reserver;
    virtual void marshal(Pack &p) const {
      p << statisticsId << servicePort << controlPort << reserver;
    }
    virtual void unmarshal(const Unpack &up) {
      up >> statisticsId >> servicePort >> controlPort >> reserver;
    }
};

struct PStatisticServerRegRes: public Marshallable
{
    enum{uri = (10601 << 8 | protocol::SESSION_SVID)};
    uint32_t reserver1;
    uint32_t reserver2;
    virtual void marshal(Pack &pak) const {
      pak << reserver1 << reserver2;
    }
    virtual void unmarshal(const Unpack &pak) {
      pak >> reserver1 >> reserver2;
    }
};

struct PStatisticServerPing: public Marshallable
{
    enum{uri = (10602 << 8 | protocol::SESSION_SVID)};
    uint32_t time;
    virtual void marshal(Pack &pak) const {
      pak << time;
    }
    virtual void unmarshal(const Unpack &pak) {
      pak >> time;
    }
};

struct PStatisticServerPingRes: public PStatisticServerPing
{
    enum{uri = (10603 << 8 | protocol::SESSION_SVID)};
};

struct PGetStatisticsServerList: public Marshallable
{
    enum{uri = (10604 << 8 | protocol::SESSION_SVID)};
    uint32_t sessGrp;
    uint32_t reserver;
    virtual void marshal(Pack &p) const {
      p << sessGrp << reserver;
    }
    virtual void unmarshal(const Unpack &up) {
      up >> sessGrp >> reserver;
    }
};

struct PGetStatisticsServerListRes: public Marshallable
{
    enum{uri = (10605 << 8 | protocol::SESSION_SVID)};
    std::vector<StatisticsServerInfo> statisticsList;
    virtual void marshal(Pack &p) const {
      marshal_container(p, statisticsList);
    }
    virtual void unmarshal(const Unpack &up) {
      unmarshal_container(up, std::back_inserter(statisticsList));
    }
};

struct PProxy2StatisticsPing: public Marshallable
{
    enum{uri = (10606 << 8 | protocol::SESSION_SVID)};
    uint64_t proxyId;
    uint32_t sessGrp;
    uint32_t groupId;
    uint32_t areaType;
    virtual void marshal(Pack &p) const {
      p << proxyId << sessGrp << groupId << areaType;
    }
    virtual void unmarshal(const Unpack &up) {
      up >> proxyId >> sessGrp >> groupId >> areaType;
    }
};

struct PProxy2StatisticsPingRes: public Marshallable
{
    enum{uri = (10607 << 8 | protocol::SESSION_SVID)};
    virtual void marshal(Pack &p) const {}
    virtual void unmarshal(const Unpack &up) {}
};

struct PStatisticsControl: public Marshallable
{
    enum{uri = (10608 << 8 | protocol::SESSION_SVID)};
    std::map<uint32_t, uint32_t> app2Status;

    virtual void marshal(Pack &p) const
    {
      marshal_container(p, app2Status);
    }

    virtual void unmarshal(const Unpack &p)
    {
      unmarshal_container(p, std::inserter(app2Status, app2Status.begin()));
    }   
};

struct VideoAppUserStatic: public Marshallable
{
  uint32_t appid;
  uint32_t send;
  uint32_t recv;
  uint32_t total;
  uint32_t anchor;
  uint32_t audience;
  VideoAppUserStatic() 
    : appid(0)
    , send(0)
    , recv(0)
    , total(0)
    , anchor(0)
    , audience(0)
    { }
  virtual void marshal(Pack &p) const {
    p << appid << send << recv <<  total << anchor << audience;
  }
  virtual void unmarshal(const Unpack &up) {
    up >> appid >> send >> recv >> total >> anchor >> audience;
  }
};

struct PVideoStatisticsReport: public Marshallable
{
  enum{uri = (10609 << 8 | protocol::SESSION_SVID)};
  uint64_t fromProxyId;
  uint32_t groupId;
  uint32_t timeStamp;
  std::map<uint32_t, VideoAppUserStatic> appUserStatic;

  virtual void marshal(Pack &p) const
  {
    p << fromProxyId << groupId << timeStamp ;
    marshal_container(p, appUserStatic);
  }

  virtual void unmarshal(const Unpack &p)
  {
    p >> fromProxyId >> groupId >> timeStamp;
    unmarshal_container(p, std::inserter(appUserStatic, appUserStatic.begin()));
  }   
};
  struct PQueryChannelSessionLocation: public Marshallable
  {
    enum{uri = (15000 << 8 | protocol::SESSION_SVID)};
    uint32_t sid;
    // 扩展json
    std::string expand;
    virtual void  marshal( Pack& pk) const
    {
      pk << sid << expand;
    }

    virtual void unmarshal(const Unpack& pk ) 
    {
      pk >> sid >> expand;
    }
  };

  struct PQueryChannelSessionLocationRes: public Marshallable
  {
    enum{uri = (15001 << 8 | protocol::SESSION_SVID)};
    uint32_t status;//0表示成功 ,其它表示未创建或者其它错误
    uint32_t sid;
    uint32_t server_id;
    uint64_t cnc_ip;
    uint64_t ctl_ip;
    uint16_t port[4];

    // 扩展json
    std::string expand;
    virtual void  marshal( Pack& pk) const
    {
      pk << status << sid << server_id << cnc_ip << ctl_ip;
      pk << port[0] << port[1] << port[2] << port[3];
      pk << expand;
    }

    virtual void unmarshal( const Unpack& pk )
    {
      pk >> status >> sid >> server_id >> cnc_ip >> ctl_ip;
      pk >> port[0] >> port[1] >> port[2] >> port[3];
      pk >> expand;
    }
  };

struct PLimitIpInfo: public Marshallable
{
  enum{uri = (2801 << 8 | protocol::SESSION_SVID)};
  std::set<uint32_t> banIps;
  uint32_t reserver1;
  uint32_t reserver2;

  PLimitIpInfo(): reserver1(0), reserver2(0) {}

  virtual void marshal(Pack &pk) const
  {
    marshal_container(pk, banIps);
    pk << reserver1 << reserver2;
  }
  virtual void unmarshal(const Unpack &up)
  {
    unmarshal_container(up, std::inserter(banIps, banIps.end()));
    up >> reserver1 >> reserver2;
  }
};

struct SignalUser: public Marshallable
{
  uint32_t topSid;
  uint32_t subSid;
  uint32_t uid;
  uint32_t ip;
  virtual void marshal(Pack &pk) const
  {
    pk << topSid << subSid << uid << ip;
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> topSid >> subSid >> uid >> ip;
  }
};

struct PSignalInfoStat: public Marshallable
{
  enum{uri = (2802 << 8 | protocol::SESSION_SVID)};
  uint64_t proxyId;
  std::vector<SignalUser> sus;
  virtual void marshal(Pack &pk) const
  {
    pk << proxyId;
    marshal_container(pk, sus);
  }
  virtual void unmarshal(const Unpack &up)
  {
    up >> proxyId;
    unmarshal_container(up, std::back_inserter(sus));
  }
};

/*********************************************************************/
struct PWriteToDBPingPackage: public Marshallable
{
  enum{uri = (1277 << 8 | protocol::SESSION_SVID)};

  uint64_t writeToDB_clientID;

  virtual void marshal(Pack &pak) const
  {
    pak << writeToDB_clientID;
  }

  virtual void unmarshal(const Unpack &pak)
  {
    pak >> writeToDB_clientID;
  }
};

struct PProxyInformation: public Marshallable
{
  enum{uri = (1276 << 8 | protocol::SESSION_SVID)};

  uint32_t now;
  uint64_t signal_tcp_send;
  uint64_t app_data_send;
  uint64_t media_tcp_send;
  uint64_t media_udp_send;
  uint64_t text_to_user;
  uint64_t text_to_proxy;
  uint64_t voice_to_user;
  uint64_t voice_to_proxy;
  uint64_t client_voice;
  uint64_t client_text;
  uint64_t valid_client_voice;
  uint64_t app_data_recv;
  uint64_t app_packet;

  virtual void marshal(Pack &pak) const
  {
    pak << now << signal_tcp_send << app_data_send << media_tcp_send << media_udp_send << text_to_user << text_to_proxy 
        << voice_to_user<< voice_to_proxy << client_voice << client_text << valid_client_voice << app_data_recv << app_packet;
  }

  virtual void unmarshal(const Unpack &pak)
  {
    pak >> now >> signal_tcp_send >> app_data_send >> media_tcp_send >> media_udp_send >> text_to_user >> text_to_proxy
        >> voice_to_user    >> voice_to_proxy >> client_voice >> client_text >> valid_client_voice >> app_data_recv >> app_packet;
  }
};

struct PWriteDBRegist: public Marshallable
{
  enum{uri = (1275 << 8 | protocol::SESSION_SVID)};

  uint64_t userID;

  virtual void marshal(Pack &pak) const
  {
    pak << userID;
  }

  virtual void unmarshal(const Unpack &pak)
  {
    pak >> userID;
  }
};

struct PServeridInfor: public Marshallable
{
  //enum{uri = (1278 << 8 | protocol::SESSION_SVID)};

  uint32_t    myServerId;
  string      CTL_address;
  string      CNC_address;
  uint16_t    port[4];
  uint16_t    isMaster;
  uint32_t    peerSessSrvId;
  uint32_t    controlPort;
  uint32_t    doubleUser;
  uint32_t    totalUser;
  string      sessionV;
  uint32_t    sessionSvnV;
  uint32_t    backupStatus;
  uint32_t    sessGrpId;    

  virtual void marshal(Pack &pak) const
  {
    pak << myServerId    << CTL_address << CNC_address << port[0]   << port[1]  << port[2] << port[3] << isMaster 
        << peerSessSrvId << controlPort << doubleUser  << totalUser << sessionV << sessionSvnV << backupStatus << sessGrpId;
  }

  virtual void unmarshal(const Unpack &pak)
  {
    pak >> myServerId    >> CTL_address >> CNC_address >> port[0]   >> port[1]  >> port[2]     >> port[3]      >> isMaster
        >> peerSessSrvId >> controlPort >> doubleUser  >> totalUser >> sessionV >> sessionSvnV >> backupStatus >> sessGrpId;
  }
};

struct PServeridInforList: public Marshallable
{
  enum{uri = (1278 << 8 | protocol::SESSION_SVID)};

  bool clear_table;
  std::vector<PServeridInfor> serverID_infor;

  PServeridInforList(): clear_table(false) { }

  virtual void marshal(Pack &pak) const
  {
    pak << clear_table;
    marshal_container(pak, serverID_infor);
  }

  virtual void unmarshal(const Unpack &pak)
  {
    pak >> clear_table;
    unmarshal_container(pak, std::back_inserter(serverID_infor));
  }
};

struct PVSProxyInfor: public Marshallable
{
  //enum{uri = (1279 << 8 | protocol::SESSION_SVID)};

  uint64_t    proxy_Id;
  uint32_t    isp_type;
  uint32_t    area_type;
  string      proxy_IP;
  uint32_t    console_port;
  uint32_t    server_Id;
  uint32_t    delegate_serverId;
  uint32_t    status;
  uint32_t    users;
  uint32_t    signal_users;
  uint32_t    in_bound_package_loss;
  uint32_t    out_bound_package_loss;
  uint32_t    proxy_type;
  uint32_t    svn_version;
  uint32_t    route_Xfer;
  uint32_t    route_incoming;
  string      data;
  uint64_t    relayId;
  uint32_t    channel_number;
  uint32_t    peer_proxys;       //***原来程序中没有此项
  uint32_t    session_group_Id;
  uint32_t    group_Id;
  uint16_t    kernel_status;
  uint16_t    service_type;

  virtual void marshal(Pack &pak) const
  {
    pak << proxy_Id   << isp_type  << area_type << proxy_IP   << console_port << server_Id     << delegate_serverId << status  << users << signal_users 
        << in_bound_package_loss  << out_bound_package_loss   << proxy_type   << svn_version   << route_Xfer << route_incoming << data  << relayId
        << channel_number << peer_proxys << session_group_Id  << group_Id     << kernel_status << service_type;
  }

  virtual void unmarshal(const Unpack &pak)
  {
    pak >> proxy_Id   >> isp_type  >> area_type >> proxy_IP  >> console_port >> server_Id   >> delegate_serverId >> status  >> users >> signal_users 
        >> in_bound_package_loss   >> out_bound_package_loss >> proxy_type   >> svn_version >> route_Xfer >> route_incoming >> data  >> relayId
        >> channel_number >> peer_proxys >> session_group_Id >> group_Id >> kernel_status >> service_type;
  }
};

struct PVSProxyInforList: public Marshallable
{
  enum{uri = (1279 << 8 | protocol::SESSION_SVID)};

  bool clear_table;
  std::vector<PVSProxyInfor> proxy_infor;

  PVSProxyInforList(): clear_table(false) { }

  virtual void marshal(Pack &pak) const
  {
    pak << clear_table;
    marshal_container(pak, proxy_infor);
  }

  virtual void unmarshal(const Unpack &pak)
  {
    pak >> clear_table;
    unmarshal_container(pak, std::back_inserter(proxy_infor));
  }
};
/*********************************************************/

struct PStaticServerRegister : public Marshallable
{
    enum { uri = (911 << 8 | protocol::AUDIO_SVID)};

    uint64_t serverId;  // ip + console port
    std::vector<uint32_t> monitorUris;

    virtual void marshal( Pack &pk ) const
    {
        pk << serverId;
        marshal_container(pk, monitorUris);
    }
    virtual void unmarshal(const Unpack& up)
    {
        up >> serverId;
        unmarshal_container(up, std::back_inserter(monitorUris));
    }
};

struct PStaticServerRegisterRes : public Marshallable
{
    enum { uri = (912 << 8 | protocol::AUDIO_SVID)};
    uint64_t serverId;

    virtual void marshal( Pack &pk ) const
    {
        pk << serverId;
    }
    virtual void unmarshal(const Unpack& up)
    {
        up >> serverId;
    }
};

struct PStaticMgrRegister2 : public Marshallable
{
  enum {uri = (500 << 8) | protocol::CATALOG_SVID};

  std::vector<uint32_t> uriVec;
  virtual void marshal(Pack &p) const {
    marshal_container(p, uriVec);
  }
  virtual void unmarshal(const Unpack &p) {
    unmarshal_container(p, std::back_inserter(uriVec));
  }
};

struct PStaticServerPing : public Voidmable
{
    enum { uri = (913 << 8 | protocol::AUDIO_SVID)};
};

struct PStaticServerPingRes : public Voidmable
{
    enum { uri = (914 << 8 | protocol::AUDIO_SVID)};
};

enum StaticKey
{
        // 音频/视频共用(此区域的项,用户上报全部是总累计值,前端发给统计进程时计算成一周期的结果)
        LINK_UP_SEND             = 1 ,   // 上行链路发包数
        LINK_UP_RECV             = 2 ,   // 上行链路收包数(前端统计)
        LINK_DOWN_SEND           = 3 ,   // 下行链路发包总数(前端统计)
        LINK_DOWN_RECV           = 4 ,   // 下行链路收包总数

        UP_PACKET_SEND_NODUP     = 5 ,   // 上行视频/音频发送有效包数，去重
        UP_PACKET_SEND_TOTAL     = 6 ,   // 上行视频/音频发包总数，不去重

        UP_PACKET_RECV_NODUP     = 7 ,   // 上行视频/音频接收有效包数，去重(前端统计)
        UP_PACKET_RECV_TOTAL     = 8 ,   // 上行视频/音频接收包总数，不去重(前端统计)

        DOWN_PACKET_SEND_NODUP   = 9 ,   // 下行视频/音频收有效包数，去重(前端统计)
        DOWN_PACKET_SEND_TOTAL   = 10 ,  // 下行视频/音频收包总数，不去重(前端统计)
        DOWN_PACKET_RECV_NODUP   = 11 ,  // 下行视频/音频收有效包数，去重
        DOWN_PACKET_RECV_TOTAL   = 12 ,  // 下行视频/音频收包总数，不去重

        //(此区域的项,用户上报是一周期累计值)
        FRAME_PLAY               = 20 ,  // 视频/音频播放帧数
        FRAME_LOSS               = 21 ,  // 视频/音频丢失帧数
        FRAME_DISCARD            = 22 ,  // 视频/音频丢弃帧数

        // 视频统计项

        VIDEO_PACKET_SEND_NOACK  = 25 ,  // 视频包发送但是未收到ACK包数
        SEND_QUEUE_AVG_LEN       = 26 ,  // 发送队列的平均长度
        SEND_QUEUE_MAX_LEN       = 27 ,  // 发送队列的最大长度
        SEND_WAIT_AVG_TIME       = 28 ,  // 包发送等待时间的平均值
        SEND_WAIT_MAX_TIME       = 29 ,  // 包发送等待时间的最大值
        RTO_MAX                  = 30 ,  // 最大RTO
        RTO_MIN                  = 31 ,  // 最小RTO
        RTO_AVG                  = 32 ,  // 平均RTO
        SEND_CODE_RATE           = 33 ,  // 发送码率
        RECV_CODE_RATE           = 34 ,  // 发送码率
        ASM_QUEUE_AVG_LEN        = 35 ,  // 组帧队列大小的平均值
        JITTER_AVG_LEN           = 36 ,  // 视频/音频Jitter平均长度
        JITTER_MAX_LEN           = 37 ,  // 视频/音频Jitter最大长度

        // 音频统计项
        STOPPED_PLAY_COUNT       = 40 ,  // 音频播放停止次数
        AUDIO_CALL_TIME          = 41 ,  // 音频播放时长
        ULP                      = 42 ,  // 非条件丢包率
        CLP                      = 43 ,  // 条件丢包率
        CONTINUOUS_LOSS_1        = 44 ,  // 丢包模型，连续丢一个包的次数
        CONTINUOUS_LOSS_2        = 45 ,  // 丢包模型，连续丢两个包的次数
        CONTINUOUS_LOSS_3        = 46 ,  // 丢包模型，连续丢三个包的次数
        CONTINUOUS_LOSS_4        = 47 ,  // 丢包模型，连续丢四个包的次数f
        CONTINUOUS_LOSS_THAN_5   = 48 ,  // 丢包模型，连续丢五个包及以上的次数

        //其它项
        CPU_PEAK_USAGE           = 61 ,  // CPU最高占用率
        MEM_USAGE                = 62 ,  // 内存占用大小
        TOTAL_SEND_TRAFFIC       = 63 ,  // 通话上行流量
        TOTAL_RECV_TRAFFIC       = 64 ,  // 通话下行流量
        TOTAL_CALL_TIME          = 65 ,  // 通话总时长
        CALL_ESTABLISH_TIME      = 66 ,  // 通话建立时间
        NETWORK_TYPE             = 67    // 网络类型；0--WIFI, 1--GPRS, 2--3G
};

struct PMobileStatistic : public Marshallable
{
    enum { uri = (866 << 8 | protocol::SESSION_SVID) };

    uint32_t uid;
    std::map<uint16_t, uint32_t> statItems;

    virtual void marshal( Pack &pk ) const
    {
        pk << uid;
        marshal_container(pk, statItems);
    }
    virtual void unmarshal(const Unpack& up)
    {
        up >> uid;
        unmarshal_container(up, std::inserter(statItems, statItems.begin()));
    }
};

enum OnlineStatKey
{
  TCP_ONLINE_USER_NUM = 1    // 当前客户端只有TCP登录
};

struct PSS_OnlineStatic : public Marshallable
{
  enum {uri = (301 << 8) |107};
  std::map<uint32_t, uint32_t> staticItems;

  virtual void marshal(Pack &p) const
  {
    marshal_container(p, staticItems);
  }
  virtual void unmarshal(const Unpack &p)
  {
    unmarshal_container(p,std::inserter(staticItems, staticItems.begin()));
  }
};

struct AgentProtocol : public Marshallable {
  enum { uri = 3001 << 8 | 11 };

  uint64_t log_id_;
  uint16_t type_;
  uint64_t ts_;
  std::string data_;
  virtual void marshal(Pack & pk) const {
    pk << log_id_ << type_ << ts_  << data_;
  }

  virtual void unmarshal(const Unpack & up) {
    up >> log_id_ >> type_ >> ts_ >> data_;
  }

  virtual std::ostream & trace(std::ostream & os) const {
    return os << "class: AgentProtocol" << std::endl
      << "log_id_: " << log_id_ << std::endl
      << "type_: " << type_ << std::endl
      << "ts_: " << ts_ << std::endl
      << "data_.size(): " << data_.size() << std::endl
      << "data_: " << data_ << std::endl;
  }
};

struct PSS_IMActiveUserStatic: public Marshallable
{
  enum {uri = (302 << 8) |107};
  std::set<uint32_t> activeUser;

  virtual void marshal(Pack &p) const
  {
    marshal_container(p, activeUser);
  }
  virtual void unmarshal(const Unpack &p)
  {
    unmarshal_container(p,std::inserter(activeUser, activeUser.begin()));
    //unmarshal_container(p, std::back_inserter(activeUser));
  }
};

struct IMRegisteredUserInfo : public Marshallable
{
  uint64_t phone;
  uint32_t startTime;
  uint16_t diffTime;
  uint16_t errType; // 1 pin错误, 2 超时, 3短信发送失败,4 电话不存在
  uint32_t PINCode; //用户输入的验证码

  virtual void marshal(Pack &p) const
  {
    p << phone << startTime << diffTime << errType << PINCode ;
  }
  virtual void unmarshal(const Unpack &p)
  {
    p >> phone >> startTime >> diffTime >> errType >> PINCode ;
  }
};

struct PSS_YCRegisteredUserStatic: public Marshallable
{
  enum {uri = (1017 << 8) | protocol::LBS_SVID};
  std::vector<IMRegisteredUserInfo> registeredUser;

  virtual void marshal(Pack &p) const
  {
    marshal_container(p, registeredUser);
  }
  virtual void unmarshal(const Unpack &p)
  {
    unmarshal_container(p, std::back_inserter(registeredUser));
  }
};

/*
struct PSendPushMessageToPushServerReq : public Marshallable
{
    enum {uri = (2000 << 8) | 200};
    uint32_t uidfrom;
    uint32_t uidto;
    string message;
    virtual void marshal(Pack& p) const
    {
        p << uidfrom << uidto << message;
    }
    virtual void unmarshal(const Unpack& p)
    {
        p >> uidfrom >> uidto >> message;
    }
};

struct PSendPushMessageToPushServerRes : public Marshallable
{
    enum {uri = (2001 << 8) | 200};
    uint32_t opRes;
    virtual void marshal(Pack& p) const
    {
        p << opRes;
    }
    virtual void unmarshal(const Unpack& p)
    {
        p >> opRes;
    }
};
*/

/* add for ios push server */
struct PSendPushMessageToPushServerReq : public Marshallable
{
    enum {uri = (500 << 8) | 36};

    uint32_t uidfrom;
    uint32_t uidto;
    uint16_t type;
    uint32_t sid;
    uint32_t seqid;
    virtual void marshal(Pack &p) const
    {
        p << uidfrom << uidto << type << sid << seqid;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> uidfrom >> uidto >> type >> sid >> seqid;
    }
};

struct IPacketBase
{
    virtual ~IPacketBase(){}
};

struct RouterBase : public Marshallable, public IPacketBase
{
    std::string from;
    uint8_t ttl;
    uint32_t ruri;
    uint16_t resCode;
    std::string load;//最原始的消息包
    RouterBase():ttl(2), resCode(RES_SUCCESS){}

    virtual void marshal(Pack &pk) const
    {
        pk.push_uint8(ttl);
        pk << from << ruri << resCode;
        pk.push_varstr32(load.data(), load.size());
    }

    virtual void unmarshal(const Unpack &up)
    {
        ttl = up.pop_uint8();
        up >> from >> ruri >> resCode;
        load = up.pop_varstr32();
    }

    void packLoad(const Marshallable &obj)
    {
        PackBuffer pb;
        Pack pk(pb);
        pk << obj;
        load.assign(pk.data(), pk.size());
    }
};

/*struct PServerIdRouter : public RouterBase
{
    enum {uri = 130 << 8 | 11};
    uint32_t serverId;

    virtual void marshal(Pack &pk) const
    {
        RouterBase::marshal(pk);
        pk << serverId;
    }
    virtual void unmarshal(const Unpack &up)
    {
        RouterBase::unmarshal(up);
        up >> serverId;
    }
};

struct PRouter : public RouterBase
{
    enum {uri = 1 << 8 | 11};
    std::string to;

    virtual void marshal(Pack &pk) const
    {
        RouterBase::marshal(pk);
        pk << to;
    }
    virtual void unmarshal(const Unpack &up)
    {
        RouterBase::unmarshal(up);
        up >> to;
    }
};*/

struct PSS_ForwardToPeer
{
    /*enum {uri = (40 << 8) | 36};*/
    enum {uri = 6344};
};

struct PSS_ApplyInviteGroupChat
{
    /*enum { uri = (5 << 8) | 131 };*/
    enum {uri = 9859};
};

/*
enum CallStaticKey
{
    ENUM_CALL_STATIC_STOP_REASON = 0,          //通话结束原因EnumVoiceCallStopReason(主叫&被叫)
    ENUM_CALL_STATIC_REQ_TIME,                 //请求频道耗时(主叫)
    ENUM_CALL_STATIC_START_CALL_TIME,          //发送呼叫请求耗时(主叫)
    ENUM_CALL_STATIC_ALERT_TIME,               //收到被叫响铃耗时(主叫)
    ENUM_CALL_STATIC_START_CALL_RES_TIME,      //收到呼叫请求回复耗时(主叫)
    ENUM_CALL_STATIC_JOIN_TIME,                //加入频道耗时(被叫)
    ENUM_CALL_STATIC_LOGIN_MS_TIME,            //登录MediaServer耗时(主叫&被叫)
    ENUM_CALL_STATIC_FIRST_VOICE_TIME,         //收到第一个语音包耗时(主叫&被叫)
    ENUM_CALL_STATIC_ALL_TIME,                 //整个通话耗时(主叫&被叫)
};

enum EnumVoiceCallStopReason
{
    ENUM_DEFAULT = 0,
    ENUM_CONN_UNKNOW_REASON = 1,                          // 未知
    ENUM_VOICE_CALL_CONN_REQUEST_CHANNEL_FAILD,           // 请求频道失败
    ENUM_VOICE_CALL_CONN_REQ_TIMEOUT,                     // 请求对方超时未响应
    ENUM_VOICE_CALL_CONN_PEER_REJECT,                     // 对方拒绝了
    ENUM_VOICE_CALL_CONN_SELF_REJECT,                     // 你拒绝了
    ENUM_VOICE_CALL_CONN_SELF_EXIT,                       // 你终止了语音会话
    ENUM_VOICE_CALL_CONN_PEER_EXIT,                       // 对方终止了语音会话
    ENUM_VOICE_CALL_CONN_SELF_FAILD,                      // 自己连接频道超时
    ENUM_VOICE_CALL_CONN_PEER_FAILD,                      // 对方进入频道失败
    ENUM_VOICE_CALL_CONN_CONFLICT,                        // 重复的实例冲突了
    ENUM_VOICE_CALL_CONN_RECIVE_TIMEOUT,                  // 对方请求语音超时未处理
    ENUM_VOICE_CALL_CONN_SAME_HAS_EXIST,                  // 和同一个人的语音会话已经打开了
    ENUM_VOICE_CALL_CONN_PEER_NOT_EXIST,                  // 对方不在频道内(没进频道或者已经掉出)
};

struct PClientCallStaticPkg : public Marshallable
{
    enum{ uri = (2000 << 8 | protocol::AUDIO_SVID ) };
    uint32_t fromUid;  //用户uid
    uint32_t sid;      //频道id
    uint32_t appType;  //应用类型 1. 米聊 2. imp2p 3. yycall 4. 好记星
    uint16_t mediaType;//媒体类型 2. 音频 3. 音频+视频 6. 多人语音会话
    std::map<uint16_t, uint32_t>    callStatic; //CallStaticKey -> value
    uint32_t seqId;

    virtual void marshal(Pack &p) const
    {
        p << fromUid << sid << appType << mediaType;
        marshal_container(p, callStatic);
        p << seqId;
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> fromUid >> sid >> appType >> mediaType;
        unmarshal_container(p, std::inserter(callStatic, callStatic.begin()));
        if (p.size() >= 4)
        {
            p >> seqId;
        }
    }
};

struct PClientCallStaticPkgRes : public Marshallable
{
    enum{ uri = (2001 << 8 | protocol::AUDIO_SVID ) };
    uint16_t opRes;
    virtual void marshal(Pack &p) const
    {
        p << opRes;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> opRes;
    }
};
*/

enum CallStaticKey
{
    ENUM_CALL_STATIC_STOP_REASON = 0,                     // 通话结束原因EnumVoiceCallStopReason(主叫&被叫)
    ENUM_CALL_STATIC_REQ_CH_TIME = 1,                     // 请求频道时间(主叫)
    ENUM_CALL_STATIC_REQ_CH_RES_TIME = 2,                 // 请求频道收到回复(主叫)
    ENUM_CALL_STATIC_SEND_START_CALL_TIME = 3,            // 发送呼叫请求(主叫)
    ENUM_CALL_STATIC_RECV_START_CALL_TIME = 4,            // 收到呼叫请求(被叫)
    ENUM_CALL_STATIC_JOIN_CH_TIME = 5,                    // 发送joinChannel请求时间(被叫,如果有)
    ENUM_CALL_STATIC_JOIN_CH_RES_TIME = 6,                // 发送joinChannel请求时间(被叫,如果有)
    ENUM_CALL_STATIC_ALERT_TIME = 7,                      // 收到被叫响铃消息(主叫)
    ENUM_CALL_STATIC_LOGIN_MS_TIME = 8,                   // 登录MediaServer时间(主叫&被叫)
    ENUM_CALL_STATIC_LOGIN_MS_RES_TIME = 9,               // 登录MediaServer回复时间(主叫&被叫)
    ENUM_CALL_STATIC_RECV_VOICE_PACK_TIME = 10,           // 收到第一个语音包(主叫&被叫)
    ENUM_CALL_STATIC_STOP_TIME = 11,                      // 通话结束时间(主叫&被叫)

    ENUM_CALL_START_REQ_TIME  = 100,                      // 发起请求频道耗时(主叫)
    ENUM_CALL_REQ_TIME  = 101,                            // 请求频道耗时(主叫)
    ENUM_CALL_START_CALL_TIME = 102,                      // 发送呼叫请求耗时(主叫)
    ENUM_CALL_ALERT_TIME = 103,                           // 收到被叫响铃耗时(主叫)
    ENUM_CALL_START_CALL_RES_TIME = 104,                  // 收到呼叫请求回复耗时(主叫)
    ENUM_CALL_JOIN_TIME = 105,                            // 加入频道耗时(被叫,如果有)
    ENUM_CALL_LOGIN_MS_TIME = 106,                        // 登录MediaServer耗时(主叫&被叫)
    ENUM_CALL_FIRST_VOICE_TIME = 107,                     // 收到第一个语音包耗时(主叫&被叫)
    ENUM_CALL_BROKEN_TIME = 108,                          // 整个通话中断总时长(主叫&被叫)
    ENUM_CALL_BROKEN_COUNT = 109,                         // 整个通话中断次数(主叫&被叫)
    ENUM_CALL_ALL_TIME = 110,                             // 整个通话耗时(主叫&被叫)
    ENUM_CALL_PEER_STATUS = 111,                          // 呼叫前对方在线状态
    ENUM_CALL_NET_CONNECTED = 112,                        // 挂机时网络状态
    ENUM_CALL_IMLINKD_CONNECTED = 113,                    // 挂机时imlinkd连接状态
    ENUM_CALL_IS_CALLER = 114,                            // 是否主叫
    ENUM_CALL_DEVICE_TYPE = 115,                          // 设备型号
    ENUM_CALL_APP_VERSION = 116,                          // yycall版本号
};

enum StatOffset
{
    OFFSET = 8
};

enum EnumVoiceCallStopReason
{
    ENUM_CONN_UNKNOW_REASON = 0,                          // 未知
    ENUM_VOICE_CALL_CONN_REQUEST_CHANNEL_FAILD,           // 请求频道失败
    ENUM_VOICE_CALL_CONN_REQ_TIMEOUT,                     // 请求对方超时未响应
    ENUM_VOICE_CALL_CONN_PEER_REJECT,                     // 对方拒绝了
    ENUM_VOICE_CALL_CONN_SELF_REJECT,                     // 你拒绝了
    ENUM_VOICE_CALL_CONN_SELF_EXIT,                       // 你终止了语音会话
    ENUM_VOICE_CALL_CONN_PEER_EXIT,                       // 对方终止了语音会话
    ENUM_VOICE_CALL_CONN_SELF_FAILD,                      // 自己连接频道超时
    ENUM_VOICE_CALL_CONN_PEER_FAILD,                      // 对方进入频道失败
    ENUM_VOICE_CALL_CONN_CONFLICT,                        // 重复的实例冲突了
    ENUM_VOICE_CALL_CONN_RECIVE_TIMEOUT,                  // 对方请求语音超时未处理
    ENUM_VOICE_CALL_CONN_SAME_HAS_EXIST,                  // 和同一个人的语音会话已经打开了
    ENUM_VOICE_CALL_CONN_PEER_NOT_EXIST,                  // 对方不在频道内(没进频道或者已经掉出)

    CALLEND_REASON_LOCAL_NORMAL_STOP = 1 << OFFSET,                // 本地正常通话结束
    CALLEND_REASON_REMOTE_NORMAL_STOP = 22 << OFFSET,              // 对方正常通话结束
    CALLEND_REASON_LOCAL_LINKD_DISCONNECTED = 2 << OFFSET,         // 本地Linkd连接断开
    CALLEND_REASON_LOCAL_SYSCALL_BUSY = 3 << OFFSET,               // 本地手机普通电话通话忙
    CALLEND_REASON_REMOTE_SYSCALL_BUSY = 24 << OFFSET,             // 对方手机普通电话通话忙
    CALLEND_REASON_REMOTE_GROUP_BUSY = 25 << OFFSET,               // 对方YYCall群组通话忙
    CALLEND_REASON_REMOTE_CALLED_BUSY = 26 << OFFSET,              // 对方YYCall处于1对1被叫状态忙
    CALLEND_REASON_REMOTE_CALLING_BUSY = 27 << OFFSET,             // 对方YYCall处于主叫状态忙
    CALLEND_REASON_REMOTE_CALLCONNECTED_BUSY = 28 << OFFSET,       // 对方YYCall处于通话状态忙
    CALLEND_REASON_LOCAL_REQUEST_CHANNEL_FAIL = 8 << OFFSET,       // 本地请求频道失败
    CALLEND_REASON_LOCAL_JOIN_CHANNEL_FAIL = 9 << OFFSET,          // 本地加入频道失败
    CALLEND_REASON_REMOTE_JOIN_CHANNEL_FAIL = 29 << OFFSET,        // 对方加入频道失败
    CALLEND_REASON_LOCAL_NO_PSTARTCALLCONFIRM = 11 << OFFSET,      // 本地没有收到PSTARTCALLCONFIRM
    CALLEND_REASON_REMOTE_NO_PSTARTCALLCONFIRM = 31 << OFFSET,     // 对方没有收到PSTARTCALLCONFIRM
    CALLEND_REASON_LOCAL_REJECT_CALL = 14 << OFFSET,               // 本地拒接
    CALLEND_REASON_REMOTE_REJECT_CALL = 34 << OFFSET,              // 收到对方拒接
    CALLEND_REASON_LOCAL_NO_PALTERING = 10 << OFFSET,              // 本地没有收到Paltering
    CALLEND_REASON_REMOTE_NO_PALTERING = 30 << OFFSET,             // 对方没有收到Paltering
    CALLEND_REASON_LOCAL_NO_PSTARTCALLRES = 12 << OFFSET,          // 本地没有收到PSTARTCALLRES
    CALLEND_REASON_REMOTE_NO_PSTARTCALLRES = 32 << OFFSET,         // 对方没有收到PSTARTCALLRES
    CALLEND_REASON_LOCAL_PEER_NOT_ALIVE = 15 << OFFSET,            // 本地媒体检测到对方peer not alive
    CALLEND_REASON_REMOTE_PEER_NOT_ALIVE = 35 << OFFSET,           // 对方媒体检测到本地peer not alive
    CALLEND_REASON_LOCAL_MEDIA_CONNECT_FAIL = 16 << OFFSET,        // 本地媒体连接失败
    CALLEND_REASON_REMOTE_MEDIA_CONNECT_FAIL = 36 << OFFSET,       // 对方媒体连接失败
    CALLEND_REASON_LOCAL_MEDIA_RECORD_FAIL = 17 << OFFSET,         // 本地录音设备出错
    CALLEND_REASON_REMOTE_MEDIA_RECORD_FAIL = 37 << OFFSET         // 对方录音设备出错
};

struct PClientCallStaticPkg : public Marshallable
{
    enum{ uri = (2000 << 8 | protocol::AUDIO_SVID ) };
    uint32_t fromUid;  //用户uid
    uint32_t sid;      //频道id
    uint32_t appType;  //应用类型 1. 米聊 2. imp2p 3. yycall 4. 好记星
    uint16_t mediaType;//媒体类型 2. 音频 3. 音频+视频 6. 多人语音会话
    std::map<uint16_t, uint32_t>    callStatic; //CallStaticKey -> value
    uint16_t netType;
    std::map<uint16_t, std::string> extraInfoMap;
    uint16_t peerNetType;
    uint32_t seq;

    virtual void marshal(Pack &p) const
    {
        p << fromUid << sid << appType << mediaType;
        marshal_container(p, callStatic);
        p << netType;
        marshal_container(p, extraInfoMap);
        p << peerNetType << seq;
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> fromUid >> sid >> appType >> mediaType;
        unmarshal_container(p, std::inserter(callStatic, callStatic.begin()));
        if (!p.empty())
        {
            p >> netType;
        }
        else
        {
            netType = 0;
        }
        if (!p.empty())
        {
            unmarshal_container(p, std::inserter(extraInfoMap, extraInfoMap.begin()));
        }
        if (!p.empty())
        {
            p >> peerNetType;
        }
        else
        {
            peerNetType = 0;
        }
        if (!p.empty())
        {
            p >> seq;
        }
        else
        {
            seq = 0;
        }
    }
};

struct PClientCallStaticPkgRes : public Marshallable
{
    enum{ uri = (2001 << 8 | protocol::AUDIO_SVID ) };
    uint16_t opRes;
    uint32_t sid;
    uint32_t seq;
    virtual void marshal(Pack &p) const
    {
        p << opRes << sid << seq;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> opRes >> sid >> seq;
    }
};

struct PStatisticProxyPing : public Voidmable
{
    enum { uri = (2002 << 8 | protocol::AUDIO_SVID) };
};

struct PStatisticProxyPingRes : public Voidmable
{
    enum { uri = (2003 << 8 | protocol::AUDIO_SVID) };
};

struct YYStatInfo : public Marshallable
{
    enum { uri = (2004 << 8 | protocol::AUDIO_SVID) };
    uint32_t uid;
    uint32_t seqId;
    uint32_t timestamp;
    string deviceId;
    string appId;
    string appVersion;
    uint32_t appVersionCode;
    string channel;
    string osVersion;
    uint32_t screenWidth;
    uint32_t screenHeight;
    uint32_t screenDpi;
    string deviceModel;
    string cpuType;
    uint32_t cpuCoreCount;
    uint32_t cpuFreq;
    string sysLang;
    string netType;
    string carrier;
    string phoneNo;
    virtual void marshal(Pack &p) const
    {
        p << uid << seqId << timestamp << deviceId << appId << appVersion << appVersionCode << channel << osVersion << screenWidth;
        p << screenHeight << screenDpi << deviceModel << cpuType << cpuCoreCount << cpuFreq << sysLang << netType << carrier << phoneNo;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> uid >> seqId >> timestamp >> deviceId >> appId >> appVersion >> appVersionCode >> channel >> osVersion >> screenWidth;
        p >> screenHeight >> screenDpi >> deviceModel >> cpuType >> cpuCoreCount >> cpuFreq >> sysLang >> netType >> carrier >> phoneNo;
    }
};

struct YYStatEvent : public Marshallable
{
    enum { uri = (2005 << 8 | protocol::AUDIO_SVID) };
    uint32_t uid;
    uint32_t seqId;
    uint32_t timestamp;
    string event;
    string param1;
    string param2;
    string param3;
    string param4;
    virtual void marshal(Pack &p) const
    {
        p << uid << seqId << timestamp << event << param1 << param2 << param3 << param4;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> uid >> seqId >> timestamp >> event >> param1 >> param2 >> param3 >> param4;
    }
};

struct YYStatCrash : public Marshallable
{
    enum { uri = (2006 << 8 | protocol::AUDIO_SVID) };
    uint32_t uid;
    uint32_t seqId;
    uint32_t timestamp;
    string name;
    string stack;
    virtual void marshal(Pack &p) const
    {
        p << uid << seqId << timestamp << name << stack;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> uid >> seqId >> timestamp >> name >> stack;
    }
};

struct YYStatFeedback : public Marshallable
{
    enum { uri = (2007 << 8 | protocol::AUDIO_SVID) };
    uint32_t uid;
    uint32_t seqId;
    uint32_t timestamp;
    string phoneNo;
    string feedback;
    virtual void marshal(Pack &p) const
    {
        p << uid << seqId << timestamp << phoneNo << feedback;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> uid >> seqId >> timestamp >> phoneNo >> feedback;
    }
};

struct WeihuiEventStats : public Marshallable
{
    enum { uri = (2010 << 8 | protocol::AUDIO_SVID) };
    uint32_t appId;
    uint32_t seqId;
    uint32_t eventId;
    std::vector<uint32_t> idata;
    std::vector<std::string> sdata;
    virtual void marshal(Pack &p) const
    {
        p << appId << seqId << eventId;
        marshal_container(p, idata);
        marshal_container(p, sdata);
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> appId >> seqId >> eventId;
        unmarshal_container(p, std::inserter(idata, idata.begin()));
        unmarshal_container(p, std::inserter(sdata, sdata.begin()));
    }
};

struct WeihuiClient1V1CallStats : public Marshallable
{
    enum { uri = (2011 << 8 | protocol::AUDIO_SVID) };
    uint32_t uid;
    uint32_t appId;
    uint8_t protoVersion;
    uint32_t seqId;
    uint32_t sid;
    uint32_t peerUid;
    uint8_t callFlag;
    uint8_t platform;
    uint8_t callType;
    uint8_t localNetType;
    uint8_t remoteNetType;
    uint32_t stopReason;
    uint16_t reqChannelTs;
    uint16_t alertingTs;
    uint16_t startCallResTs;
    uint16_t joinChannelTs;
    uint16_t loginMsTs;
    uint16_t recvFirstVoiceTs;
    uint16_t brokenVoiceTotalTs;
    uint8_t brokenVoiceTimes;
    uint16_t connectedVoiceTs;
    uint16_t callAllTs;
    uint16_t callVideoDuring;
    uint16_t msDisconnectTs;
    uint16_t msPlayVoiceTs;
    uint16_t msPlaySilentTs;
    uint16_t msSendVoiceTs;
    uint16_t msSendSilentTs;
    uint16_t recorderBytes;
    uint32_t msSendPkgs;
    uint16_t msSendBytes;
    uint16_t recorderDiscardBytes;
    uint16_t jitterAvg;
    uint16_t jitterMax;
    uint16_t jitterMin;
    uint32_t msRecvPkgs;
    uint32_t msRecvLossPkgs;
    uint32_t playPkgs;
    uint16_t msRecvBytes;
    uint16_t playBytes;
    uint16_t msRTTAvg;
    uint16_t msRTTMax;
    uint16_t msRTTMin;
    uint32_t msIp;
    uint64_t callerPhone;
    uint64_t calleePhone;
    uint32_t clientVersionCode;
    std::string clientChannel;
    std::string model;
    uint64_t callUidPlatformUuid;
    uint8_t callPressAcceptOrReject;
    uint32_t proxyIp;
    uint16_t pullUserInfoTs;
    uint16_t pullUserInfoErrCode;
    uint16_t pullPhone2UidTs;
    uint16_t pullPhone2UidErrCode;
    uint16_t pullCallOptionTs;
    uint16_t pullCallOptionErrCode;
    uint16_t pullCalleeWifiVoiceSetTs;
    uint16_t pullCalleeWifiVoiceSetErrCode;
    virtual void marshal(Pack &p) const
    {
        p << uid << appId << protoVersion << seqId << sid << peerUid << callFlag << platform << callType << localNetType << remoteNetType;
        p << stopReason << reqChannelTs << alertingTs << startCallResTs << joinChannelTs << loginMsTs << recvFirstVoiceTs;
        p << brokenVoiceTotalTs << brokenVoiceTimes << connectedVoiceTs << callAllTs << callVideoDuring << msDisconnectTs;
        p << msPlayVoiceTs << msPlaySilentTs << msSendVoiceTs << msSendSilentTs << recorderBytes << msSendPkgs;
        p << msSendBytes << recorderDiscardBytes << jitterAvg << jitterMax << jitterMin << msRecvPkgs << msRecvLossPkgs << playPkgs << msRecvBytes;
        p << playBytes << msRTTAvg << msRTTMax << msRTTMin << msIp << callerPhone << calleePhone << clientVersionCode << clientChannel;
        p << model << callUidPlatformUuid << callPressAcceptOrReject << proxyIp << pullUserInfoTs << pullUserInfoErrCode << pullPhone2UidTs;
        p << pullPhone2UidErrCode << pullCallOptionTs << pullCallOptionErrCode << pullCalleeWifiVoiceSetTs << pullCalleeWifiVoiceSetErrCode;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> uid >> appId >> protoVersion >> seqId >> sid >> peerUid >> callFlag >> platform >> callType >> localNetType >> remoteNetType;
        p >> stopReason >> reqChannelTs >> alertingTs >> startCallResTs >> joinChannelTs >> loginMsTs >> recvFirstVoiceTs;
        p >> brokenVoiceTotalTs >> brokenVoiceTimes >> connectedVoiceTs >> callAllTs >> callVideoDuring >> msDisconnectTs;
        p >> msPlayVoiceTs >> msPlaySilentTs >> msSendVoiceTs >> msSendSilentTs >> recorderBytes >> msSendPkgs;
        p >> msSendBytes >> recorderDiscardBytes >> jitterAvg >> jitterMax >> jitterMin >> msRecvPkgs >> msRecvLossPkgs >> playPkgs >> msRecvBytes;
        p >> playBytes >> msRTTAvg >> msRTTMax >> msRTTMin >> msIp >> callerPhone >> calleePhone >> clientVersionCode >> clientChannel;
        p >> model >> callUidPlatformUuid >> callPressAcceptOrReject >> proxyIp >> pullUserInfoTs >> pullUserInfoErrCode >> pullPhone2UidTs;
        p >> pullPhone2UidErrCode >> pullCallOptionTs >> pullCallOptionErrCode >> pullCalleeWifiVoiceSetTs >> pullCalleeWifiVoiceSetErrCode;
    }
};

struct WeihuiEventStatsRes : public Marshallable
{
    enum { uri = (2012 << 8 | protocol::AUDIO_SVID) };
    uint32_t appId;
    uint32_t seqId;
    uint32_t eventId;
    virtual void marshal(Pack &p) const
    {
        p << appId << seqId << eventId;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> appId >> seqId >> eventId;
    }
};

struct WeihuiClient1V1CallStatsRes : public Marshallable
{
    enum { uri = (2013 << 8 | protocol::AUDIO_SVID) };
    uint32_t appId;
    uint32_t uid;
    uint32_t seqId;
    virtual void marshal(Pack &p) const
    {
        p << appId << uid << seqId;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> appId >> uid >> seqId;
    }
};











struct WeihuiNormalStats : public Marshallable
{
    enum { uri = (2014 << 8 | protocol::AUDIO_SVID) };
    uint32_t ruri;
    uint32_t seqId;
    std::string payload;
    virtual void marshal(Pack &p) const
    {
        p << ruri << seqId << payload;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> ruri >> seqId >> payload;
    }
};

struct WeihuiNormalStatsRes : public Marshallable
{
    enum { uri = (2015 << 8 | protocol::AUDIO_SVID) };
    uint32_t ruri;
    uint32_t seqId;
    virtual void marshal(Pack &p) const
    {
        p << ruri << seqId;
    }
    virtual void unmarshal(const Unpack &p)
    {
        p >> ruri >> seqId;
    }
};

enum Category{
  CAT_SP = 1,       //SipClient
  CAT_MS = 2,      //MS
  CAT_ANDROID = 3, //Android客户端
  CAT_IOS = 4,     //iOS客户端
};

enum Event{
  EV_CALL = 1 ,    //通话信息
};

enum Media{
  MEDIA_VOICE = 2,
  MEDIA_VOIP = 7,
  MEDIA_DIALBACK = 8,
};

enum KeyNum{
  KEYI_CALLER_UID = 1,
  KEYI_CALLEE_UID = 2,
  KEYI_SID = 4,
  KEYI_MEDIA = 5,
  KEYI_NET = 6,
  KEYI_IS_CALLER = 7,  //主叫填1，被叫填0
  KEYI_ISP = 8,        //线路服务商
  KEYI_ISP_CODE = 9,   //线路结束码
  KEYI_ALERT_TIME = 10, //呼通时间
  KEYI_ANSWER_TIME = 11, //接通时间
  KEYI_CALL_TIME = 12,  //通话时间
  KEYI_SIP_RECV_PKT = 13,  //主叫侧收到包数。每个点的收发基本都是两边收发，主叫侧定义为更偏主叫的一侧。例如，对于主叫，中继与SipClient收发是主叫侧，SipClient与MS收发是被叫侧；对于被叫，中继与SipClient收发是被叫侧，SipClient与MS收发是主叫侧；对于MS，MS与主叫SipClient是主叫侧，MS与被叫SipClient是被叫侧
  KEYI_SIP_RECV_BYTES = 14, //主叫侧收到字节数
  KEYI_SIP_RECV_LOSS = 15,  //主叫侧接收丢包数
  //KEYI_SIP_SEND_PKT = 16,  // 主叫侧发送包数
  //KEYI_SIP_SEND_BYTES = 17, //主叫侧发送字节数
  //KEYI_SIP_RTT_AVG = 18,  //主叫侧RTT均值
  //KEYI_SIP_RTT_MAX = 19,  //主叫侧RTT最大值
  //KEYI_SIP_RTT_MIN = 20,   //主叫侧RTT最小值
  KEYI_MS_RECV_PKT = 21,  //被叫侧收到包数
  KEYI_MS_RECV_BYTES = 22, //被叫侧收到字节数
  KEYI_MS_RECV_LOSS = 23,  //被叫侧接收丢包数
  //KEYI_MS_SEND_PKT = 24,  // 被叫侧发送包数
  //KEYI_MS_SEND_BYTES = 25,  //被叫侧发送字节数
  //KEYI_MS_RTT_AVG = 26,  //被叫侧RTT均值
  //KEYI_MS_RTT_MAX = 27,  //被叫侧RTT最大值
  //KEYI_MS_RTT_MIN = 28,   //被叫侧RTT最小值

  KEYI_SIP_RTP_TIME = 30,  //sip rtp 时间
  KEYI_MS_RTP_TIME = 31,  //ms rtp时间
  KEYI_CALLEND_TIME = 32, //通话结束时间
  KEYI_SIP_KBPS = 33,  //sip 码率
  KEYI_MS_KBPS = 34,  //ms码率
  KEYI_USER_STATUS = 35,  //通话结束用户状态
  KEYI_END_REASON = 36,  //通话结束原因

  KEYI_SIP_SEQ = 37,  //最后一个sip rtp包序号
  KEYI_MS_SEQ = 38,  //最后一个ms rtp包序号
  KEYI_SIP_FIRST_SEQ = 39,  //第一个sip rtp包序号
  KEYI_MS_FIRST_SEQ = 40,  //第一个ms rtp包序号
  
  //rtt
  KEYI_MAX_TOTAL_RTT = 130,
  KEYI_MIN_TOTAL_RTT = 131,
  KEYI_AVG_TOTAL_RTT = 132,
  //all segments for the max p2pPing3
  KEYI_MAX_RTT_CLIENT_TO_MS = 141,
  KEYI_MAX_RTT_MS_TO_MS     = 142,
  KEYI_MAX_RTT_MS_TO_RELAY  = 143,
  KEYI_MAX_RTT_RELAY_TO_MS  = 144,
  KEYI_MAX_RTT_MS_TO_CLIENT = 145,

  //all segments values for the min p2pPing3
  KEYI_MIN_RTT_CLIENT_TO_MS = 146,
  KEYI_MIN_RTT_MS_TO_MS     = 147,
  KEYI_MIN_RTT_MS_TO_RELAY  = 148,
  KEYI_MIN_RTT_RELAY_TO_MS  = 149,
  KEYI_MIN_RTT_MS_TO_CLIENT = 150,

  //every segment's average value
  KEYI_AVG_RTT_CLIENT_TO_MS = 151,
  KEYI_AVG_RTT_MS_TO_MS     = 152,
  KEYI_AVG_RTT_MS_TO_RELAY  = 153,
  KEYI_AVG_RTT_RELAY_TO_MS  = 154,
  KEYI_AVG_RTT_MS_TO_CLIENT = 155,
};

//统计数据字段字符串型key定义
enum KeyStr{
  KEYS_CALLER_PHONE = 1,
  KEYS_CALLEE_PHONE = 2,
  KEYS_LINE_NODE_IP = 3, //主叫侧节点IP
  KEYS_SIP_NODE_IP = 4, //本节点IP
  KEYS_MS_NODE_IP = 5, //被叫侧节点IP
  KEYS_CHANNEL = 6, //渠道
  KEYS_SIP_MEDIA_IP = 7, //RTP MEIDA IP
};
struct StatInfo : public Marshallable {
  enum{uri = (872 << 8 | protocol::SESSION_SVID)};
  uint32_t protover;   //必需，统计协议版本
  uint32_t seq;      //必需，一条记录对应一个序号
  uint32_t appid;        //必需，应用id
  uint32_t time;     //必需，事件时间
  uint32_t category;   //必需，事件分类
  uint32_t event;   //必需，事件id，如呼叫
  std::string firstkey; //可选，业务相关的唯一ID，用以根据业务关联多条统计记录
  std::map<uint16_t, uint32_t> istats; //可选，整型预留字段，各上报和报表自行定用途
  std::map<uint16_t, std::string> strstats; //可选，字符串型预留字段，各上报和报表自行定用途

  virtual void marshal(Pack &pak) const{
    pak << protover << seq << appid << time << category << event << firstkey;
    marshal_container(pak, istats);
    marshal_container(pak, strstats);
  }

  virtual void unmarshal(const Unpack &pak){
    pak >> protover >> seq >> appid >> time >> category >>event >> firstkey;
    unmarshal_container(pak, std::inserter(istats, istats.begin()));
    unmarshal_container(pak, std::inserter(strstats, strstats.begin()));
  }
};
struct PStatInfoZip : public Marshallable{
    enum{uri = (4035 << 8 | protocol::SESSION_SVID)};
    std::vector<StatInfo> infos;

    virtual void marshal(Pack &pak) const{
      marshal_container(pak, infos);
    }

    virtual void unmarshal(const Unpack &unpak){
      unmarshal_container(unpak, std::back_inserter(infos));
    }
};


struct PStatInfoZipTrans1 : public PStatInfoZip
{
    enum{uri = (5601 << 8 | protocol::SESSION_SVID)};    
};


struct PVoicePinAlarm: public Marshallable
{
    enum {uri = (5602 << 8) | protocol::LBS_SVID};
    uint32_t reqid;
    
    virtual void marshal(Pack &p) const
    {
        p << reqid;
    }

    virtual void unmarshal(const Unpack &p)
    {
        p >> reqid;
    }
};



// attack checking ping
struct PTcpAtcPing : public Marshallable
{
  enum{ uri = (202 << 8 | protocol::DAEMON_SVID) };
  uint32_t serverid;
  uint32_t ip;
  virtual void marshal(Pack & pk) const
  {
    pk << serverid << ip;
  }
  virtual void unmarshal(const Unpack & up)
  {
    up >> serverid >> ip;
  }
};

struct PTcpAtcPingRes : public PTcpAtcPing
{
  enum{ uri = (203 << 8 | protocol::DAEMON_SVID) };
};

struct PSS_ReportLiveRoomStat : public Marshallable
{
    enum{uri=(9066<<8)|protocol::IMCHATROOM_SVID};
    
    std::map<std::string, uint32_t>  country2LiveNum; //各个国家同时在播的人数
    uint32_t totalLiveNum;//所有国家同时在播人数
    uint32_t timestamp;
    
    PSS_ReportLiveRoomStat()
    {
        totalLiveNum = 0;
        timestamp = 0;
    }

    virtual void marshal(Pack &p) const
    {
        marshal_container(p, country2LiveNum);
        p << totalLiveNum << timestamp;
    }

    virtual void unmarshal(const Unpack &p)
    {
        unmarshal_container(p, std::inserter(country2LiveNum, country2LiveNum.end()));
        p >> totalLiveNum >> timestamp;
    }
    
};


struct PSS_ReportLiveRoomStatV2 : public Marshallable
{
  enum {uri=(9074 << 8)|protocol::IMCHATROOM_SVID};
  uint32_t topic;//1:统计码率超过200K的直播房间
  uint32_t timestamp;
  std::map<std::string, uint32_t> statInfo;

  PSS_ReportLiveRoomStatV2():topic(0), timestamp(0){}

  virtual void marshal(Pack &p) const
  {
    p << topic << timestamp;
    marshal_container(p, statInfo);
  }

  virtual void unmarshal(const Unpack &p)
  {
    p >> topic >> timestamp;
    unmarshal_container(p, std::inserter(statInfo, statInfo.end()));
  }

};

#endif


