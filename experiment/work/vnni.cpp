#include <cpuid.h>
#include <cstdio>
int main(){unsigned a,b,c,d; __get_cpuid_count(7,0,&a,&b,&c,&d); printf("max sub %u avx512f %d\n",a,b>>16&1); __get_cpuid_count(7,1,&a,&b,&c,&d); printf("avx-vnni %d avx-ifma %d int8 %d\n",a>>4&1,a>>23&1,d>>4&1);}
