/* This is a generated file, edit sharpexcel.stub.php instead.
 * Stub hash: 0b94d4f732fb8ec398cccffd2809e9580db63a0e */

#include "zend_constants.h"

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_SharpExcel_memory_usage, 0, 0, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_class_SharpExcel_Workbook___construct, 0, 0, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_setExceptionClasses, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, classes, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_class_SharpExcel_Workbook_fromString, 0, 1, SharpExcel\\Workbook, 0)
	ZEND_ARG_TYPE_INFO(0, data, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, format, IS_STRING, 0, "\"\"")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, options, IS_ARRAY, 0, "[]")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_toString, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, format, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, options, IS_ARRAY, 0, "[]")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_identify, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, data, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_sheetNames, 0, 1, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, data, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, format, IS_STRING, 0, "\"\"")
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Workbook_getSheetCount arginfo_SharpExcel_memory_usage

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_class_SharpExcel_Workbook_getSheet, 0, 1, SharpExcel\\Worksheet, 0)
	ZEND_ARG_TYPE_INFO(0, index, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_class_SharpExcel_Workbook_findSheet, 0, 1, SharpExcel\\Worksheet, 1)
	ZEND_ARG_TYPE_INFO(0, title, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_class_SharpExcel_Workbook_createSheet, 0, 0, SharpExcel\\Worksheet, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, title, IS_STRING, 0, "\"\"")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, index, IS_LONG, 0, "-1")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_class_SharpExcel_Workbook_copySheet, 0, 1, SharpExcel\\Worksheet, 0)
	ZEND_ARG_OBJ_INFO(0, source, SharpExcel\\Worksheet, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, title, IS_STRING, 0, "\"\"")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, index, IS_LONG, 0, "-1")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_removeSheet, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, index, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_moveSheet, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, from, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, to, IS_LONG, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Workbook_getActiveSheetIndex arginfo_SharpExcel_memory_usage

#define arginfo_class_SharpExcel_Workbook_setActiveSheetIndex arginfo_class_SharpExcel_Workbook_removeSheet

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_getNames, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_getName, 0, 1, IS_ARRAY, 1)
	ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, scope, SharpExcel\\Worksheet, 1, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_setName, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, formula, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, scope, SharpExcel\\Worksheet, 1, "null")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, hidden, _IS_BOOL, 0, "false")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, comment, IS_STRING, 0, "\"\"")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_removeName, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, scope, SharpExcel\\Worksheet, 1, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_get, 0, 1, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, group, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_set, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, group, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, values, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Workbook_getDefaultStyle arginfo_class_SharpExcel_Workbook_getNames

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_applyDefaultStyle, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, style, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Workbook_getStyleCount arginfo_SharpExcel_memory_usage

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_getStyleByIndex, 0, 1, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, index, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_class_SharpExcel_Workbook_calculate, 0, 0, 1)
	ZEND_ARG_TYPE_INFO(0, formula, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, sheet, SharpExcel\\Worksheet, 1, "null")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, cell, IS_STRING, 0, "\"A1\"")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, asArray, _IS_BOOL, 0, "false")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_clearCalculationCache, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_registerFunction, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, function, IS_CALLABLE, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, minArguments, IS_LONG, 0, "0")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, maxArguments, IS_LONG, 0, "-1")
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Workbook_getFunctionNames arginfo_class_SharpExcel_Workbook_getNames

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_getFunctionArguments, 0, 1, IS_ARRAY, 1)
	ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_translateFormula, 0, 2, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, formula, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, locale, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, toEnglish, _IS_BOOL, 0, "false")
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Workbook_getLocales arginfo_class_SharpExcel_Workbook_getNames

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_formatValue, 0, 2, IS_STRING, 0)
	ZEND_ARG_INFO(0, value)
	ZEND_ARG_TYPE_INFO(0, code, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, options, IS_ARRAY, 0, "[]")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_isDateFormat, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, code, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Workbook_hashPassword, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, password, IS_STRING, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet___construct arginfo_class_SharpExcel_Workbook___construct

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_class_SharpExcel_Worksheet_getWorkbook, 0, 0, SharpExcel\\Workbook, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_isAttached, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_getIndex arginfo_SharpExcel_memory_usage

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_getTitle, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_setTitle, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, title, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, updateReferences, _IS_BOOL, 0, "true")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_setValue, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, cell, IS_STRING, 0)
	ZEND_ARG_INFO(0, value)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, type, IS_STRING, 0, "\"\"")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_class_SharpExcel_Worksheet_getValue, 0, 0, 1)
	ZEND_ARG_TYPE_INFO(0, cell, IS_STRING, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_getCalculatedValue arginfo_class_SharpExcel_Worksheet_getValue

#define arginfo_class_SharpExcel_Worksheet_getCachedValue arginfo_class_SharpExcel_Worksheet_getValue

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_setCachedValue, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, cell, IS_STRING, 0)
	ZEND_ARG_INFO(0, value)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_getFormattedValue, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, cell, IS_STRING, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_getType arginfo_class_SharpExcel_Worksheet_getFormattedValue

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_hasCell, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, cell, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_removeCell, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, cell, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_setArrayFormula, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, range, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, formula, IS_STRING, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_getArrayRange arginfo_class_SharpExcel_Worksheet_getFormattedValue

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_getCells, 0, 0, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, row, IS_LONG, 0, "0")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, column, IS_LONG, 0, "0")
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_getDimension arginfo_class_SharpExcel_Workbook_getNames

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_getHighestRow, 0, 1, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, column, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_getHighestColumn, 0, 1, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, row, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_fromArray, 0, 1, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, rows, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, cell, IS_STRING, 0, "\"A1\"")
	ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, nullValue, "null")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, strict, _IS_BOOL, 0, "false")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, type, IS_STRING, 0, "\"\"")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_toArray, 0, 1, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, range, IS_STRING, 0)
	ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, nullValue, "null")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, calculate, _IS_BOOL, 0, "true")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, format, _IS_BOOL, 0, "true")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, cellKeys, _IS_BOOL, 0, "false")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_getStyle, 0, 1, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, cell, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_applyStyle, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, ranges, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, style, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_setStyle arginfo_class_SharpExcel_Worksheet_applyStyle

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_getStyleIndex, 0, 1, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, cell, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_setStyleIndex, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, ranges, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, index, IS_LONG, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_getRows arginfo_class_SharpExcel_Workbook_getNames

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_getRow, 0, 1, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, row, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_setRow, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, row, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, values, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_getColumns arginfo_class_SharpExcel_Workbook_getNames

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_getColumn, 0, 1, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, column, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_setColumn, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, column, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, values, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_calculateColumnWidths arginfo_class_SharpExcel_Workbook_clearCalculationCache

