/*
 * Copyright (c) 2026, Realtek Semiconductor Corporation
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef __DEF_COMPILER_H__
#define __DEF_COMPILER_H__



#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#if defined(__CC_ARM) || defined(__CLANG_ARM)           /* ARM Compiler */
#include <stdarg.h>
#define gui_inline                   static __inline
#elif defined (__IAR_SYSTEMS_ICC__)     /* for IAR Compiler */
#include <stdarg.h>
#define gui_inline                   static inline
#elif defined (__GNUC__)                /* GNU GCC Compiler */
#define gui_inline                   static __inline
#elif defined _WIN32
#define gui_inline                   __inline
#else
#error not supported tool chain
#endif

#if defined(__GNUC__) || defined(__clang__)
#define GUI_DEPRECATED(msg)          __attribute__((deprecated(msg)))
#define GUI_DEPRECATED_WARN_BEGIN    _Pragma("GCC diagnostic push") _Pragma("GCC diagnostic ignored \"-Wdeprecated-declarations\"")
#define GUI_DEPRECATED_WARN_END      _Pragma("GCC diagnostic pop")
#elif defined(_MSC_VER)
#define GUI_DEPRECATED(msg)          __declspec(deprecated(msg))
#define GUI_DEPRECATED_WARN_BEGIN    __pragma(warning(push)) __pragma(warning(disable : 4996))
#define GUI_DEPRECATED_WARN_END      __pragma(warning(pop))
#else
#define GUI_DEPRECATED(msg)
#define GUI_DEPRECATED_WARN_BEGIN
#define GUI_DEPRECATED_WARN_END
#endif


#ifdef __cplusplus
}
#endif

#endif

