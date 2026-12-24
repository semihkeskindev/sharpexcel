// Formül motoru. data/formulas.tsv'deki sonuçlar LibreOffice çıktısıyla ve Excel
// belgelerindeki örneklerle karşılaştırılarak doğrulanmıştır.
#include <algorithm>

#include "check.hpp"
#include "formula/rewrite.hpp"
#include "util/text.hpp"

using namespace sharpexcel;

namespace {

CellValue evaluate(const std::string& formula) {
    Workbook wb;
    return wb.getActiveSheet().setCellValue("A1", formula).getCell("A1").getCalculatedValue();
}

}  // namespace

TEST(fonksiyon_tablosu) {
    Workbook wb;
    Worksheet& data = wb.getActiveSheet();
    data.setTitle("Veri");
    const std::string cells = check::data("cells.tsv");
    for (std::string_view line : text::split(cells, '\n')) {
        const auto f = text::split(line, '\t');
        if (f.size() != 3) continue;
        const std::string value(f[2]);
        if (f[1] == "n") data.setCellValue(f[0], *text::parseNumber(value));
        else if (f[1] == "b") data.setCellValue(f[0], value == "1");
        else if (f[1] == "f") data.setCellValue(f[0], value);
        else data.setCellValueExplicit(f[0], value, DataType::String);
    }
    wb.addNamedRange("Fiyat", data, "B2:B9");
    Worksheet& s = wb.createSheet("F");
    const std::string formulas = check::data("formulas.tsv");
    std::uint32_t row = 0;
    for (std::string_view line : text::split(formulas, '\n')) {
        const auto f = text::split(line, '\t');
        if (f.size() != 3) continue;
        const std::string formula(f[0]), expected(f[2]);
        ++row;
        const CellValue v = s.setCellValue(1, row, "=" + formula).getCell(1, row).getCalculatedValue();
        if (f[1] == "n") {
            if (v.isNumber()) check::near("formulas.tsv", static_cast<int>(row), formula.c_str(), v.number(), *text::parseNumber(expected), 1e-9);
            else check::fail("formulas.tsv", static_cast<int>(row), formula + " → " + check::show(v) + ", beklenen " + expected);
        } else {
            check::equal("formulas.tsv", static_cast<int>(row), formula.c_str(), v.isBoolean() ? std::string(v.boolean() ? "1" : "0") : v.toString(), expected);
        }
    }
    CHECK(row > 600);
}

TEST(baslica_islemler) {
    EQUAL(evaluate("=1+2*3^2"), 19);
    EQUAL(evaluate("=-2^2"), 4);
    EQUAL(evaluate("=\"5\"+3"), 8);
    EQUAL(evaluate("=\"a\"&1&TRUE"), "a1TRUE");
    EQUAL(evaluate("=1/0"), ErrorCode::Div0);
    EQUAL(evaluate("=YOKBOYLE(1)"), ErrorCode::Name);
    EQUAL(evaluate("=IFERROR(1/0,\"yok\")"), "yok");
    EQUAL(evaluate("=IF(TRUE,1,1/0)"), 1);
    EQUAL(evaluate("=SUM({1,2;3,4})"), 10);
    THROWS(evaluate("=1+"), CalculationException);
    THROWS(evaluate("=SUM(1,2"), CalculationException);
    THROWS(evaluate("=(1"), CalculationException);
}

TEST(dongusel_basvuru) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "=B1+1").setCellValue("B1", "=C1").setCellValue("C1", "=A1").setCellValue("D1", "=D1").setCellValue("E1", "=SUM(E1:E5)").setCellValue("F1", 1);
    for (const char* c : {"A1", "B1", "D1", "E1"}) THROWS(s.getCell(c).getCalculatedValue(), CalculationException);
    EQUAL(s.getCell("F1").getCalculatedValue(), 1);
    s.setCellValue("C1", 5);
    EQUAL(s.getCell("A1").getCalculatedValue(), 6);
}