#define arginfo_class_SharpExcel_Worksheet_getMerges arginfo_class_SharpExcel_Workbook_getNames

#define arginfo_class_SharpExcel_Worksheet_getMerge arginfo_class_SharpExcel_Worksheet_getFormattedValue

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_merge, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, range, IS_STRING, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_unmerge arginfo_class_SharpExcel_Worksheet_merge

#define arginfo_class_SharpExcel_Worksheet_get arginfo_class_SharpExcel_Workbook_get

#define arginfo_class_SharpExcel_Worksheet_set arginfo_class_SharpExcel_Workbook_set

#define arginfo_class_SharpExcel_Worksheet_getHyperlinks arginfo_class_SharpExcel_Workbook_getNames

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_getHyperlink, 0, 1, IS_ARRAY, 1)
	ZEND_ARG_TYPE_INFO(0, cell, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_setHyperlink, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, cell, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, url, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, tooltip, IS_STRING, 0, "\"\"")
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_getComments arginfo_class_SharpExcel_Workbook_getNames

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_setComment, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, cell, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, comment, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_getValidations arginfo_class_SharpExcel_Workbook_getNames

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_setValidations, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, validations, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_getConditionals arginfo_class_SharpExcel_Workbook_getNames

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_setConditionals, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, conditionals, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_getAutoFilter, 0, 0, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_setAutoFilter, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, filter, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_applyAutoFilter arginfo_class_SharpExcel_Workbook_clearCalculationCache

#define arginfo_class_SharpExcel_Worksheet_getDrawings arginfo_class_SharpExcel_Workbook_getNames

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_setDrawings, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, drawings, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_getCharts arginfo_class_SharpExcel_Workbook_getNames

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_setCharts, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, charts, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_insertRows, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, before, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, count, IS_LONG, 0, "1")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_SharpExcel_Worksheet_removeRows, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, first, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, count, IS_LONG, 0, "1")
ZEND_END_ARG_INFO()

