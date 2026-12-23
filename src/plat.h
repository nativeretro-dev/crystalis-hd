/* The few operating-system calls the game makes, so one source builds on Linux, macOS and Windows. */
#ifndef PLAT_H
#define PLAT_H
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#ifdef _WIN32
  #include <io.h>
  #include <direct.h>
  #define F_OK 0
  #define plat_access _access
  #define plat_chdir _chdir
  static char*plat_abspath(const char*p,char*out,size_t n){ return _fullpath(out,p,n); }
  /* Windows' rename() will not replace an existing file */
  static int plat_replace(const char*from,const char*to){ remove(to); return rename(from,to); }
#else
  #include <unistd.h>
  #define plat_access access
  #define plat_chdir chdir
  static char*plat_abspath(const char*p,char*out,size_t n){ char*r=realpath(p,NULL); if(!r) return NULL; snprintf(out,n,"%s",r); free(r); return out; }
  static int plat_replace(const char*from,const char*to){ return rename(from,to); }
#endif
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#endif
