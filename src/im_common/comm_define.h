
#ifndef _COMM_DEFINE_HEADER_
#define _COMM_DEFINE_HEADER_


#if !defined(int8)
typedef char int8;
#endif

#if !defined(uint8)
typedef unsigned char uint8;
#endif

#if !defined(int16)
typedef short int16;
#endif

#if !defined(uint16)
typedef unsigned short uint16;
#endif

#if !defined(int32)
typedef long int32;
#endif

#if !defined(uint32)
typedef unsigned long uint32;
#endif

#if !defined(int64)
typedef long long int64;
#endif

#if !defined(uint64)
typedef unsigned long long uint64;
#endif

#if !defined(float32)
typedef float float32;
#endif

#if !defined(float64)
typedef double float64;
#endif

#if !defined(boolean)
typedef uint8 boolean;
#endif

#if !defined(TRUE)
#define TRUE ((boolean)1)
#endif

#if !defined(FALSE)
#define FALSE ((boolean)0)
#endif

#if !defined(NULL)
#define NULL ((int32)0)
#endif


#endif