#define arginfo_class_SharpExcel_Worksheet_insertColumns arginfo_class_SharpExcel_Worksheet_insertRows

#define arginfo_class_SharpExcel_Worksheet_removeColumns arginfo_class_SharpExcel_Worksheet_removeRows

ZEND_FUNCTION(SharpExcel_memory_usage);
ZEND_METHOD(SharpExcel_Workbook, __construct);
ZEND_METHOD(SharpExcel_Workbook, setExceptionClasses);
ZEND_METHOD(SharpExcel_Workbook, fromString);
ZEND_METHOD(SharpExcel_Workbook, toString);
ZEND_METHOD(SharpExcel_Workbook, identify);
ZEND_METHOD(SharpExcel_Workbook, sheetNames);
ZEND_METHOD(SharpExcel_Workbook, getSheetCount);
ZEND_METHOD(SharpExcel_Workbook, getSheet);
ZEND_METHOD(SharpExcel_Workbook, findSheet);
ZEND_METHOD(SharpExcel_Workbook, createSheet);
ZEND_METHOD(SharpExcel_Workbook, copySheet);
ZEND_METHOD(SharpExcel_Workbook, removeSheet);
ZEND_METHOD(SharpExcel_Workbook, moveSheet);
ZEND_METHOD(SharpExcel_Workbook, getActiveSheetIndex);
ZEND_METHOD(SharpExcel_Workbook, setActiveSheetIndex);
ZEND_METHOD(SharpExcel_Workbook, getNames);
ZEND_METHOD(SharpExcel_Workbook, getName);
ZEND_METHOD(SharpExcel_Workbook, setName);
ZEND_METHOD(SharpExcel_Workbook, removeName);
ZEND_METHOD(SharpExcel_Workbook, get);
ZEND_METHOD(SharpExcel_Workbook, set);
ZEND_METHOD(SharpExcel_Workbook, getDefaultStyle);
ZEND_METHOD(SharpExcel_Workbook, applyDefaultStyle);
ZEND_METHOD(SharpExcel_Workbook, getStyleCount);
ZEND_METHOD(SharpExcel_Workbook, getStyleByIndex);
ZEND_METHOD(SharpExcel_Workbook, calculate);
ZEND_METHOD(SharpExcel_Workbook, clearCalculationCache);
ZEND_METHOD(SharpExcel_Workbook, registerFunction);
ZEND_METHOD(SharpExcel_Workbook, getFunctionNames);
ZEND_METHOD(SharpExcel_Workbook, getFunctionArguments);
ZEND_METHOD(SharpExcel_Workbook, translateFormula);
ZEND_METHOD(SharpExcel_Workbook, getLocales);
ZEND_METHOD(SharpExcel_Workbook, formatValue);
ZEND_METHOD(SharpExcel_Workbook, isDateFormat);
ZEND_METHOD(SharpExcel_Workbook, hashPassword);
ZEND_METHOD(SharpExcel_Worksheet, __construct);
ZEND_METHOD(SharpExcel_Worksheet, getWorkbook);
ZEND_METHOD(SharpExcel_Worksheet, isAttached);
ZEND_METHOD(SharpExcel_Worksheet, getIndex);
ZEND_METHOD(SharpExcel_Worksheet, getTitle);
ZEND_METHOD(SharpExcel_Worksheet, setTitle);
ZEND_METHOD(SharpExcel_Worksheet, setValue);
ZEND_METHOD(SharpExcel_Worksheet, getValue);
ZEND_METHOD(SharpExcel_Worksheet, getCalculatedValue);
ZEND_METHOD(SharpExcel_Worksheet, getCachedValue);
ZEND_METHOD(SharpExcel_Worksheet, setCachedValue);
ZEND_METHOD(SharpExcel_Worksheet, getFormattedValue);
ZEND_METHOD(SharpExcel_Worksheet, getType);
ZEND_METHOD(SharpExcel_Worksheet, hasCell);
ZEND_METHOD(SharpExcel_Worksheet, removeCell);
ZEND_METHOD(SharpExcel_Worksheet, setArrayFormula);
ZEND_METHOD(SharpExcel_Worksheet, getArrayRange);
ZEND_METHOD(SharpExcel_Worksheet, getCells);
ZEND_METHOD(SharpExcel_Worksheet, getDimension);
ZEND_METHOD(SharpExcel_Worksheet, getHighestRow);
ZEND_METHOD(SharpExcel_Worksheet, getHighestColumn);
ZEND_METHOD(SharpExcel_Worksheet, fromArray);
ZEND_METHOD(SharpExcel_Worksheet, toArray);
ZEND_METHOD(SharpExcel_Worksheet, getStyle);
ZEND_METHOD(SharpExcel_Worksheet, applyStyle);
ZEND_METHOD(SharpExcel_Worksheet, setStyle);
ZEND_METHOD(SharpExcel_Worksheet, getStyleIndex);
ZEND_METHOD(SharpExcel_Worksheet, setStyleIndex);
ZEND_METHOD(SharpExcel_Worksheet, getRows);
ZEND_METHOD(SharpExcel_Worksheet, getRow);
ZEND_METHOD(SharpExcel_Worksheet, setRow);
ZEND_METHOD(SharpExcel_Worksheet, getColumns);
ZEND_METHOD(SharpExcel_Worksheet, getColumn);
ZEND_METHOD(SharpExcel_Worksheet, setColumn);
ZEND_METHOD(SharpExcel_Worksheet, calculateColumnWidths);
ZEND_METHOD(SharpExcel_Worksheet, getMerges);
ZEND_METHOD(SharpExcel_Worksheet, getMerge);
ZEND_METHOD(SharpExcel_Worksheet, merge);
ZEND_METHOD(SharpExcel_Worksheet, unmerge);
ZEND_METHOD(SharpExcel_Worksheet, get);
ZEND_METHOD(SharpExcel_Worksheet, set);
ZEND_METHOD(SharpExcel_Worksheet, getHyperlinks);
ZEND_METHOD(SharpExcel_Worksheet, getHyperlink);
ZEND_METHOD(SharpExcel_Worksheet, setHyperlink);
ZEND_METHOD(SharpExcel_Worksheet, getComments);
ZEND_METHOD(SharpExcel_Worksheet, setComment);
ZEND_METHOD(SharpExcel_Worksheet, getValidations);
ZEND_METHOD(SharpExcel_Worksheet, setValidations);
ZEND_METHOD(SharpExcel_Worksheet, getConditionals);
ZEND_METHOD(SharpExcel_Worksheet, setConditionals);
ZEND_METHOD(SharpExcel_Worksheet, getAutoFilter);
ZEND_METHOD(SharpExcel_Worksheet, setAutoFilter);
ZEND_METHOD(SharpExcel_Worksheet, applyAutoFilter);
ZEND_METHOD(SharpExcel_Worksheet, getDrawings);
ZEND_METHOD(SharpExcel_Worksheet, setDrawings);
ZEND_METHOD(SharpExcel_Worksheet, getCharts);
ZEND_METHOD(SharpExcel_Worksheet, setCharts);
ZEND_METHOD(SharpExcel_Worksheet, insertRows);
ZEND_METHOD(SharpExcel_Worksheet, removeRows);
ZEND_METHOD(SharpExcel_Worksheet, insertColumns);
ZEND_METHOD(SharpExcel_Worksheet, removeColumns);