TEST(uzun_zincir) {
    // Özyineleme yok: yüz binlerce hücrelik zincir yığını taşırmaz.
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 1);
    for (std::uint32_t r = 2; r <= 100000; ++r) s.setCellValue(1, r, "=A" + std::to_string(r - 1) + "+1");
    EQUAL(s.getCell("A100000").getCalculatedValue(), 100000);
}

TEST(yeniden_hesaplama) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 2).setCellValue("B1", "=A1*10");
    EQUAL(s.getCell("B1").getCalculatedValue(), 20);
    s.setCellValue("A1", 3);
    EQUAL(s.getCell("B1").getCalculatedValue(), 30);
}

TEST(dizi_formulu) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1, 4}, {2, 5}, {3, 6}});
    s.setArrayFormula("C1:C3", "=A1:A3*B1:B3").setArrayFormula("D1", "=SUM(A1:A3*B1:B3)");
    EQUAL(s.getCell("C2").getCalculatedValue(), 10);
    EQUAL(s.getCell("C3").getCalculatedValue(), 18);
    EQUAL(s.getCell("D1").getCalculatedValue(), 32);
    // Dizinin bir parçası değiştirilemez; ana hücreye yazmak diziyi kaldırır.
    THROWS(s.setCellValue("C2", 1), Exception);
    s.setCellValue("C1", 7).setCellValue("C2", 1);
    EQUAL(s.getCell("C2").getCalculatedValue(), 1);
    CHECK(s.getArrayFormulaRanges().empty());
}

TEST(dizi_formulunde_bos_hucre) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 5);
    s.setArrayFormula("C1:C2", "=A1:A2");
    EQUAL(s.getCell("C1").getCalculatedValue(), 5);
    EQUAL(s.getCell("C2").getCalculatedValue(), 0);
}

TEST(kullanici_fonksiyonu) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    wb.getCalculation().registerFunction("KDVLI", 2, 2, [](const std::vector<CellArray>& a) -> CellValue {
        return a[0].at(0, 0).toNumber() * (1 + a[1].at(0, 0).toNumber());
    });
    s.setCellValue("A1", 100).setCellValue("A2", "=KDVLI(A1,0.2)");
    EQUAL(s.getCell("A2").getCalculatedValue(), 120);
    EQUAL(wb.getCalculation().calculate("=SUM(A1:A2)", s), 220);
}

TEST(adlar) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    Worksheet& other = wb.createSheet("B");
    s.setCellValue("A1", 5);
    other.setCellValue("A1", 7);
    wb.addNamedRange("deger", s, "A1");
    wb.addNamedRange("deger", other, "A1", true);
    wb.addDefinedName({"oran", "0.18"});
    s.setCellValue("C1", "=DEGER*oran");
    other.setCellValue("C1", "=deger*2");
    NEAR(s.getCell("C1").getCalculatedValue().number(), 0.9);
    EQUAL(other.getCell("C1").getCalculatedValue(), 14);
    THROWS(wb.addDefinedName({"A1", "1"}), Exception);
    THROWS(wb.addDefinedName({"iki kelime", "1"}), Exception);
}

TEST(birlesim) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1, 2, 3}, {4, 5, 6}});
    wb.addDefinedName({"Liste", "Sheet1!$A$1:$A$2,Sheet1!$C$1:$C$2"});
    EQUAL(s.setCellValue("E1", "=SUM(Liste)").getCell("E1").getCalculatedValue(), 14);
    EQUAL(s.setCellValue("E2", "=SUM((A1,B2),C1)").getCell("E2").getCalculatedValue(), 9);
    for (const char* type : {"Xlsx", "Xls", "Ods"}) {
        const auto back = IOFactory::createReader(type)->loadFromMemory(IOFactory::createWriter(wb, type)->saveToMemory());
        EQUAL(back->getSheet(0).getCell("E1").getCalculatedValue(), 14);
        EQUAL(back->getSheet(0).getCell("E2").getCalculatedValue(), 9);
    }
    // Ondalık virgülle yazılmış sayı sessizce birleşim sayılmaz.
    THROWS(s.setCellValue("E3", "=1,5").getCell("E3").getCalculatedValue(), CalculationException);
}

