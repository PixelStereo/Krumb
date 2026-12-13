#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
if [[ $# -lt 1 || $# -gt 2 || -z $1 ]]; then
  echo "Usage: $0 NEW_PROJECT_DIRECTORY [PXS_CORE_DIRECTORY]" >&2
  exit 2
fi

core=${2:-"$root/third_party/pxs-qt/third_party/pxs-core"}
if [[ ! -f "$core/src/tree_oscquery_server.cpp" ]]; then
  echo "pxs-core is missing. Run git submodule update --init --recursive or pass its v0.25.0 checkout." >&2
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

mkdir -p -- "$1/pxs-core/"{src,include/pxs/core,third_party/nlohmann}
cp -- "$core/LICENSE" "$1/pxs-core/"
cp -- "$core/src/"{osc_codec,tree,tree_parameter,tree_osc_bridge,tree_oscquery,tree_oscquery_server,value}.cpp "$1/pxs-core/src/"
cp -- "$core/include/pxs/core/value.h" "$1/pxs-core/include/pxs/core/"
cp -R -- "$core/include/pxs/core/"{osc,feed,tree} "$1/pxs-core/include/pxs/core/"
cp -- "$core/third_party/nlohmann/json.hpp" "$1/pxs-core/third_party/nlohmann/"