static const zend_function_entry ext_functions[] = {
#if (PHP_VERSION_ID >= 80400)
	ZEND_RAW_FENTRY(ZEND_NS_NAME("SharpExcel", "memory_usage"), zif_SharpExcel_memory_usage, arginfo_SharpExcel_memory_usage, 0, NULL, NULL)
#else
	ZEND_RAW_FENTRY(ZEND_NS_NAME("SharpExcel", "memory_usage"), zif_SharpExcel_memory_usage, arginfo_SharpExcel_memory_usage, 0)
#endif
	ZEND_FE_END
};

static const zend_function_entry class_SharpExcel_Workbook_methods[] = {
	ZEND_ME(SharpExcel_Workbook, __construct, arginfo_class_SharpExcel_Workbook___construct, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, setExceptionClasses, arginfo_class_SharpExcel_Workbook_setExceptionClasses, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, fromString, arginfo_class_SharpExcel_Workbook_fromString, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(SharpExcel_Workbook, toString, arginfo_class_SharpExcel_Workbook_toString, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, identify, arginfo_class_SharpExcel_Workbook_identify, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(SharpExcel_Workbook, sheetNames, arginfo_class_SharpExcel_Workbook_sheetNames, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(SharpExcel_Workbook, getSheetCount, arginfo_class_SharpExcel_Workbook_getSheetCount, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, getSheet, arginfo_class_SharpExcel_Workbook_getSheet, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, findSheet, arginfo_class_SharpExcel_Workbook_findSheet, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, createSheet, arginfo_class_SharpExcel_Workbook_createSheet, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, copySheet, arginfo_class_SharpExcel_Workbook_copySheet, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, removeSheet, arginfo_class_SharpExcel_Workbook_removeSheet, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, moveSheet, arginfo_class_SharpExcel_Workbook_moveSheet, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, getActiveSheetIndex, arginfo_class_SharpExcel_Workbook_getActiveSheetIndex, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, setActiveSheetIndex, arginfo_class_SharpExcel_Workbook_setActiveSheetIndex, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, getNames, arginfo_class_SharpExcel_Workbook_getNames, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, getName, arginfo_class_SharpExcel_Workbook_getName, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, setName, arginfo_class_SharpExcel_Workbook_setName, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, removeName, arginfo_class_SharpExcel_Workbook_removeName, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, get, arginfo_class_SharpExcel_Workbook_get, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, set, arginfo_class_SharpExcel_Workbook_set, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, getDefaultStyle, arginfo_class_SharpExcel_Workbook_getDefaultStyle, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, applyDefaultStyle, arginfo_class_SharpExcel_Workbook_applyDefaultStyle, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, getStyleCount, arginfo_class_SharpExcel_Workbook_getStyleCount, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, getStyleByIndex, arginfo_class_SharpExcel_Workbook_getStyleByIndex, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, calculate, arginfo_class_SharpExcel_Workbook_calculate, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, clearCalculationCache, arginfo_class_SharpExcel_Workbook_clearCalculationCache, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, registerFunction, arginfo_class_SharpExcel_Workbook_registerFunction, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Workbook, getFunctionNames, arginfo_class_SharpExcel_Workbook_getFunctionNames, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(SharpExcel_Workbook, getFunctionArguments, arginfo_class_SharpExcel_Workbook_getFunctionArguments, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(SharpExcel_Workbook, translateFormula, arginfo_class_SharpExcel_Workbook_translateFormula, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(SharpExcel_Workbook, getLocales, arginfo_class_SharpExcel_Workbook_getLocales, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(SharpExcel_Workbook, formatValue, arginfo_class_SharpExcel_Workbook_formatValue, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(SharpExcel_Workbook, isDateFormat, arginfo_class_SharpExcel_Workbook_isDateFormat, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(SharpExcel_Workbook, hashPassword, arginfo_class_SharpExcel_Workbook_hashPassword, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

static const zend_function_entry class_SharpExcel_Worksheet_methods[] = {
	ZEND_ME(SharpExcel_Worksheet, __construct, arginfo_class_SharpExcel_Worksheet___construct, ZEND_ACC_PRIVATE)
	ZEND_ME(SharpExcel_Worksheet, getWorkbook, arginfo_class_SharpExcel_Worksheet_getWorkbook, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, isAttached, arginfo_class_SharpExcel_Worksheet_isAttached, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getIndex, arginfo_class_SharpExcel_Worksheet_getIndex, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getTitle, arginfo_class_SharpExcel_Worksheet_getTitle, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setTitle, arginfo_class_SharpExcel_Worksheet_setTitle, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setValue, arginfo_class_SharpExcel_Worksheet_setValue, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getValue, arginfo_class_SharpExcel_Worksheet_getValue, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getCalculatedValue, arginfo_class_SharpExcel_Worksheet_getCalculatedValue, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getCachedValue, arginfo_class_SharpExcel_Worksheet_getCachedValue, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setCachedValue, arginfo_class_SharpExcel_Worksheet_setCachedValue, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getFormattedValue, arginfo_class_SharpExcel_Worksheet_getFormattedValue, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getType, arginfo_class_SharpExcel_Worksheet_getType, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, hasCell, arginfo_class_SharpExcel_Worksheet_hasCell, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, removeCell, arginfo_class_SharpExcel_Worksheet_removeCell, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setArrayFormula, arginfo_class_SharpExcel_Worksheet_setArrayFormula, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getArrayRange, arginfo_class_SharpExcel_Worksheet_getArrayRange, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getCells, arginfo_class_SharpExcel_Worksheet_getCells, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getDimension, arginfo_class_SharpExcel_Worksheet_getDimension, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getHighestRow, arginfo_class_SharpExcel_Worksheet_getHighestRow, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getHighestColumn, arginfo_class_SharpExcel_Worksheet_getHighestColumn, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, fromArray, arginfo_class_SharpExcel_Worksheet_fromArray, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, toArray, arginfo_class_SharpExcel_Worksheet_toArray, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getStyle, arginfo_class_SharpExcel_Worksheet_getStyle, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, applyStyle, arginfo_class_SharpExcel_Worksheet_applyStyle, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setStyle, arginfo_class_SharpExcel_Worksheet_setStyle, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getStyleIndex, arginfo_class_SharpExcel_Worksheet_getStyleIndex, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setStyleIndex, arginfo_class_SharpExcel_Worksheet_setStyleIndex, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getRows, arginfo_class_SharpExcel_Worksheet_getRows, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getRow, arginfo_class_SharpExcel_Worksheet_getRow, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setRow, arginfo_class_SharpExcel_Worksheet_setRow, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getColumns, arginfo_class_SharpExcel_Worksheet_getColumns, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getColumn, arginfo_class_SharpExcel_Worksheet_getColumn, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setColumn, arginfo_class_SharpExcel_Worksheet_setColumn, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, calculateColumnWidths, arginfo_class_SharpExcel_Worksheet_calculateColumnWidths, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getMerges, arginfo_class_SharpExcel_Worksheet_getMerges, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getMerge, arginfo_class_SharpExcel_Worksheet_getMerge, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, merge, arginfo_class_SharpExcel_Worksheet_merge, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, unmerge, arginfo_class_SharpExcel_Worksheet_unmerge, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, get, arginfo_class_SharpExcel_Worksheet_get, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, set, arginfo_class_SharpExcel_Worksheet_set, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getHyperlinks, arginfo_class_SharpExcel_Worksheet_getHyperlinks, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getHyperlink, arginfo_class_SharpExcel_Worksheet_getHyperlink, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setHyperlink, arginfo_class_SharpExcel_Worksheet_setHyperlink, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getComments, arginfo_class_SharpExcel_Worksheet_getComments, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setComment, arginfo_class_SharpExcel_Worksheet_setComment, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getValidations, arginfo_class_SharpExcel_Worksheet_getValidations, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setValidations, arginfo_class_SharpExcel_Worksheet_setValidations, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getConditionals, arginfo_class_SharpExcel_Worksheet_getConditionals, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setConditionals, arginfo_class_SharpExcel_Worksheet_setConditionals, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getAutoFilter, arginfo_class_SharpExcel_Worksheet_getAutoFilter, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setAutoFilter, arginfo_class_SharpExcel_Worksheet_setAutoFilter, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, applyAutoFilter, arginfo_class_SharpExcel_Worksheet_applyAutoFilter, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getDrawings, arginfo_class_SharpExcel_Worksheet_getDrawings, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setDrawings, arginfo_class_SharpExcel_Worksheet_setDrawings, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, getCharts, arginfo_class_SharpExcel_Worksheet_getCharts, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, setCharts, arginfo_class_SharpExcel_Worksheet_setCharts, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, insertRows, arginfo_class_SharpExcel_Worksheet_insertRows, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, removeRows, arginfo_class_SharpExcel_Worksheet_removeRows, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, insertColumns, arginfo_class_SharpExcel_Worksheet_insertColumns, ZEND_ACC_PUBLIC)
	ZEND_ME(SharpExcel_Worksheet, removeColumns, arginfo_class_SharpExcel_Worksheet_removeColumns, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

static void register_sharpexcel_symbols(int module_number)
{
	REGISTER_STRING_CONSTANT("SharpExcel\\VERSION", SHARPEXCEL_EXT_VERSION, CONST_PERSISTENT);
}

static zend_class_entry *register_class_SharpExcel_Exception(zend_class_entry *class_entry_RuntimeException)
{
	zend_class_entry ce, *class_entry;

	INIT_NS_CLASS_ENTRY(ce, "SharpExcel", "Exception", NULL);
#if (PHP_VERSION_ID >= 80400)
	class_entry = zend_register_internal_class_with_flags(&ce, class_entry_RuntimeException, 0);
#else
	class_entry = zend_register_internal_class_ex(&ce, class_entry_RuntimeException);
#endif

	return class_entry;
}

static zend_class_entry *register_class_SharpExcel_ReaderException(zend_class_entry *class_entry_SharpExcel_Exception)
{
	zend_class_entry ce, *class_entry;

	INIT_NS_CLASS_ENTRY(ce, "SharpExcel", "ReaderException", NULL);
#if (PHP_VERSION_ID >= 80400)
	class_entry = zend_register_internal_class_with_flags(&ce, class_entry_SharpExcel_Exception, 0);
#else
	class_entry = zend_register_internal_class_ex(&ce, class_entry_SharpExcel_Exception);
#endif

	return class_entry;
}

static zend_class_entry *register_class_SharpExcel_WriterException(zend_class_entry *class_entry_SharpExcel_Exception)
{
	zend_class_entry ce, *class_entry;

	INIT_NS_CLASS_ENTRY(ce, "SharpExcel", "WriterException", NULL);
#if (PHP_VERSION_ID >= 80400)
	class_entry = zend_register_internal_class_with_flags(&ce, class_entry_SharpExcel_Exception, 0);
#else
	class_entry = zend_register_internal_class_ex(&ce, class_entry_SharpExcel_Exception);
#endif

	return class_entry;
}

static zend_class_entry *register_class_SharpExcel_CalculationException(zend_class_entry *class_entry_SharpExcel_Exception)
{
	zend_class_entry ce, *class_entry;

	INIT_NS_CLASS_ENTRY(ce, "SharpExcel", "CalculationException", NULL);
#if (PHP_VERSION_ID >= 80400)
	class_entry = zend_register_internal_class_with_flags(&ce, class_entry_SharpExcel_Exception, 0);
#else
	class_entry = zend_register_internal_class_ex(&ce, class_entry_SharpExcel_Exception);
#endif

	return class_entry;
}

static zend_class_entry *register_class_SharpExcel_MemoryException(zend_class_entry *class_entry_SharpExcel_Exception)
{
	zend_class_entry ce, *class_entry;

	INIT_NS_CLASS_ENTRY(ce, "SharpExcel", "MemoryException", NULL);
#if (PHP_VERSION_ID >= 80400)
	class_entry = zend_register_internal_class_with_flags(&ce, class_entry_SharpExcel_Exception, 0);
#else
	class_entry = zend_register_internal_class_ex(&ce, class_entry_SharpExcel_Exception);
#endif

	return class_entry;
}

static zend_class_entry *register_class_SharpExcel_Workbook(void)
{
	zend_class_entry ce, *class_entry;

	INIT_NS_CLASS_ENTRY(ce, "SharpExcel", "Workbook", class_SharpExcel_Workbook_methods);
#if (PHP_VERSION_ID >= 80400)
	class_entry = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL|ZEND_ACC_NO_DYNAMIC_PROPERTIES|ZEND_ACC_NOT_SERIALIZABLE);
#else
	class_entry = zend_register_internal_class_ex(&ce, NULL);
#if (PHP_VERSION_ID >= 80100)
	class_entry->ce_flags |= ZEND_ACC_FINAL|ZEND_ACC_NO_DYNAMIC_PROPERTIES|ZEND_ACC_NOT_SERIALIZABLE;
#elif (PHP_VERSION_ID >= 80000)
	class_entry->ce_flags |= ZEND_ACC_FINAL|ZEND_ACC_NO_DYNAMIC_PROPERTIES;
#endif
#endif

	return class_entry;
}

static zend_class_entry *register_class_SharpExcel_Worksheet(void)
{
	zend_class_entry ce, *class_entry;

	INIT_NS_CLASS_ENTRY(ce, "SharpExcel", "Worksheet", class_SharpExcel_Worksheet_methods);
#if (PHP_VERSION_ID >= 80400)
	class_entry = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL|ZEND_ACC_NO_DYNAMIC_PROPERTIES|ZEND_ACC_NOT_SERIALIZABLE);
#else
	class_entry = zend_register_internal_class_ex(&ce, NULL);
#if (PHP_VERSION_ID >= 80100)
	class_entry->ce_flags |= ZEND_ACC_FINAL|ZEND_ACC_NO_DYNAMIC_PROPERTIES|ZEND_ACC_NOT_SERIALIZABLE;
#elif (PHP_VERSION_ID >= 80000)
	class_entry->ce_flags |= ZEND_ACC_FINAL|ZEND_ACC_NO_DYNAMIC_PROPERTIES;
#endif
#endif

	return class_entry;
}