TEST(excelin_kaydettigi_sonuclar) {
    // Gerçek Excel dosyalarındaki kayıtlı değerler
    NEAR(evaluate("=VDB(1,0,14,2.5,3.5,1.25,FALSE)").number(), 0.0707476519386454);
    NEAR(evaluate("=VDB(1,0,14,3.5,4.5,1.25,FALSE)").number(), 0.0687262904546841);
    NEAR(evaluate("=VDB(1,0,14,13.5,14,1.25,FALSE)").number(), 0.034363145227342);
    NEAR(evaluate("=VDB(1,0,14,11,12,1.25,FALSE)").number(), 0.0686678993837795);
    EQUAL(evaluate("=VLOOKUP(9,{1,2;3,4},0,FALSE)"), ErrorCode::NA);
    EQUAL(evaluate("=VLOOKUP(3,{1,2;3,4},0,FALSE)"), ErrorCode::Value);
    EQUAL(evaluate("=VLOOKUP(3,{1,2;3,4},3,FALSE)"), ErrorCode::Ref);
    EQUAL(evaluate("=SUMIF(#REF!,\">0\")"), ErrorCode::Ref);
    EQUAL(evaluate("=DEC2BIN(-25,0)"), ErrorCode::Num);
    EQUAL(evaluate("=DEC2BIN(-25,5)"), "1111100111");
    EQUAL(evaluate("=DEC2HEX(-25,11)"), ErrorCode::Num);
}

TEST(formul_yeniden_yazma) {
    using namespace formula;
    EQUAL(shiftReferences("A1+$B$2+C$3+Veri!D4", 1, 2), "B3+$B$2+D$3+Veri!E6");
    EQUAL(shiftReferences("A1", -1, 0), "#REF!");
    EQUAL(renameSheet("Eski!A1+'Eski'!B1+\"Eski!A1\"", "Eski", "Yeni Ad"), "'Yeni Ad'!A1+'Yeni Ad'!B1+\"Eski!A1\"");
    EQUAL(removeSheet("Eski!A1+B1", "Eski"), "#REF!+B1");
    EQUAL(addFunctionPrefixes("CONCAT(A1)+SUM(B1)+STDEV.S(C1:C3)"), "_xlfn.CONCAT(A1)+SUM(B1)+_xlfn.STDEV.S(C1:C3)");
    EQUAL(stripFunctionPrefixes("_xlfn.CONCAT(A1)+_xlfn._xlws.SORT(B1:B3)"), "CONCAT(A1)+SORT(B1:B3)");
    EQUAL(applyEdit("SUM(A1:A10)", "S", {"S", true, 11, 1, true}), "SUM(A1:A10)");
    EQUAL(applyEdit("SUM(A1:A10)", "S", {"S", true, 1, 10, false}), "SUM(#REF!)");
    EQUAL(applyEdit("A:C", "S", {"S", false, 2, 1, true}), "A:D");
}

TEST(yeni_fonksiyon_on_ekleri) {
    using namespace formula;
    // Dosyadan okunan ön ek, geri yazarken aynen oluşmalı; tanınmayanınki hiç kaldırılmamalı.
    for (const char* f : {"_xlfn._xlws.FILTER(A1:A9,B1:B9>1)", "_xlfn._xlws.SORT(A1:A9)", "_xlfn.UNIQUE(A1:A9)", "_xlfn.LET(_xlpm.x,1,_xlpm.x+1)",
                          "_xlfn.YENIFONKSIYON(1)", "SUM(_xlfn.ANCHORARRAY(A1))", "_xlfn.STDEV.S(A1:A3)"})
        EQUAL(addFunctionPrefixes(stripFunctionPrefixes(f)), f);
    EQUAL(stripFunctionPrefixes("_xlfn._xlws.FILTER(A1,B1)"), "FILTER(A1,B1)");
    EQUAL(stripFunctionPrefixes("_xlfn.YENIFONKSIYON(1)"), "_xlfn.YENIFONKSIYON(1)");
}

