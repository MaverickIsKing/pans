#ifndef PANS_INCLUDE_PANS_MACROS_H
#define PANS_INCLUDE_PANS_MACROS_H


#include <cassert>

#include <pans/logger/log.h>
#include <pans/utils/system_utils.h>


#define PANS_ASSERT(x)\
    if(!(x)) [[unlikely]]\
    { \
        PANS_LOG_FATAL(PANS_LOG_ROOT()) << __FILE__ << ":" << __LINE__ << " ASSERT FAILED: " << #x << "\nStacktrace:\n" << pans::GetBacktrace(); \
        assert(x); \
    }

#define PANS_ASSERT2(x, w)\
    if(!(x)) [[unlikely]]\
    { \
        PANS_LOG_FATAL(PANS_LOG_ROOT()) << __FILE__ << ":" << __LINE__ << " ASSERT " << #x << " FAILED. [" << w << "].\nStacktrace:\n" << pans::GetBacktrace(); \
        assert(x); \
    }

#define ASSERT_RETVAL(x, val)\
    do{\
        if(x) [[likely]] break;\
        PANS_ASSERT(x);\
        return val;\
    }while(0)

#define ASSERT_RETVAL2(x, val, info)\
    do{\
        if(x) [[likely]] break;\
        PANS_ASSERT2(x, info);\
        return val;\
    }while(0)

#define ASSERT_RETNONE(x)\
    do{\
        if(x) [[likely]] break;\
        PANS_ASSERT(x);\
        return;\
    }while(0)

#define ASSERT_RETNONE2(x, info)\
    do{\
        if(x) [[likely]] break;\
        PANS_ASSERT2(x, info);\
        return;\
    }while(0)

#define ASSERT_NOEFFECT(x)\
    do{\
        if(x) [[likely]] break;\
        PANS_ASSERT(x);\
    }while(0)

#define ASSERT_NOEFFECT2(x, info)\
    do{\
        if(x) [[likely]] break;\
        PANS_ASSERT2(x, info);\
    }while(0)

#define ASSERT_CONTINUE(x)\
    if(!(x)) [[unlikely]]{\
        PANS_ASSERT(x);\
        continue;\
    }else{}

#define ASSERT_CONTINUE2(x, info)\
    if(!(x)) [[unlikely]]{\
        PANS_ASSERT2(x, info);\
        continue;\
    }else{}

#define ASSERT_BREAK(x)\
    if(!(x)) [[unlikely]]{\
        PANS_ASSERT(x);\
        break;\
    }else{}

#define ASSERT_BREAK2(x, info)\
    if(!(x)) [[unlikely]]{\
        PANS_ASSERT2(x, info);\
        break;\
    }else{}


#endif