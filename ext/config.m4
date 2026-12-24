dnl SharpExcel PHP extension. Needs no external libraries, only a C++17 compiler (tested with GCC 9, 13 and Clang 17).

PHP_ARG_ENABLE([sharpexcel],
  [whether to enable sharpexcel support],
  [AS_HELP_STRING([--enable-sharpexcel], [Enable sharpexcel support])],
  [no])

dnl SHARPEXCEL_TRY_FLAG(flag, variable [, link]): adds the flag to the variable if the compiler supports it.
AC_DEFUN([SHARPEXCEL_PROGRAM],
  [AC_LANG_SOURCE([[extern "C" int get_module() { return 0; } int main() { return get_module(); }]])])
AC_DEFUN([SHARPEXCEL_TRY_FLAG], [
  AC_MSG_CHECKING([whether $CXX accepts $1])
  AC_LANG_PUSH([C++])
  sharpexcel_saved_flags="$CXXFLAGS"
  sharpexcel_saved_ldflags="$LDFLAGS"
  ifelse([$3], [link], [LDFLAGS="$LDFLAGS $1"], [CXXFLAGS="$CXXFLAGS -Werror $1"])
  dnl Both, because Clang can accept a flag when linking and refuse it when compiling.
  sharpexcel_accepted=no
  AC_COMPILE_IFELSE([SHARPEXCEL_PROGRAM], [AC_LINK_IFELSE([SHARPEXCEL_PROGRAM], [sharpexcel_accepted=yes])])
  AC_MSG_RESULT([$sharpexcel_accepted])
  if test "$sharpexcel_accepted" = "yes"; then
    $2="$$2 $1"
  fi
  CXXFLAGS="$sharpexcel_saved_flags"
  LDFLAGS="$sharpexcel_saved_ldflags"
  AC_LANG_POP([C++])
])