TEST(tablo_basvurulari) {
    using namespace formula;
    Table t;
    t.name = "Satış";
    t.sheet = "Veri 1";
    t.range = CellRange::parse("B3:E10");
    t.totalsRows = 1;
    t.columns = {{"ay", 0}, {"adet", 1}, {"birim [tl]", 2}, {"tutar", 3}};  // küçük harfli ad → sıra
    TableSet tables;
    tables.add(t);
    const auto resolve = [&](const char* f, const char* sheet = "Veri 1") { return resolveTables(f, tables, sheet, CellAddress::parse("G5")); };
    EQUAL(resolve("SUM(Satış[Tutar])"), "SUM($E$4:$E$9)");
    EQUAL(resolve("SUM(satış[tutar])", "Başka"), "SUM('Veri 1'!$E$4:$E$9)");
    EQUAL(resolve("Satış[[#This Row],[Adet]]*2"), "$C5*2");
    EQUAL(resolve("SUM(Satış[[#This Row],[Adet]:[Tutar]])"), "SUM($C5:$E5)");
    EQUAL(resolve("COUNTA(Satış[])"), "COUNTA($B$4:$E$9)");
    EQUAL(resolve("COUNTA(Satış[#All])"), "COUNTA($B$3:$E$10)");
    EQUAL(resolve("Satış[[#Headers],[Ay]]"), "$B$3");
    EQUAL(resolve("Satış[[#Totals],[Tutar]]"), "$E$10");
    EQUAL(resolve("ROWS(Satış[[#Headers],[#Data],[Adet]])"), "ROWS($C$3:$C$9)");
    EQUAL(resolve("SUM(Satış['Birim '[TL']])"), "SUM($D$4:$D$9)");
    EQUAL(resolve("SUM(Satış[Yok])"), "SUM(#REF!)");
    EQUAL(resolve("SUM(Başka[Tutar])"), "SUM(Başka[Tutar])");
    EQUAL(resolve("\"Satış[Tutar]\""), "\"Satış[Tutar]\"");
    EQUAL(resolveTables("Satış[[#This Row],[Adet]]", tables, "Veri 1", CellAddress::parse("G20")), "#VALUE!");
}

TEST(kesisim_ve_yayilma_islecleri) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1}, {2}, {3}});
    s.setArrayFormula("B1:B3", "=A1:A3*10");
    s.setCellValue("C2", "=SINGLE(A1:A3)").setCellValue("D1", "=SUM(ANCHORARRAY(B1))").setCellValue("D2", "=ANCHORARRAY(A1)");
    EQUAL(s.getCell("C2").getCalculatedValue(), 2);
    EQUAL(s.getCell("D1").getCalculatedValue(), 60);
    EQUAL(s.getCell("D2").getCalculatedValue(), ErrorCode::Ref);
}

TEST(turkce_formul) {
    const struct {
        const char* turkish;
        const char* english;
    } cases[] = {
        {"=EĞER(A1>0;TOPLA(B1:B5);0,5)", "=IF(A1>0,SUM(B1:B5),0.5)"},
        {"=DÜŞEYARA(A2;Fiyatlar!$A$1:$C$50;3;YANLIŞ)", "=VLOOKUP(A2,Fiyatlar!$A$1:$C$50,3,FALSE)"},
        {"=TOPLA.ÇARPIM((A1:A9=\"x;1,5\")*1,25)", "=SUMPRODUCT((A1:A9=\"x;1,5\")*1.25)"},
        {"=EĞERHATA(1/0;#YOK)", "=IFERROR(1/0,#N/A)"},
        {"='Gelir; Gider'!A1&\"ok\"", "='Gelir; Gider'!A1&\"ok\""},
        {"=TOPLA({1\\2;3\\4})", "=SUM({1,2;3,4})"},
        {"=YADA(DOĞRU;A1)", "=OR(TRUE,A1)"}};
    for (const auto& c : cases) {
        EQUAL(Calculation::fromTurkish(c.turkish), c.english);
        EQUAL(Calculation::toTurkish(c.english), c.turkish);
    }
    // Harf büyüklüğü ve ı/i ayrımı önemli değil; İngilizce adlar da geçer.
    EQUAL(Calculation::fromTurkish("=eğer(a1;min(1;2);MİN(3;4))"), "=IF(a1,MIN(1,2),MIN(3,4))");
    EQUAL(Calculation::fromTurkish("=SUM(A1;,5;1,5E-3)"), "=SUM(A1,.5,1.5E-3)");
    EQUAL(Calculation::fromTurkish("=Ay+AY(A1)"), "=Ay+MONTH(A1)");
    EQUAL(evaluate(Calculation::fromTurkish("=YUVARLA(ORTALAMA(1,5;2,25);1)")), 1.9);
}

