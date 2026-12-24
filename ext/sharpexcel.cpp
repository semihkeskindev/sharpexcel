// Entry point of the module: registration of the classes, object lifetime and settings.
#include "runtime.hpp"

#include "ext/spl/spl_exceptions.h"
#include "ext/standard/info.h"
#include "php_ini.h"
#include "zend_interfaces.h"

#if PHP_VERSION_ID >= 80000
#include "sharpexcel_arginfo.h"
#else
#include "sharpexcel_legacy_arginfo.h"
#endif

using namespace sharpexcel_php;

ZEND_FUNCTION(SharpExcel_memory_usage) {
    if (zend_parse_parameters_none() == FAILURE) return;
    const std::int64_t used = memoryUsed();
    RETURN_LONG(used > 0 ? static_cast<zend_long>(used) : 0);
}

namespace {

zend_object_handlers workbookHandlers;
zend_object_handlers worksheetHandlers;

template <class Object>
zend_object* create(zend_class_entry* type, const zend_object_handlers* handlers) {
    auto* const object = static_cast<Object*>(zend_object_alloc(sizeof(Object), type));  // the fields arrive zeroed
    zend_object_std_init(&object->std, type);
    object_properties_init(&object->std, type);
    object->std.handlers = handlers;
    return &object->std;
}

zend_object* createWorkbook(zend_class_entry* type) { return create<BookObject>(type, &workbookHandlers); }
zend_object* createWorksheet(zend_class_entry* type) { return create<SheetObject>(type, &worksheetHandlers); }

/// Releases values whose destructors may run PHP code; true if a fatal error occurs.
bool releaseAll(std::vector<zval> values) {
    volatile bool failed = false;
    zend_try {
        for (zval& value : values) zval_ptr_dtor(&value);
    } zend_catch {
        failed = true;
    } zend_end_try();
    return failed;
}

void freeWorkbook(zend_object* std) {
    BookObject* const object = bookOf(std);
    bool failed = false;
    if (Book* const book = object->book) {
        object->book = nullptr;
        std::vector<zval> callables;
        callables.swap(book->callables);
        const std::int64_t before = memoryUsed();
        delete book;
        returnMemory(before - memoryUsed());
        failed = releaseAll(std::move(callables));
    }
    zend_object_std_dtor(std);
    if (failed) zend_bailout();
}

void freeWorksheet(zend_object* std) {
    SheetObject* const object = sheetOf(std);
    zval_ptr_dtor(&object->owner);
    ZVAL_UNDEF(&object->owner);
    zend_object_std_dtor(std);
}

#if PHP_VERSION_ID >= 80000
#define SHARPEXCEL_GC_OBJECT zend_object* std
#else
#define SHARPEXCEL_GC_OBJECT zval* self
#endif

HashTable* workbookReferences(SHARPEXCEL_GC_OBJECT, zval** table, int* count) {
#if PHP_VERSION_ID < 80000
    zend_object* const std = Z_OBJ_P(self);
#endif
    const BookObject* const object = bookOf(std);
    *table = object->book ? object->book->callables.data() : nullptr;
    *count = object->book ? static_cast<int>(object->book->callables.size()) : 0;
    return std->properties;
}

HashTable* worksheetReferences(SHARPEXCEL_GC_OBJECT, zval** table, int* count) {
#if PHP_VERSION_ID < 80000
    zend_object* const std = Z_OBJ_P(self);
#endif
    *table = &sheetOf(std)->owner;
    *count = 1;
    return std->properties;
}

/// Two handles of the same sheet are equal; workbooks are equal only to themselves.
int compareObjects(zval* a, zval* b) {
#if PHP_VERSION_ID >= 80000
    ZEND_COMPARE_OBJECTS_FALLBACK(a, b);
#endif
    if (Z_OBJ_P(a) == Z_OBJ_P(b)) return 0;
    if (Z_OBJCE_P(a) != worksheetClass || Z_OBJCE_P(b) != worksheetClass) return 1;
    SheetObject* const x = sheetOf(Z_OBJ_P(a));
    SheetObject* const y = sheetOf(Z_OBJ_P(b));
    return ownerOf(x) && ownerOf(x) == ownerOf(y) && x->number == y->number ? 0 : 1;
}

template <class Object>
void prepare(zend_class_entry* type, zend_object_handlers& handlers, zend_object* (*create)(zend_class_entry*), void (*release)(zend_object*)) {
    type->create_object = create;
#if PHP_VERSION_ID < 80100
    type->serialize = zend_class_serialize_deny;
    type->unserialize = zend_class_unserialize_deny;
#endif
    type->ce_flags |= ZEND_ACC_FINAL;
    std::memcpy(&handlers, zend_get_std_object_handlers(), sizeof handlers);
    handlers.offset = offsetof(Object, std);
    handlers.free_obj = release;
    handlers.clone_obj = nullptr;
#if PHP_VERSION_ID >= 80000
    handlers.compare = compareObjects;
#else
    handlers.compare_objects = compareObjects;
#endif
}

}  // namespace

