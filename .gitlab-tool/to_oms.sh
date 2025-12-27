!/bin/bash

if [ $# -ne 2 ]; then
  echo "Invalid params, sh to_oms.sh oms_version oms_msg"
  exit 1
fi

this_path=$(dirname $(readlink -f $0))
oms_version=$1
oms_msg=$2

# 推送到OMS上的 xxx_http_backend 版本组.
python $this_path/uploadfile.py \
    -u mengdexin \
    -f $this_path/../build/xxx_http_backend_d \
    -g xxx_http_backend \
    -p xxx_http_backend_d \
    -j xxx_http_backend \
    -n "$oms_version" \
    -d "$oms_msg"

# 推送到OMS上的 xxx_http_server 版本组.
python $this_path/uploadfile.py \
    -u mengdexin \
    -f $this_path/../build/xxx_http_backend_d \
    -g xxx_http_server \
    -p xxx_http_server_d \
    -j xxx_http_server \
    -n "$oms_version" \
    -d "$oms_msg"
# 推送到OMS上的 xxx_http_server2 版本组.
python $this_path/uploadfile.py \
    -u mengdexin \
    -f $this_path/../build/xxx_http_backend_d \
    -g xxx_http_server2 \
    -p xxx_http_server2_d \
    -j xxx_http_server2 \
    -n "$oms_version" \
    -d "$oms_msg"

# 推送到OMS上的 xxx_brpc_comm 版本组.
python $this_path/uploadfile.py \
    -u mengdexin \
    -f $this_path/../build/xxx_http_backend_d \
    -g xxx_brpc_comm \
    -p xxx_brpc_comm_d \
    -j xxx_brpc_comm \
    -n "$oms_version" \
    -d "$oms_msg"
# 推送到OMS上的 xxx_brpc_comm_ad 版本组.
python $this_path/uploadfile.py                 \
    -u mengdexin                                \
    -f $this_path/../build/xxx_http_backend_d \
    -g xxx_brpc_comm_ad                       \
    -p xxx_brpc_comm_ad_d                     \
    -j xxx_brpc_comm_ad                       \
    -n "$oms_version"                           \
    -d "$oms_msg"

# # 推送到OMS上的 xxx_brpc_comm_region 版本组.
# python $this_path/uploadfile.py \
#     -u mengdexin \
#     -f $this_path/../build/xxx_http_backend_d \
#     -g xxx_brpc_comm_region \
#     -p xxx_brpc_comm_region_d \
#     -j xxx_brpc_comm_region \
#     -n "$oms_version" \
#     -d "$oms_msg"

# # 推送到OMS上的 xxx_http_json_server 版本组.
# python $this_path/uploadfile.py \
#     -u userUser \
#     -f $this_path/../build/xxx_http_backend_d \
#     -g xxx_http_json_server \
#     -p xxx_http_json_server_d \
#     -j xxx_http_json_server \
#     -n "$oms_version" \
#     -d "$oms_msg"
# 