TEST(turkce_adlar_cakismaz) {
    // Çevrilen her fonksiyon adı geri dönüşte aynı ada varmalı.
    for (const std::string& name : Calculation::getFunctionNames()) {
        const std::string turkish = Calculation::toTurkish("=" + name + "(1)");
        const std::string back = Calculation::fromTurkish(turkish);
        if (back != "=" + name + "(1)") check::fail("turkce", 0, name + " → " + turkish + " → " + back);
    }
}

TEST(bos_birakilan_arguman) {
    // "DÜŞEYARA(x;A:B;2;)" son argümanı boş verir: varsayılan (yaklaşık) değil, YANLIŞ (tam eşleşme) sayılır.
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1, "a"}, {2, "b"}, {4, "c"}});
    const auto show = [&](const char* f) { return Calculation(wb).calculate(std::string("=") + f, s, CellAddress{4, 9}).toString(); };
    EQUAL(show("VLOOKUP(3,A1:B3,2,)"), "#N/A");
    EQUAL(show("VLOOKUP(3,A1:B3,2)"), "b");
    EQUAL(show("VLOOKUP(4,A1:B3,2,)"), "c");
    EQUAL(show("HLOOKUP(3,A1:B3,2,)"), "#N/A");
    EQUAL(show("MATCH(3,A1:A3,)"), "#N/A");
    EQUAL(show("MATCH(4,A1:A3,)"), "3");
    EQUAL(show("MATCH(3,A1:A3)"), "2");
    EQUAL(show("INDIRECT(\"R2C2\",)"), "b");
    EQUAL(show("LEFT(\"abc\",)&RIGHT(\"abc\",)"), "");
    EQUAL(show("LEFT(\"abc\")&RIGHT(\"abc\")"), "ac");
    EQUAL(show("FIXED(1234.567,)"), "1,235");
    EQUAL(show("DOLLAR(1234.567,)"), "$1,235");
    EQUAL(show("LOG(100,)"), "#NUM!");
    EQUAL(show("WEEKDAY(1,)"), "#NUM!");
    EQUAL(show("SEARCH(\"b\",\"abc\",)"), "#VALUE!");
    EQUAL(show("SUBSTITUTE(\"aa\",\"a\",\"b\",)"), "#VALUE!");
    // Bu işlevlerde Excel de boş argümanı yazılmamış sayar.
    EQUAL(show("ADDRESS(1,1,,,\"S\")"), "S!$A$1");
    EQUAL(show("OFFSET(A1,1,1,,)"), "b");
    EQUAL(show("XLOOKUP(3,A1:A3,B1:B3,,-1)"), "b");
}

