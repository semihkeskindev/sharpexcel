#include "runtime.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <new>

#if defined(__linux__) || defined(__GLIBC__)
#include <malloc.h>
#define SHARPEXCEL_BLOCK_SIZE(p) malloc_usable_size(p)
#elif defined(__APPLE__)
#include <malloc/malloc.h>
#define SHARPEXCEL_BLOCK_SIZE(p) malloc_size(p)
#elif defined(__FreeBSD__)
#include <malloc_np.h>
#define SHARPEXCEL_BLOCK_SIZE(p) malloc_usable_size(p)
#endif

#include "main/php_main.h"
#include "main/snprintf.h"
#if PHP_VERSION_ID >= 80100
#include "zend_fibers.h"
#endif

#ifdef ZTS
#define SHARPEXCEL_THREAD_LOCAL thread_local
#else
#define SHARPEXCEL_THREAD_LOCAL
#endif

// --- Bellek sayımı --------------------------------------------------------------------------------

namespace {

constexpr std::int64_t kUnlimited = INT64_MAX;

SHARPEXCEL_THREAD_LOCAL std::int64_t usedBytes = 0;
/// usedBytes'ın sorgusuz sualsiz ulaşabileceği sınır; run() dışında denetim yoktur.
SHARPEXCEL_THREAD_LOCAL std::int64_t allowance = kUnlimited;
SHARPEXCEL_THREAD_LOCAL bool enforcing = false;
SHARPEXCEL_THREAD_LOCAL std::int64_t refused = 0;  ///< son reddedilen isteğin boyu

std::int64_t limitOverride = 0;

std::int64_t memoryLimit() noexcept {
    if (limitOverride != 0) return limitOverride < 0 ? kUnlimited : limitOverride;
    const zend_long limit = PG(memory_limit);
    return limit <= 0 ? kUnlimited : static_cast<std::int64_t>(limit);
}

/// Payı, PHP'nin o anki kullanımına göre yeniden hesaplar.
void refreshAllowance() noexcept {
    const std::int64_t limit = memoryLimit();
    allowance = limit == kUnlimited ? kUnlimited : limit - static_cast<std::int64_t>(zend_memory_usage(1));
}

bool fits(std::size_t size) noexcept {
    if (!enforcing) return true;
    refreshAllowance();
    if (usedBytes + static_cast<std::int64_t>(size) <= allowance) return true;
    refused = static_cast<std::int64_t>(size);
    return false;
}

void* allocate(std::size_t size) {
    if (size > static_cast<std::size_t>(PTRDIFF_MAX) / 2) throw std::bad_alloc();  // toplam taşmasın
    if (usedBytes + static_cast<std::int64_t>(size) > allowance && !fits(size)) throw std::bad_alloc();
    void* p = std::malloc(size != 0 ? size : 1);
    if (!p) {
        refused = static_cast<std::int64_t>(size);
        throw std::bad_alloc();
    }
#ifdef SHARPEXCEL_BLOCK_SIZE
    usedBytes += static_cast<std::int64_t>(SHARPEXCEL_BLOCK_SIZE(p));
#endif
    return p;
}

void release(void* p) noexcept {
    if (!p) return;
#ifdef SHARPEXCEL_BLOCK_SIZE
    usedBytes -= static_cast<std::int64_t>(SHARPEXCEL_BLOCK_SIZE(p));
#endif
    std::free(p);
}

}  // namespace

