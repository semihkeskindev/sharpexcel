// C++ ile Zend motoru arasındaki sınır: istisnalar, bellek ve süre sınırı, geri çağrılar.
//
// Zend, bellek bittiğinde ya da betik sonlandığında longjmp ile atlar (bailout). Bu atlama C++
// çerçevelerinin üstünden geçerse yıkıcılar çalışmaz ve bellek sızar. Kurallar:
//   1. Her yöntemin gövdesi run() içinde çalışır; hiçbir C++ istisnası Zend'e sızmaz.
//   2. Zend belleği isteyen her adım protect() içindedir; bailout C++ istisnasına çevrilir,
//      yığın düzgünce boşaltılır ve en dışta yeniden başlatılır.
//   3. PHP kodu yalnızca call() ile çağrılır. O sırada kitap "meşgul"dür: değiştiren ve
//      hesaplayan yöntemler reddedilir, çünkü motor hücrelere işaretçi tutuyordur. Geri
//      çağrılan kod bir Fiber'ı askıya alabilir; iş parçacığına ait durum bu yüzden call()
//      sırasında bırakılıp dönüşte geri kurulur.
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

// --- Nesneler ------------------------------------------------------------------------------

/// PHP'deki Workbook nesnesinin sahip olduğu C++ verisi.
struct Book {
    explicit Book(std::unique_ptr<sharpexcel::Workbook> contents) : workbook(std::move(contents)) {}

    std::unique_ptr<sharpexcel::Workbook> workbook;
    std::unordered_map<std::uint64_t, sharpexcel::Worksheet*> sheets;  ///< tutamak numarası → sayfa
    std::unordered_map<const sharpexcel::Worksheet*, std::uint64_t> numbers;
    std::uint64_t next = 1;
    std::uint64_t structure = 1;  ///< sayfa silindikçe artar; tutamakların önbelleğini geçersiz kılar
    std::vector<zval> callables;  ///< registerFunction ile verilen işlevler (çöp toplayıcıya da bildirilir)
    std::map<std::string, std::size_t> functions;  ///< işlev adı → callables'taki yeri

    std::uint64_t numberOf(sharpexcel::Worksheet& sheet);
    void forget(const sharpexcel::Worksheet& sheet);
};

enum class Failure { General, Reader, Writer, Calculation, Memory };
constexpr std::size_t kFailures = 5;

struct BookObject {
    Book* book;  ///< kurucu çalışmadıysa nullptr
    int busy;    ///< PHP koduna dönen bir hesaplama sürüyor
    zend_class_entry* exceptions[kFailures];  ///< setExceptionClasses; nullptr: SharpExcel\\...Exception
    zend_object std;
};

struct SheetObject {
    zval owner;  ///< Workbook nesnesi; bu tutamak yaşadıkça o da yaşar
    std::uint64_t number;
    std::uint64_t structure;
    sharpexcel::Worksheet* sheet;  ///< structure değişmediyse geçerlidir
    zend_object std;
};

inline BookObject* bookOf(zend_object* object) { return reinterpret_cast<BookObject*>(reinterpret_cast<char*>(object) - offsetof(BookObject, std)); }
inline SheetObject* sheetOf(zend_object* object) { return reinterpret_cast<SheetObject*>(reinterpret_cast<char*>(object) - offsetof(SheetObject, std)); }

/// Tutamağın bağlı olduğu kitap; kurulmamış tutamakta nullptr.
inline BookObject* ownerOf(SheetObject* object) { return Z_TYPE(object->owner) == IS_OBJECT ? bookOf(Z_OBJ(object->owner)) : nullptr; }
/// Nesnenin kitabı; kurulmamışsa sharpexcel::Exception.
Book& require(BookObject* object);
/// Tutamağın gösterdiği sayfa; silinmişse sharpexcel::Exception.
sharpexcel::Worksheet& resolve(SheetObject* object);
/// Sayfa için yeni bir PHP tutamağı üretir.
void makeSheet(zval* out, BookObject* owner, sharpexcel::Worksheet& sheet);

// --- Bellek -----------------------------------------------------------------------------------

/// Eklentinin C++ tarafında tuttuğu bayt sayısı. operator new bu .so içinde bunu sayar ve
/// PHP'nin memory_limit'ini aşacak isteği std::bad_alloc ile reddeder.
std::int64_t memoryUsed() noexcept;
/// freed bayt boşaldıktan sonra çağrılır. glibc boşalanı kendine saklar; büyükse işletim sistemine geri
/// verilir ki PHP-FPM işçisi bir kez açtığı büyük dosyanın belleğini ömrü boyunca taşımasın.
void returnMemory(std::int64_t freed) noexcept;
/// Sığmayacağı baştan belli olan PHP dizisini std::bad_alloc ile reddeder. Zend belleği yarıda biterse
/// PHP süreci ölümcül hatayla keser; böylece yakalanabilir bir MemoryException olur.
void requireArraySpace(std::uint32_t rows, std::uint32_t columns, bool named);

// --- Çağrı sınırı --------------------------------------------------------------------------------

struct Bailout {};       ///< Zend bailout'u; en dışta yeniden başlatılır
struct PhpException {};  ///< geri çağrılan PHP kodu istisna fırlattı; EG(exception) dolu

enum class Use {
    Read,   ///< kitap meşgulken de yapılabilir
    Change  ///< değiştirir ya da hesaplar
};

void runImplementation(zval* returnValue, BookObject* book, Use use, void (*body)(void*), void* context);

/// Yöntem gövdesini çalıştırır; C++ istisnalarını PHP istisnasına çevirir. Çağıranın
/// çerçevesinde yıkıcısı olan nesne bulunmamalıdır.
template <class Body>
void run(zval* returnValue, BookObject* book, Use use, Body&& body) {
    runImplementation(returnValue, book, use, [](void* context) { (*static_cast<std::remove_reference_t<Body>*>(context))(); }, &body);
}

/// Zend belleği isteyen adım. f içinde yıkıcısı olan nesne yaşamamalıdır.
template <class F>
void protect(F&& f) {
    volatile bool failed = false;
    zend_try {
        f();
    } zend_catch {
        failed = true;
    } zend_end_try();
    if (failed) throw Bailout();
}

/// PHP işlevini çağırır; arguments serbest bırakılır. İstisna fırlatılırsa PhpException.
void call(zval* callable, zval* arguments, std::uint32_t count, zval* result);

/// C++ işlemleri sürerken kitabı meşgul işaretler.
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

void setMemoryLimitOverride(std::int64_t bytes) noexcept;  ///< sharpexcel.memory_limit (0: memory_limit'e uy)
/// İstek başında: süre sınırı yoklamasını kurar, önceki istekten (ölümcül hatayla) kalan durumu siler.
void startRequest() noexcept;

}  // namespace sharpexcel_php