if test "$PHP_SHARPEXCEL" != "no"; then
  PHP_REQUIRE_CXX()
  sharpexcel_srcdir=PHP_EXT_SRCDIR([sharpexcel])

  AC_MSG_CHECKING([for a 64-bit target])
  AC_LANG_PUSH([C++])
  AC_COMPILE_IFELSE([AC_LANG_SOURCE([[int check[sizeof(void*) >= 8 ? 1 : -1]; int main() { return sizeof check == 0; }]])],
    [AC_MSG_RESULT([yes])],
    [AC_MSG_RESULT([no])
     AC_MSG_ERROR([sharpexcel needs a 64-bit PHP])])
  AC_LANG_POP([C++])

  AC_MSG_CHECKING([for C++17 support in $CXX])
  AC_LANG_PUSH([C++])
  sharpexcel_saved_flags="$CXXFLAGS"
  CXXFLAGS="$CXXFLAGS -std=c++17"
  AC_COMPILE_IFELSE([AC_LANG_SOURCE([[
    #include <filesystem>
    #include <optional>
    #include <string_view>
    #include <variant>
    int main() { std::optional<std::string_view> s; std::variant<int, char> v; return s.has_value() + (int)v.index() + (int)std::filesystem::path().empty(); }
  ]])],
    [AC_MSG_RESULT([yes])],
    [AC_MSG_RESULT([no])
     AC_MSG_ERROR([A C++17 compiler is required (GCC 9 or newer, or a recent Clang). Set CXX to a newer compiler, e.g. CXX=g++-11 ./configure])])
  CXXFLAGS="$sharpexcel_saved_flags"
  AC_LANG_POP([C++])

  dnl Compile templates inside the extension, so that their allocations count towards memory_limit.
  SHARPEXCEL_FLAGS="-std=c++17 -DZEND_ENABLE_STATIC_TSRMLS_CACHE=1 -D_GLIBCXX_EXTERN_TEMPLATE=0 -D_GLIBCXX_ASSERTIONS -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST"
  dnl Leave out unneeded code and symbols that could stay undefined in a shared library.
  for flag in -fvisibility=hidden -fvisibility-inlines-hidden -fno-gnu-unique -ffunction-sections -fdata-sections -fno-strict-overflow; do
    SHARPEXCEL_TRY_FLAG([$flag], [SHARPEXCEL_FLAGS])
  done
  dnl Hardening. The unwinder of macOS does not understand signed return addresses: exceptions would end the process.
  sharpexcel_hardening="-fstack-protector-strong -fstack-clash-protection -fcf-protection"
  case $host_os in
    darwin*) ;;
    *) sharpexcel_hardening="$sharpexcel_hardening -mbranch-protection=standard" ;;
  esac
  for flag in $sharpexcel_hardening; do
    SHARPEXCEL_TRY_FLAG([$flag], [SHARPEXCEL_FLAGS])
  done
  case " $CFLAGS $CXXFLAGS $CPPFLAGS " in
    *_FORTIFY_SOURCE*|*-O0*|*-fsanitize*) ;;
    *) SHARPEXCEL_FLAGS="$SHARPEXCEL_FLAGS -D_FORTIFY_SOURCE=2" ;;
  esac
  SHARPEXCEL_LINK=
  for flag in -Wl,-z,relro -Wl,-z,now -Wl,-z,noexecstack -Wl,--gc-sections; do
    SHARPEXCEL_TRY_FLAG([$flag], [SHARPEXCEL_LINK], [link])
  done

  sharpexcel_sources="sharpexcel.cpp runtime.cpp convert.cpp workbook.cpp worksheet.cpp"
  for directory in calc core formula io locale util; do
    for source in "$sharpexcel_srcdir"/lib/src/$directory/*.cpp; do
      sharpexcel_sources="$sharpexcel_sources lib/src/$directory/`basename "$source"`"
    done
  done

  dnl Exceptions do not work if the standard library of another compiler is linked as well.
  AC_LANG_PUSH([C++])
  AC_COMPILE_IFELSE([AC_LANG_SOURCE([[
    #include <string>
    #ifndef _LIBCPP_VERSION
    #error not libc++
    #endif
  ]])],
    [PHP_ADD_LIBRARY(c++, 1, SHARPEXCEL_SHARED_LIBADD)],
    [PHP_ADD_LIBRARY(stdc++, 1, SHARPEXCEL_SHARED_LIBADD)])
  AC_LANG_POP([C++])
  SHARPEXCEL_SHARED_LIBADD="$SHARPEXCEL_SHARED_LIBADD $SHARPEXCEL_LINK"
  if test "$ext_shared" = "yes"; then
    dnl Only get_module is exported; internal definitions such as operator new do not affect other extensions.
    SHARPEXCEL_EXPORTS=
    case $host_os in
      darwin*) sharpexcel_exports="-Wl,-exported_symbol,_get_module" ;;
      *) sharpexcel_exports="-Wl,--version-script=$sharpexcel_srcdir/sharpexcel.map" ;;
    esac
    SHARPEXCEL_TRY_FLAG([$sharpexcel_exports], [SHARPEXCEL_EXPORTS], [link])
    SHARPEXCEL_SHARED_LIBADD="$SHARPEXCEL_SHARED_LIBADD $SHARPEXCEL_EXPORTS"
  fi
  PHP_SUBST(SHARPEXCEL_SHARED_LIBADD)

  PHP_NEW_EXTENSION(sharpexcel, $sharpexcel_sources, $ext_shared,, $SHARPEXCEL_FLAGS, yes)
  PHP_ADD_INCLUDE([$ext_srcdir])
  PHP_ADD_INCLUDE([$ext_srcdir/lib/include])
  PHP_ADD_INCLUDE([$ext_srcdir/lib/src])
  for directory in calc core formula io locale util; do
    PHP_ADD_BUILD_DIR([$ext_builddir/lib/src/$directory])
  done
fi
