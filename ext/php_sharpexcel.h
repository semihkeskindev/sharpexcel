/* SharpExcel: C++ elektronik tablo motorunun PHP eklentisi. */
#ifndef PHP_SHARPEXCEL_H
#define PHP_SHARPEXCEL_H

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"

extern zend_module_entry sharpexcel_module_entry;
#define phpext_sharpexcel_ptr &sharpexcel_module_entry

#define SHARPEXCEL_EXT_VERSION "1.0.0"

#if PHP_VERSION_ID >= 80000
typedef bool sharpexcel_bool;
#else
typedef zend_bool sharpexcel_bool;
#endif

#if defined(ZTS) && defined(COMPILE_DL_SHARPEXCEL)
ZEND_TSRMLS_CACHE_EXTERN()
#endif

#endif
