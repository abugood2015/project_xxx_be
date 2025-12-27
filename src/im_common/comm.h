

#ifndef _COMM_HEADER_
#define _COMM_HEADER_

#include <iostream>
#include <string>
#include <stdarg.h>
#include <ctime>
#include <stdexcept>
#include <map>
#include <set>
#include <queue>

using namespace std;

#include <time.h>
#include <syslog.h>
#include <errno.h>
#include <signal.h>

#include <sys/time.h>
#include <sys/epoll.h>
#include <sys/types.h>            /* See NOTES */
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>


#include <iostream>
#include <string>
#include <map>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <sys/time.h>
#include <sys/resource.h>
#include <sys/prctl.h>
#include <signal.h>

#include "version.h"
#include "comm_define.h"
#include "id_def.h"

#include <list>

using namespace __gnu_cxx;

namespace protocol
{
        enum svid 
        {
            BASEAPP_SVID  = 0,  // 基本服务的编号,基本服务全部都回被重定向到这个服务处理
            ////////////////////////////////////////////////////////////////////////////
            // basic            // 数量 说明               locate-hash
            LBS_SVID   = 1,  // lbs
            SESSION_SVID  = 2,  // 10 会话服务，包括群     eSession
            UINFO_SVID    = 3,  // 10 用户资料，           eHashUid：操作对应的uid
            LINKD_SVID = 4,        //02 登陆注销   eHashUid
            CLIENT_SVID =5,
            SLIST_SVID  = 6,  
            SDB_SVID = 7,    //session db
            SMANAGER_SVID = 8,
            ONLINE_SVID = 9,
            UDB_SVID = 10,
            ROUTE_SVID = 11,
            CATALOG_SVID = 13,
            
        
            
            DAEMON_SVID = 18,
            ECHO_SVID = 19,    //echod

            IMDB_SVID = 21,
            ONLINEDB_SVID = 22,
            //ULOCATE_SVID = 23,
            SERVICE_SVID = 88,
            IMCHATROOM_SVID = 137,
            AUDIO_SVID = 200,

            BASEAPP_MAX_SVID = 255 // 保留的基本服务编号范围

        };
};


#endif

