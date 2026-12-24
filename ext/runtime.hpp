// The boundary between C++ and the Zend engine: exceptions, memory and time limits, callbacks.
//
// When memory runs out or the script ends, Zend jumps out with longjmp (bailout). If that jump crosses C++
// frames, destructors do not run and memory leaks. The rules:
//   1. The body of every method runs inside run(); no C++ exception ever leaks into Zend.
//   2. Every step that needs Zend memory is inside protect(); a bailout is converted to a C++ exception,
//      the stack is unwound properly and the bailout is started again at the outermost level.
//   3. PHP code is only called through call(). Meanwhile the workbook is "busy": methods that modify or
//      calculate are refused, because the engine is holding pointers to cells. The code called back may
//      suspend a fiber, so the state that belongs to the thread is released during call() and restored
//      on return.
#pragma once

#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "sharpexcel/sharpexcel.hpp"

#include "php_sharpexcel.h"
#include "zend_exceptions.h"

namespace sharpexcel_php {

extern zend_class_entry* exceptionClass;
extern zend_class_entry* readerExceptionClass;
extern zend_class_entry* writerExceptionClass;
extern zend_class_entry* calculationExceptionClass;
extern zend_class_entry* memoryExceptionClass;
extern zend_class_entry* workbookClass;
extern zend_class_entry* worksheetClass;

// --- Objects -------------------------------------------------------------------------------

/// The C++ data owned by the Workbook object in PHP.
struct Book {
    explicit Book(std::unique_ptr<sharpexcel::Workbook> contents) : workbook(std::move(contents)) {}

    std::unique_ptr<sharpexcel::Workbook> workbook;
    std::unordered_map<std::uint64_t, sharpexcel::Worksheet*> sheets;  ///< handle number → sheet
    std::unordered_map<const sharpexcel::Worksheet*, std::uint64_t> numbers;
    std::uint64_t next = 1;
    std::uint64_t structure = 1;  ///< grows when a sheet is deleted; invalidates what the handles have cached
    std::vector<zval> callables;  ///< functions given with registerFunction (reported to the garbage collector as well)
    std::map<std::string, std::size_t> functions;  ///< function name → position in callables

    std::uint64_t numberOf(sharpexcel::Worksheet& sheet);
    void forget(const sharpexcel::Worksheet& sheet);
};

enum class Failure { General, Reader, Writer, Calculation, Memory };
constexpr std::size_t kFailures = 5;

struct BookObject {
    Book* book;                               ///< nullptr if the constructor did not run
    int busy;                                 ///< a calculation that calls back into PHP code is in progress
    zend_class_entry* exceptions[kFailures];  ///< setExceptionClasses; nullptr: SharpExcel\\...Exception
    zend_object std;
};

struct SheetObject {
    zval owner;  ///< the Workbook object; it lives for as long as this handle does
    std::uint64_t number;
    std::uint64_t structure;
    sharpexcel::Worksheet* sheet;  ///< valid while structure has not changed
    zend_object std;
};

inline BookObject* bookOf(zend_object* object) {
    return reinterpret_cast<BookObject*>(reinterpret_cast<char*>(object) - offsetof(BookObject, std));
}
inline SheetObject* sheetOf(zend_object* object) {
    return reinterpret_cast<SheetObject*>(reinterpret_cast<char*>(object) - offsetof(SheetObject, std));
}

/// The workbook the handle belongs to; nullptr for a handle that was not constructed.
inline BookObject* ownerOf(SheetObject* object) {
    return Z_TYPE(object->owner) == IS_OBJECT ? bookOf(Z_OBJ(object->owner)) : nullptr;
}
/// The workbook of the object; sharpexcel::Exception if it was not constructed.
Book& require(BookObject* object);
/// The sheet the handle points to; sharpexcel::Exception if it was deleted.
sharpexcel::Worksheet& resolve(SheetObject* object);
/// Creates a new PHP handle for the sheet.
void makeSheet(zval* out, BookObject* owner, sharpexcel::Worksheet& sheet);

// --- Memory -----------------------------------------------------------------------------------

/// Number of bytes held by the C++ side of the extension. operator new counts them inside this .so and refuses
/// a request that would exceed PHP's memory_limit with std::bad_alloc.
std::int64_t memoryUsed() noexcept;
/// Called after freed bytes have been released. glibc keeps what is freed for itself; if it is a lot, it is
/// returned to the operating system so that a PHP-FPM worker does not carry the memory of a large file it once
/// opened for the rest of its life.
void returnMemory(std::int64_t freed) noexcept;
/// Refuses a PHP array that is known not to fit with std::bad_alloc. If Zend ran out of memory halfway, PHP
/// would end the process with a fatal error; this way it becomes a MemoryException that can be caught.
void requireArraySpace(std::uint32_t rows, std::uint32_t columns, bool named);

// --- Call boundary -------------------------------------------------------------------------------

struct Bailout {};       ///< a Zend bailout; started again at the outermost level
struct PhpException {};  ///< the PHP code that was called back threw; EG(exception) is set

enum class Use {
    Read,   ///< allowed while the workbook is busy too
    Change  ///< modifies or calculates
};

void runImplementation(zval* returnValue, BookObject* book, Use use, void (*body)(void*), void* context);

/// Runs the body of a method and converts C++ exceptions to PHP exceptions. The frame of the caller must not
/// contain objects with destructors.
template <class Body>
void run(zval* returnValue, BookObject* book, Use use, Body&& body) {
    runImplementation(
        returnValue, book, use, [](void* context) { (*static_cast<std::remove_reference_t<Body>*>(context))(); },
        &body);
}

/// A step that needs Zend memory. No object with a destructor may be alive inside f.
template <class F>
void protect(F&& f) {
    volatile bool failed = false;
    zend_try { f(); }
    zend_catch { failed = true; }
    zend_end_try();
    if (failed) throw Bailout();
}

/// Calls the PHP function; arguments are released. PhpException if it throws.
void call(zval* callable, zval* arguments, std::uint32_t count, zval* result);

/// Marks the workbook as busy while C++ operations are in progress.
class Busy {
public:
    explicit Busy(BookObject* book) noexcept : book_(book) {
        if (book_) ++book_->busy;
    }
    ~Busy() {
        if (book_) --book_->busy;
    }
    Busy(const Busy&) = delete;
    Busy& operator=(const Busy&) = delete;

private:
    BookObject* book_;
};

void setMemoryLimitOverride(std::int64_t bytes) noexcept;  ///< sharpexcel.memory_limit (0: follow memory_limit)
/// At the start of a request: installs the time limit check and clears state left over from the previous
/// request (after a fatal error).
void startRequest() noexcept;

}  // namespace sharpexcel_php