TEST(islev_ayrintilari) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1, 2, "x"}, {2, 2, 4}, {3, 2, 5}});
    const auto show = [&](const char* f) { return Calculation(wb).calculate(std::string("=") + f, s, CellAddress{8, 9}).toString(); };
    // 1900 artık yıl sayılır
    EQUAL(show("DATE(1900,2,29)"), "60");
    EQUAL(show("DATE(1900,1,60)"), "60");
    EQUAL(show("DATE(1900,3,0)"), "60");
    EQUAL(show("DATE(1900,2,30)"), "61");
    EQUAL(show("DATEVALUE(\"1900-02-29\")"), "60");
    EQUAL(show("DATEVALUE(\"1901-02-29\")"), "#VALUE!");
    EQUAL(show("DATEVALUE(\"12/2008\")"), "39783");
    EQUAL(show("DATEVALUE(\"10/32\")"), "11963");
    EQUAL(show("DATEVALUE(\"5/13\")=DATE(YEAR(TODAY()),5,13)"), "TRUE");
    // YD: bitiş, başlangıcın yılına taşınır
    EQUAL(show("DATEDIF(DATE(2007,1,1),DATE(2008,7,1),\"yd\")"), "181");
    EQUAL(show("DATEDIF(DATE(2007,12,25),DATE(2010,3,17),\"yd\")"), "82");
    EQUAL(show("DATEDIF(DATE(1960,12,19),DATE(2008,6,28),\"yd\")"), "191");
    EQUAL(show("DATEDIF(DATE(2016,1,1),DATE(2017,12,31),\"yd\")"), "365");
    EQUAL(show("DATEDIF(DATE(1960,12,19),DATE(2012,1,26),\"yd\")"), "38");
    // Ayraç dizisi ve boş ayraç
    EQUAL(show("TEXTAFTER(\"kirmizi-mavi+yesil\",{\"+\",\"-\"})"), "mavi+yesil");
    EQUAL(show("TEXTAFTER(\"kirmizi-mavi+yesil\",{\"+\",\"-\"},2)"), "yesil");
    EQUAL(show("TEXTBEFORE(\"kirmizi-mavi+yesil\",{\"+\",\"-\"},-1)"), "kirmizi-mavi");
    EQUAL(show("TEXTBEFORE(\"a::b:c\",{\":\",\"::\"})&TEXTAFTER(\"a::b:c\",{\":\",\"::\"})"), "ab:c");
    EQUAL(show("TEXTAFTER(\"abc\",\"\")&TEXTBEFORE(\"abc\",\"\")&TEXTBEFORE(\"abc\",\"\",-1)"), "abcabc");
    // Eski Çözümleme Araç Takımı işlevleri mantıksal değer kabul etmez
    for (const char* f : {"BIN2DEC(TRUE)", "DEC2HEX(TRUE)", "ERF(TRUE)", "DELTA(1,TRUE)", "COMPLEX(TRUE,1)", "BESSELJ(TRUE,1)",
                          "EDATE(TRUE,1)", "LCM(6,FALSE)", "MROUND(TRUE,2)", "SQRTPI(TRUE)", "MULTINOMIAL(3,TRUE)"})
        EQUAL(show(f), "#VALUE!");
    EQUAL(show("BESSELJ(0,1)&BESSELI(0,3)&BESSELJ(0,0)"), "001");
    EQUAL(show("LCM(7,0,-1)"), "#NUM!");
    EQUAL(show("SERIESSUM(2,1,2,C1:C3)"), "#VALUE!");
    EQUAL(show("FVSCHEDULE(100,C1:C3)"), "#VALUE!");
    EQUAL(show("XNPV(0.1,C1:C3,A1:A3)"), "#VALUE!");
    EQUAL(show("CHITEST(A1:A3,{1;-1;2})"), "#NUM!");
    EQUAL(show("ROUND(DB(12000,2000,3.5,2,1),3)"), "4651.199");
    EQUAL(show("TYPE(A1:A3)&\"/\"&TYPE(A1)"), "64/1");
    // Sabit ya da diğerlerine bağımlı değişken modelden çıkarılır, katsayısı 0 olur
    EQUAL(show("TREND({1;2;3},B1:B3,{4;5})"), "2");
    EQUAL(show("SUM(LINEST(A1:A3,B1:B3))"), "2");
    EQUAL(show("INDEX(LINEST({3;5;7;9},{1,2;2,4;3,6;4,8}),1,1)"), "0");
    EQUAL(show("INDEX(LINEST({3;5;7;9},{1,2;2,4;3,6;4,8}),1,2)"), "2");
}

TEST(islev_arguman_sayilari) {
    CHECK(Calculation::getFunctionArguments("vlookup") == std::pair(3, 4));
    CHECK(Calculation::getFunctionArguments("SUM") == std::pair(1, -1));
    CHECK(!Calculation::getFunctionArguments("YOK"));
}