static PHP_INI_MH(updateMemoryLimit) {
    zend_long bytes = 0;
    if (new_value) {
#if PHP_VERSION_ID >= 80200
        bytes = zend_ini_parse_quantity_warn(new_value, entry->name);
#else
        bytes = zend_atol(ZSTR_VAL(new_value), ZSTR_LEN(new_value));
#endif
    }
    setMemoryLimitOverride(bytes);
    return SUCCESS;
}

PHP_INI_BEGIN()
    PHP_INI_ENTRY("sharpexcel.memory_limit", "0", PHP_INI_SYSTEM, updateMemoryLimit)
PHP_INI_END()

static PHP_MINIT_FUNCTION(sharpexcel) {
    exceptionClass = register_class_SharpExcel_Exception(spl_ce_RuntimeException);
    readerExceptionClass = register_class_SharpExcel_ReaderException(exceptionClass);
    writerExceptionClass = register_class_SharpExcel_WriterException(exceptionClass);
    calculationExceptionClass = register_class_SharpExcel_CalculationException(exceptionClass);
    memoryExceptionClass = register_class_SharpExcel_MemoryException(exceptionClass);
    workbookClass = register_class_SharpExcel_Workbook();
    worksheetClass = register_class_SharpExcel_Worksheet();
    prepare<BookObject>(workbookClass, workbookHandlers, createWorkbook, freeWorkbook);
    prepare<SheetObject>(worksheetClass, worksheetHandlers, createWorksheet, freeWorksheet);
    workbookHandlers.get_gc = workbookReferences;
    worksheetHandlers.get_gc = worksheetReferences;
    register_sharpexcel_symbols(module_number);
    REGISTER_INI_ENTRIES();
    try {
        // Build the function table before the PHP-FPM processes fork, so that the memory stays shared.
        sharpexcel::Calculation::isFunctionSupported("SUM");
    } catch (const std::exception& e) {
        php_error_docref(nullptr, E_CORE_WARNING, "%s", e.what());
        return FAILURE;
    }
    return SUCCESS;
}

static PHP_MSHUTDOWN_FUNCTION(sharpexcel) {
    UNREGISTER_INI_ENTRIES();
    return SUCCESS;
}

static PHP_RINIT_FUNCTION(sharpexcel) {
#if defined(ZTS) && defined(COMPILE_DL_SHARPEXCEL)
    ZEND_TSRMLS_CACHE_UPDATE();
#endif
    startRequest();
    return SUCCESS;
}

static PHP_MINFO_FUNCTION(sharpexcel) {
    php_info_print_table_start();
    php_info_print_table_row(2, "SharpExcel support", "enabled");
    php_info_print_table_row(2, "Extension version", SHARPEXCEL_EXT_VERSION);
    php_info_print_table_row(2, "Reads", "xlsx, xls, ods, csv");
    php_info_print_table_row(2, "Writes", "xlsx, xls, ods, csv, html");
    php_info_print_table_end();
    DISPLAY_INI_ENTRIES();
}

static const zend_module_dep dependencies[] = {ZEND_MOD_REQUIRED("spl") ZEND_MOD_END};

zend_module_entry sharpexcel_module_entry = {
    STANDARD_MODULE_HEADER_EX,
    nullptr,
    dependencies,
    "sharpexcel",
    ext_functions,
    PHP_MINIT(sharpexcel),
    PHP_MSHUTDOWN(sharpexcel),
    PHP_RINIT(sharpexcel),
    nullptr,
    PHP_MINFO(sharpexcel),
    SHARPEXCEL_EXT_VERSION,
    STANDARD_MODULE_PROPERTIES
};

#ifdef COMPILE_DL_SHARPEXCEL
#ifdef ZTS
ZEND_TSRMLS_CACHE_DEFINE()
#endif
ZEND_GET_MODULE(sharpexcel)
#endif
