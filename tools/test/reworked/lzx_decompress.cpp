// lzx_decompress of the SDK, without the rest of it: for the tests.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <algorithm>
extern "C" {
#include "mspack.h"
#include "system.h"
#include "lzx.h"
}
#include <cstddef>
struct mf { const unsigned char* p; size_t n, at; unsigned char* o; };
static int rd(mspack_file* f, void* b, int n){ auto*m=(mf*)f; size_t k=std::min<size_t>(n,m->n-m->at); memcpy(b,m->p+m->at,k); m->at+=k; return int(k); }
static int wr(mspack_file* f, void* b, int n){ auto*m=(mf*)f; memcpy(m->o+m->at,b,n); m->at+=n; return n; }
static void* al(mspack_system*, size_t n){ return calloc(n,1);} static void fr(void*p){free(p);} static void cp(void*s,void*d,size_t n){memcpy(d,s,n);}
static void msg(mspack_file*,const char*,...){}
int lzx_decompress(const void* in, size_t n, void* out, size_t size, uint32_t, void*, size_t){
 mspack_system S{}; S.read=rd; S.write=wr; S.alloc=al; S.free=fr; S.copy=cp; S.message=msg; mf a{(const unsigned char*)in,n,0,nullptr},b{nullptr,0,0,(unsigned char*)out};
 auto*L=lzxd_init(&S,(mspack_file*)&a,(mspack_file*)&b,17,0,32768,(off_t)size,0); int r=lzxd_decompress(L,(off_t)size); lzxd_free(L); return r; }