TEST(tahvil_gun_sayimi) {
    // Beklenen değerler Excel'indir; 2 ve 3. gün sayım yöntemlerinde belgelenmiş formülden ayrılır.
    const auto price = [](int basis) {
        return evaluate("=PRICE(DATE(2008,2,15),DATE(2017,11,15),0.0575,0.065,100,2," + std::to_string(basis) + ")").number();
    };
    CHECK(std::abs(price(2) - 94.636564030025099) < 1e-10);
    CHECK(std::abs(price(3) - 94.635174796784497) < 1e-10);
    CHECK(std::abs(price(0) - 94.634361621322) < 1e-10);
    const double yield = evaluate("=YIELD(DATE(2008,2,15),DATE(2017,11,15),0.0575,94.6365640300251,100,2,2)").number();
    CHECK(std::abs(yield - 0.065) < 1e-9);
}

TEST(deger_yerel_ayari) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    EQUAL(Calculation(wb).calculate("=VALUE(\"1,234.5\")", s).toString(), "1234.5");
    wb.getFormatOptions() = FormatOptions::forLanguage("tr");
    EQUAL(Calculation(wb).calculate("=VALUE(\"1.234,5\")", s).toString(), "1234.5");
    EQUAL(Calculation(wb).calculate("=VALUE(\"₺1.250,00\")", s).toString(), "1250");
}

TEST(kullanici_islevine_hata) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1, "=1/0"}});
    Calculation c(wb);
    int calls = 0;
    c.registerFunction("SAY", 1, 1, [&](const std::vector<CellArray>& a) {
        ++calls;
        return CellValue(static_cast<double>(a[0].values.size()));
    });
    EQUAL(c.calculate("=SAY(1/0)", s).toString(), "#DIV/0!");
    EQUAL(c.calculate("=SAY(B1)", s).toString(), "#DIV/0!");
    EQUAL(calls, 0);
    EQUAL(c.calculate("=SAY(A1:B1)", s).number(), 2);
}

