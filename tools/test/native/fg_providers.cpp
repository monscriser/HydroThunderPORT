#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include "ffx_framegeneration.h"
#include "ffx_upscale.h"
#include "vk/ffx_api_vk.h"
#include <initializer_list>
int main(int argc,char** argv) {
  if(argc!=2) return 2;
  auto mod=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
  if(!mod){puts(dlerror());return 3;}
  auto query=(PfnFfxQuery)dlsym(mod,"ffxQuery");
  if(!query)return 4;
  for(auto effect:{FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE,FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION}){
    ffxQueryDescGetVersions q{};
    q.header.type=FFX_API_QUERY_DESC_TYPE_GET_VERSIONS;
    q.createDescType=effect;
    uint64_t count=0;
    q.outputCount=&count;
    auto ret=query(nullptr,&q.header);
    printf("%x result=%u count=%lu\n",effect,ret,count);
  }
}
