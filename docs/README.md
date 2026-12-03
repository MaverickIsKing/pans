# pans
Reactor+MultiThreading+MultiCoroutines Framework, Suitable for High Performance Server.
Following huajianke pans from bilibili

## coding conventions
constants: Using capital letters
class name: Uppercase front letter, Cammel
static member functions: Lowercase front letter, Cammel
non-static member var: start with m_, cammel
static member var: start with s_, cammel
global function: Uppercase front letter, cammel
function paras: lowercase, separated by _
local var: lowercase, separated by _

# submodule

## submodules list
git submodule add -b master https://github.com/jbeder/yaml-cpp.git third_party/yaml-cpp 
git submodule add -b master https://github.com/abseil/abseil-cpp.git third_party/abseil-cpp 
git submodule add -b main https://github.com/protocolbuffers/protobuf.git third_party/protobuf 
git submodule add -b master https://github.com/Tencent/rapidjson.git third_party/rapidjson 
git submodule add -b master https://github.com/leethomason/tinyxml2.git third_party/tinyxml2 
git submodule add -b master https://github.com/skywind3000/kcp.git third_party/kcp 
git submodule add -b master https://github.com/madler/zlib.git third_party/zlib