// Eski Mac dosyalarının 1904 takvimi: aynı günler 1462 eksik numaralanır, sonuçlar değişmez.
TEST(takvim_1904) {
    struct Case {
        const char* formula;  ///< a, b ve c harflerinin yerine günler yazılır
        bool isDate;
    };
    static constexpr Case kCases[] = {
        {"WEEKDAY({a})", false}, {"WEEKDAY({b},2)", false}, {"WEEKNUM({a})", false}, {"WEEKNUM({b},2)", false}, {"WEEKNUM({b},21)", false},
        {"ISOWEEKNUM({a})", false}, {"YEAR({a})", false}, {"MONTH({b})", false}, {"DAY({c})", false}, {"DAYS({b},{a})", false}, {"DAYS360({a},{b})", false},
        {"DAYS360({a},{b},TRUE)", false}, {"DATEDIF({a},{b},\"y\")", false}, {"DATEDIF({a},{b},\"md\")", false}, {"DATEDIF({a},{b},\"yd\")", false},
        {"YEARFRAC({a},{b})", false}, {"YEARFRAC({a},{b},1)", false}, {"YEARFRAC({a},{b},4)", false}, {"NETWORKDAYS({a},{b},{c})", false},
        {"NETWORKDAYS.INTL({a},{b},11,{c})", false}, {"WORKDAY({a},30,{c})", true}, {"WORKDAY({b},-700,{c})", true}, {"WORKDAY.INTL({a},100,\"0000011\",{c})", true},
        {"EDATE({a},1)", true}, {"EDATE({b},-13)", true}, {"EOMONTH({a},0)", true}, {"EOMONTH({b},25)", true}, {"COUPPCD({a},{b},2)", true}, {"COUPNCD({a},{b},4,1)", true},
        {"COUPNUM({a},{b},4)", false}, {"COUPDAYBS({a},{b},2,1)", false}, {"COUPDAYS({a},{b},2,1)", false}, {"COUPDAYSNC({a},{b},2,0)", false},
        {"PRICE({a},{b},0.05,0.06,100,2,1)", false}, {"YIELD({a},{b},0.05,95,100,2,0)", false}, {"DURATION({a},{b},0.05,0.06,2)", false}, {"DISC({a},{b},97,100,1)", false},
        {"ACCRINT({a},{c},{b},0.1,1000,2,0)", false}, {"ACCRINTM({a},{b},0.1,1000,1)", false}, {"AMORLINC(2400,{a},{b},300,1,0.15,1)", false}, {"TBILLPRICE({a},{c},0.09)", false},
        {"XNPV(0.09,H1:H3,G1:G3)", false}, {"XIRR(H1:H3,G1:G3)", false}, {"DATE(2026,2,28)", true}, {"DATEVALUE(\"2026-12-24\")", true}, {"TEXT({a},\"yyyy-mm-dd\")", false}};
    const double days[][3] = {{45322, 47542, 45400}, {46080, 46082, 46081}, {44620, 46446, 44800}, {1500, 40000, 1700}, {42369, 42735, 42600}};
    Workbook wb1900, wb1904;
    wb1904.setDate1904(true);
    for (const auto& d : days) {
        for (Workbook* wb : {&wb1900, &wb1904}) {
            Worksheet& s = wb->getActiveSheet();
            const double shift = wb == &wb1904 ? 1462 : 0;
            for (std::uint32_t i = 0; i < 3; ++i) s.setCellValue(7, i + 1, d[i == 0 ? 0 : 3 - i] - shift).setCellValue(8, i + 1, i == 0 ? -1000.0 : 700.0);
        }
        for (const Case& c : kCases) {
            const auto evaluate = [&](Workbook& wb, double shift) {
                std::string formula = c.formula;
                for (int i = 0; i < 3; ++i) {
                    const std::string mark = {'{', static_cast<char>('a' + i), '}'};
                    for (std::size_t at; (at = formula.find(mark)) != std::string::npos;) formula.replace(at, 3, std::to_string(static_cast<int>(d[i] - shift)));
                }
                return wb.getCalculation().calculate("=" + formula, wb.getActiveSheet());
            };
            const CellValue a = evaluate(wb1900, 0), b = evaluate(wb1904, 1462);
            if (a.isNumber() && b.isNumber()) NEAR(b.number() + (c.isDate ? 1462 : 0), a.number());
            else check::equal(__FILE__, __LINE__, c.formula, b, a);
        }
    }
    // Takvimin başından önceye düşen sonuç
    EQUAL(wb1904.getCalculation().calculate("=EDATE(10,-1)", wb1904.getActiveSheet()), CellValue(ErrorCode::Num));
    EQUAL(wb1904.getCalculation().calculate("=EDATE(0,1)", wb1904.getActiveSheet()), CellValue(31));
}

// Tam haftaları atlayan İŞGÜNÜ, günleri tek tek sayanla aynı sonucu verir.
TEST(isgunu_atlamalari) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    std::vector<int> holidays;
    for (int i = 0; i < 40; ++i) {
        holidays.push_back(46000 + (i * 37) % 500 - 200);
        s.setCellValue(1, static_cast<std::uint32_t>(i + 1), holidays.back());
    }
    const auto weekday = [](int day) { return ((day - 2) % 7 + 7) % 7; };  // 0 = pazartesi
    for (const std::string mask : {"0000011", "1000000", "1111110", "0101010"}) {
        for (int start = 45990; start < 46004; ++start) {
            for (const int n : {1, 2, 5, 6, 11, 40, 173, 300, -1, -4, -9, -90, -211}) {
                int day = start, left = std::abs(n);
                while (left > 0) {
                    day += n > 0 ? 1 : -1;
                    if (mask[static_cast<std::size_t>(weekday(day))] == '0' && std::find(holidays.begin(), holidays.end(), day) == holidays.end()) --left;
                }
                EQUAL(wb.getCalculation().calculate("=WORKDAY.INTL(" + std::to_string(start) + "," + std::to_string(n) + ",\"" + mask + "\",A1:A40)", s), CellValue(day));
            }
        }
    }
    EQUAL(wb.getCalculation().calculate("=WORKDAY(46000,1000000)", s), CellValue(46000 + 1400000));
    EQUAL(wb.getCalculation().calculate("=WORKDAY(46015,0)", s), CellValue(46015));
}