// Bu tanımlar yalnızca eklentinin kendi kodunu etkiler: sharpexcel.map onları .so dışına kapatır.
void* operator new(std::size_t size) { return allocate(size); }
void* operator new[](std::size_t size) { return allocate(size); }
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    try {
        return allocate(size);
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
}
void* operator new[](std::size_t size, const std::nothrow_t& tag) noexcept { return operator new(size, tag); }
void operator delete(void* p) noexcept { release(p); }
void operator delete[](void* p) noexcept { release(p); }
void operator delete(void* p, std::size_t) noexcept { release(p); }
void operator delete[](void* p, std::size_t) noexcept { release(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { release(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { release(p); }

namespace sharpexcel_php {

zend_class_entry* exceptionClass;
zend_class_entry* readerExceptionClass;
zend_class_entry* writerExceptionClass;
zend_class_entry* calculationExceptionClass;
zend_class_entry* memoryExceptionClass;
zend_class_entry* workbookClass;
zend_class_entry* worksheetClass;

std::int64_t memoryUsed() noexcept { return usedBytes; }

void returnMemory(std::int64_t freed) noexcept {
#ifdef __GLIBC__
    if (freed >= std::int64_t{32} << 20) malloc_trim(0);
#else
    static_cast<void>(freed);
#endif
}

void requireArraySpace(std::uint32_t rows, std::uint32_t columns, bool named) {
    double slots = 8;  // PHP dizisi ikinin kuvvetlerine büyür
    while (slots < columns) slots *= 2;
#if PHP_VERSION_ID >= 80200
    const double each = named ? 36 : 16;
#else
    const double each = named ? 36 : 32;
#endif
    constexpr double kSane = 68719476736.0;  // memory_limit kapalıyken bile 64 GB'lık dizi kurulmaz
    const auto limit = static_cast<double>(PG(memory_limit));
    const double left = limit <= 0 ? kSane : limit - static_cast<double>(zend_memory_usage(0));
    // Dizi başlıkları ve büyük ayırmaların sayfalara yuvarlanması
    const double needed = rows * (slots * each * 1.15 + 110);
    if (needed <= left) return;
    refused = static_cast<std::int64_t>(std::min(needed, 9e18));
    throw std::bad_alloc();
}

void setMemoryLimitOverride(std::int64_t bytes) noexcept { limitOverride = bytes; }

// --- Süre sınırı --------------------------------------------------------------------------------------

namespace {

struct TimedOut {};

bool timedOut() noexcept {
#if PHP_VERSION_ID >= 80200
    return zend_atomic_bool_load_ex(&EG(timed_out));
#else
    return EG(timed_out);
#endif
}

/// Uzun C++ döngülerinden düzenli aralıklarla gelir. PHP'nin zaman aşımı yalnızca bir bayrak
/// kaldırır; bakılmazsa max_execution_time işlemez, birkaç saniye sonra süreç öldürülür.
void tick() {
    if (timedOut()) throw TimedOut();
}

}  // namespace

// --- İç içe çağrılar ------------------------------------------------------------------------------------

namespace {

/// C++ içinden çağrılmış, henüz dönmemiş bir PHP işlevi. Fiber'lar yüzünden sırayla dönmeyebilirler;
/// bu yüzden yığın değil çift yönlü listedir.
struct Callback {
    Callback* previous;
    Callback* next;
    const void* fiber;
    std::uintptr_t base;  ///< bu fiber'daki en dıştaki run()'ın yığın konumu
};

SHARPEXCEL_THREAD_LOCAL Callback* callbacks = nullptr;
SHARPEXCEL_THREAD_LOCAL std::uintptr_t stackBase = 0;  ///< süren run()'ın dayandığı konum

/// Özel işlevin içinden yeni hesaplama başlatılabilir; bu kadar yığın harcandıysa reddedilir.
/// Motorun kendisi 640 KB'ye kadar kullanır; Fiber'ların varsayılan yığını 2 MB'dir.
constexpr std::uintptr_t kNestedStack = 1u << 20;

const void* currentFiber() noexcept {
#if PHP_VERSION_ID >= 80100
    return EG(active_fiber);
#else
    return nullptr;
#endif
}

std::uintptr_t position() noexcept { return reinterpret_cast<std::uintptr_t>(__builtin_frame_address(0)); }

}  // namespace

void startRequest() noexcept {
    sharpexcel::setInterruptHandler(tick);
    usedBytes = 0;
    allowance = kUnlimited;
    enforcing = false;
    callbacks = nullptr;
    stackBase = 0;
}

// --- Çağrı sınırı ----------------------------------------------------------------------------------------

namespace {

zend_class_entry* classFor(const BookObject* book, Failure kind) noexcept {
    const auto index = static_cast<std::size_t>(kind);
    if (book && book->exceptions[index]) return book->exceptions[index];
    zend_class_entry* const own[kFailures] = {exceptionClass, readerExceptionClass, writerExceptionClass, calculationExceptionClass, memoryExceptionClass};
    return own[index];
}

}  // namespace

void runImplementation(zval* returnValue, BookObject* book, Use use, void (*body)(void*), void* context) {
    // Buradan sonra yıkıcısı olan yerel nesne tanımlama: aşağıda longjmp olabilir.
    char message[1024];
    Failure kind = Failure::General;
    bool failed = false, bailout = false, expired = false, thrown = false;
    message[0] = '\0';
    const auto describe = [&](Failure what, const char* text) {
        failed = true;
        kind = what;
        std::size_t length = std::strlen(text);
        if (length >= sizeof message) {
            length = sizeof message - 1;
            while (length > 0 && (static_cast<unsigned char>(text[length]) & 0xC0) == 0x80) --length;  // karakteri bölme
        }
        std::memcpy(message, text, length);
        message[length] = '\0';
    };

    if (use == Use::Change && book && book->busy > 0) {
        zend_throw_exception(classFor(book, Failure::General), "The workbook is being calculated or read; it cannot be changed or calculated from inside a callback", 0);
        return;
    }
    const std::uintptr_t here = position();
    std::uintptr_t base = here;
    for (const Callback* c = callbacks; c; c = c->next) {
        if (c->fiber == currentFiber()) base = c->base;
    }
    if ((base > here ? base - here : here - base) > kNestedStack) {
        zend_throw_exception(classFor(book, Failure::Calculation), "Calculations started from callbacks are nested too deeply", 0);
        return;
    }
    stackBase = base;
    enforcing = true;
    refreshAllowance();
    try {
        body(context);
    } catch (const Bailout&) {
        bailout = true;
    } catch (const PhpException&) {
        thrown = true;
    } catch (const TimedOut&) {
        expired = true;
    } catch (const std::bad_alloc&) {
        const std::int64_t limit = memoryLimit();
        returnMemory(kUnlimited);  // sınıra dayanan işin bıraktıkları
        describe(Failure::Memory, "Out of memory");
        if (limit != kUnlimited)
            ap_php_snprintf(message, sizeof message, "Allowed memory size of " ZEND_LONG_FMT " bytes exhausted (tried to allocate " ZEND_LONG_FMT " bytes for spreadsheet data)",
                            static_cast<zend_long>(limit), static_cast<zend_long>(refused));
    } catch (const sharpexcel::ReaderException& e) {
        describe(Failure::Reader, e.what());
    } catch (const sharpexcel::WriterException& e) {
        describe(Failure::Writer, e.what());
    } catch (const sharpexcel::CalculationException& e) {
        describe(Failure::Calculation, e.what());
    } catch (const std::exception& e) {
        describe(Failure::General, e.what());
    } catch (...) {
        describe(Failure::General, "Unexpected internal error");
    }
    enforcing = false;
    allowance = kUnlimited;
    if (EXPECTED(!bailout && !expired && !thrown && !failed)) return;

    // C++ yığını boşaldı; artık Zend istediği yere atlayabilir.
    if (returnValue && !bailout) {
        zval_ptr_dtor(returnValue);
        ZVAL_NULL(returnValue);
    }
    if (bailout) zend_bailout();
    if (expired) {
#if PHP_VERSION_ID >= 80000
        zend_timeout();
#else
        zend_timeout(0);
#endif
        return;
    }
    if (failed && !EG(exception)) zend_throw_exception(classFor(book, kind), message, 0);
}

void call(zval* callable, zval* arguments, std::uint32_t count, zval* result) {
    ZVAL_UNDEF(result);
    // PHP kodu çalışırken bellek denetimi kapalıdır ve iş parçacığı değişkenleri başkasının olabilir.
    Callback record{nullptr, callbacks, currentFiber(), stackBase};
    if (callbacks) callbacks->previous = &record;
    callbacks = &record;
    enforcing = false;
    allowance = kUnlimited;
    volatile bool failed = false;
    zend_try {
        call_user_function(nullptr, nullptr, callable, result, count, arguments);
        for (std::uint32_t i = 0; i < count; ++i) zval_ptr_dtor(&arguments[i]);
        if (EG(exception)) {
            zval_ptr_dtor(result);
            ZVAL_UNDEF(result);
        }
    } zend_catch {
        failed = true;
    } zend_end_try();
    (record.previous ? record.previous->next : callbacks) = record.next;
    if (record.next) record.next->previous = record.previous;
    stackBase = record.base;
    enforcing = true;
    refreshAllowance();
    if (failed) throw Bailout();
    if (EG(exception)) throw PhpException();
}

// --- Nesneler ------------------------------------------------------------------------------------------------

std::uint64_t Book::numberOf(sharpexcel::Worksheet& sheet) {
    const auto known = numbers.find(&sheet);
    if (known != numbers.end()) return known->second;
    const std::uint64_t number = next++;
    sheets.emplace(number, &sheet);
    try {
        numbers.emplace(&sheet, number);
    } catch (...) {
        sheets.erase(number);
        throw;
    }
    return number;
}

void Book::forget(const sharpexcel::Worksheet& sheet) {
    ++structure;
    const auto known = numbers.find(&sheet);
    if (known == numbers.end()) return;
    sheets.erase(known->second);
    numbers.erase(known);
}

Book& require(BookObject* object) {
    if (!object->book) throw sharpexcel::Exception("The SharpExcel\\Workbook object has not been constructed");
    return *object->book;
}

sharpexcel::Worksheet& resolve(SheetObject* object) {
    BookObject* const owner = ownerOf(object);
    if (!owner) throw sharpexcel::Exception("SharpExcel\\Worksheet objects can only be obtained from a workbook");
    Book& book = require(owner);
    if (object->structure != book.structure) {
        const auto found = book.sheets.find(object->number);
        object->sheet = found == book.sheets.end() ? nullptr : found->second;
        object->structure = book.structure;
    }
    if (!object->sheet) throw sharpexcel::Exception("The worksheet has been removed from its workbook");
    return *object->sheet;
}

void makeSheet(zval* out, BookObject* owner, sharpexcel::Worksheet& sheet) {
    Book& book = require(owner);
    const std::uint64_t number = book.numberOf(sheet);
    protect([&] { object_init_ex(out, worksheetClass); });
    SheetObject* object = sheetOf(Z_OBJ_P(out));
    GC_ADDREF(&owner->std);
    ZVAL_OBJ(&object->owner, &owner->std);
    object->number = number;
    object->structure = book.structure;
    object->sheet = &sheet;
}

}  // namespace sharpexcel_php
