#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
if [[ $# -lt 1 || $# -gt 2 || -z $1 ]]; then
  echo "Usage: $0 NEW_PROJECT_DIRECTORY [PXS_CORE_DIRECTORY]" >&2
  exit 2
fi

core=${2:-"$root/third_party/pxs-qt/third_party/pxs-core"}
if [[ ! -f "$core/src/oscquery_server.cpp" ]]; then
  echo "pxs-core is missing. Run git submodule update --init --recursive or pass a checkout of the pinned commit." >&2
  exit 1
fi

# Refuse to overwrite an existing project or its settings.
mkdir -- "$1"
cp -- "$root/Bela/"{render.cpp,osc.cpp,osc.hpp,krumb.conf} "$1/"
cp -- "$root/LICENSE" "$1/"
mkdir -- "$1/src"
cp -- "$root/src/"{host.cpp,host.hpp,params.hpp,tree_control.hpp} "$1/src/"
cp -R -- "$root/src/"{compat,granola} "$1/src/"

mkdir -p -- "$1/src/pxs-faust"
cp -R -- "$root/third_party/pxs-faust/"{src,include,FAUST-LICENSE.txt,STK-LICENSE.md} "$1/src/pxs-faust/"

# Only what the network side links: Bela builds every .cpp of the project.
mkdir -p -- "$1/pxs-core/"{src/detail,src/net,include/pxs/core,third_party/nlohmann}
cp -- "$core/LICENSE" "$1/pxs-core/"
cp -- "$core/src/"{value,osc_codec,osc_names}.cpp "$1/pxs-core/src/"
cp -- "$core/src/"{tree,tree_structure,tree_bind,tree_dispatch,tree_osc_bridge,tree_parameter,tree_parameter_binding}.cpp "$1/pxs-core/src/"
cp -- "$core/src/"{oscquery_description,oscquery_answer,oscquery_remote,oscquery_server,websocket_frame,mdns}.cpp "$1/pxs-core/src/"
cp -- "$core/src/"{tree_path.h,tree_value_json.h,json_bounded.h} "$1/pxs-core/src/"
cp -- "$core/src/detail/"sha1.cpp "$core/src/detail/"{sha1,base64,text,http_head}.h "$1/pxs-core/src/detail/"
cp -- "$core/src/net/"{loop,server,discovery,udp}.cpp "$core/src/net/"{socket,interfaces}.h "$1/pxs-core/src/net/"
cp -- "$core/include/pxs/core/"{value,frame_clock}.h "$1/pxs-core/include/pxs/core/"
cp -R -- "$core/include/pxs/core/"{feed,mdns,net,osc,oscquery,tree,websocket} "$1/pxs-core/include/pxs/core/"
cp -- "$core/third_party/nlohmann/json.hpp" "$1/pxs-core/third_party/nlohmann/"
