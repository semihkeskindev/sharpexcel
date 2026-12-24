// Formula notation of Turkish Excel ↔ the English notation stored in files.
#include <iterator>
#include <string>
#include <unordered_map>
#include <utility>

#include "core/names.hpp"
#include "formula/lexer.hpp"
#include "sharpexcel/calculation.hpp"
#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel {

namespace {

using Pair = std::pair<std::string_view, std::string_view>;

/// Functions whose names differ in Turkish. The counterparts of IMSUB/IMSUM are swapped: in Turkish Excel
/// SANTOPLA subtracts and SANÇIKAR adds.
constexpr Pair kFunctions[] = {
    {"ABS", "MUTLAK"}, {"ACCRINT", "GERÇEKFAİZ"}, {"ACCRINTM", "GERÇEKFAİZV"}, {"ADDRESS", "ADRES"}, {"AGGREGATE", "TOPLAMA"}, {"AND", "VE"},
    {"ARABIC", "ARAP"}, {"AREAS", "ALANSAY"}, {"ARRAYTOTEXT", "DİZİMETİN"}, {"ASIN", "ASİN"}, {"ASINH", "ASİNH"}, {"AVEDEV", "ORTSAP"},
    {"AVERAGE", "ORTALAMA"}, {"AVERAGEA", "ORTALAMAA"}, {"AVERAGEIF", "EĞERORTALAMA"}, {"AVERAGEIFS", "ÇOKEĞERORTALAMA"}, {"BAHTTEXT", "BAHTMETİN"},
    {"BASE", "TABAN"}, {"BETA.DIST", "BETA.DAĞ"}, {"BETA.INV", "BETA.TERS"}, {"BETADIST", "BETADAĞ"}, {"BETAINV", "BETATERS"},
    {"BINOM.DIST", "BİNOM.DAĞ"}, {"BINOM.DIST.RANGE", "BİNOM.DAĞ.ARALIK"}, {"BINOM.INV", "BİNOM.TERS"}, {"BINOMDIST", "BİNOMDAĞ"},
    {"BITAND", "BİTVE"}, {"BITLSHIFT", "BİTSOLAKAYDIR"}, {"BITOR", "BİTVEYA"}, {"BITRSHIFT", "BİTSAĞAKAYDIR"}, {"BITXOR", "BİTÖZELVEYA"},
    {"CEILING", "TAVANAYUVARLA"}, {"CEILING.MATH", "TAVANAYUVARLA.MATEMATİK"}, {"CEILING.PRECISE", "TAVANAYUVARLA.DUYARLI"}, {"CELL", "HÜCRE"},
    {"CHAR", "DAMGA"}, {"CHIDIST", "KİKAREDAĞ"}, {"CHIINV", "KİKARETERS"}, {"CHISQ.DIST", "KİKARE.DAĞ"}, {"CHISQ.DIST.RT", "KİKARE.DAĞ.SAĞK"},
    {"CHISQ.INV", "KİKARE.TERS"}, {"CHISQ.INV.RT", "KİKARE.TERS.SAĞK"}, {"CHISQ.TEST", "KİKARE.TEST"}, {"CHITEST", "KİKARETEST"},
    {"CHOOSE", "ELEMAN"}, {"CHOOSECOLS", "SÜTUNSEÇ"}, {"CHOOSEROWS", "SATIRSEÇ"}, {"CLEAN", "TEMİZ"}, {"CODE", "KOD"}, {"COLUMN", "SÜTUN"},
    {"COLUMNS", "SÜTUNSAY"}, {"COMBIN", "KOMBİNASYON"}, {"COMBINA", "KOMBİNASYONA"}, {"COMPLEX", "KARMAŞIK"}, {"CONCAT", "ARALIKBİRLEŞTİR"},
    {"CONCATENATE", "BİRLEŞTİR"}, {"CONFIDENCE", "GÜVENİRLİK"}, {"CONFIDENCE.NORM", "GÜVENİLİRLİK.NORM"}, {"CONFIDENCE.T", "GÜVENİLİRLİK.T"},
    {"CONVERT", "ÇEVİR"}, {"CORREL", "KORELASYON"}, {"COUNT", "BAĞ_DEĞ_SAY"}, {"COUNTA", "BAĞ_DEĞ_DOLU_SAY"}, {"COUNTBLANK", "BOŞLUKSAY"},
    {"COUNTIF", "EĞERSAY"}, {"COUNTIFS", "ÇOKEĞERSAY"}, {"COUPDAYBS", "KUPONGÜNBD"}, {"COUPDAYS", "KUPONGÜN"}, {"COUPDAYSNC", "KUPONGÜNDSK"},
    {"COUPNCD", "KUPONGÜNSKT"}, {"COUPNUM", "KUPONSAYI"}, {"COUPPCD", "KUPONGÜNÖKT"}, {"COVAR", "KOVARYANS"}, {"COVARIANCE.P", "KOVARYANS.P"},
    {"COVARIANCE.S", "KOVARYANS.S"}, {"CRITBINOM", "KRİTİKBİNOM"}, {"CUMIPMT", "TOPÖDENENFAİZ"}, {"CUMPRINC", "TOPANAPARA"}, {"DATE", "TARİH"},
    {"DATEDIF", "ETARİHLİ"}, {"DATEVALUE", "TARİHSAYISI"}, {"DAVERAGE", "VSEÇORT"}, {"DAY", "GÜN"}, {"DAYS", "GÜNSAY"}, {"DAYS360", "GÜN360"},
    {"DB", "AZALANBAKİYE"}, {"DCOUNT", "VSEÇSAY"}, {"DCOUNTA", "VSEÇSAYDOLU"}, {"DDB", "ÇİFTAZALANBAKİYE"}, {"DECIMAL", "ONDALIK"},
    {"DEGREES", "DERECE"}, {"DEVSQ", "SAPKARE"}, {"DGET", "VAL"}, {"DISC", "İNDİRİM"}, {"DMAX", "VSEÇMAK"}, {"DMIN", "VSEÇMİN"}, {"DOLLAR", "LİRA"},
    {"DOLLARDE", "LİRAON"}, {"DOLLARFR", "LİRAKES"}, {"DPRODUCT", "VSEÇÇARP"}, {"DROP", "BIRAK"}, {"DSTDEV", "VSEÇSTDSAPMA"},
    {"DSTDEVP", "VSEÇSTDSAPMAS"}, {"DSUM", "VSEÇTOPLA"}, {"DURATION", "SÜRE"}, {"DVAR", "VSEÇVAR"}, {"DVARP", "VSEÇVARS"}, {"EDATE", "SERİTARİH"},
    {"EFFECT", "ETKİN"}, {"ENCODEURL", "URLKODLA"}, {"EOMONTH", "SERİAY"}, {"ERF", "HATAİŞLEV"}, {"ERF.PRECISE", "HATAİŞLEV.DUYARLI"},
    {"ERFC", "TÜMHATAİŞLEV"}, {"ERFC.PRECISE", "TÜMHATAİŞLEV.DUYARLI"}, {"ERROR.TYPE", "HATA.TİPİ"}, {"EVEN", "ÇİFT"}, {"EXACT", "ÖZDEŞ"},
    {"EXP", "ÜS"}, {"EXPAND", "GENİŞLET"}, {"EXPON.DIST", "ÜSTEL.DAĞ"}, {"EXPONDIST", "ÜSTELDAĞ"}, {"F.DIST", "F.DAĞ"}, {"F.DIST.RT", "F.DAĞ.SAĞK"},
    {"F.INV", "F.TERS"}, {"F.INV.RT", "F.TERS.SAĞK"}, {"FACT", "ÇARPINIM"}, {"FACTDOUBLE", "ÇİFTFAKTÖR"}, {"FALSE", "YANLIŞ"}, {"FDIST", "FDAĞ"},
    {"FILTER", "FİLTRE"}, {"FIND", "BUL"}, {"FINDB", "BULB"}, {"FINV", "FTERS"}, {"FISHERINV", "FISHERTERS"}, {"FIXED", "SAYIDÜZENLE"},
    {"FLOOR", "TABANAYUVARLA"}, {"FLOOR.MATH", "TABANAYUVARLA.MATEMATİK"}, {"FLOOR.PRECISE", "TABANAYUVARLA.DUYARLI"}, {"FORECAST", "TAHMİN"},
    {"FORECAST.LINEAR", "TAHMİN.DOĞRUSAL"}, {"FORMULATEXT", "FORMÜLMETNİ"}, {"FREQUENCY", "SIKLIK"}, {"FV", "GD"}, {"FVSCHEDULE", "GDPROGRAM"},
    {"GAMMA", "GAMA"}, {"GAMMA.DIST", "GAMA.DAĞ"}, {"GAMMA.INV", "GAMA.TERS"}, {"GAMMADIST", "GAMADAĞ"}, {"GAMMAINV", "GAMATERS"},
    {"GAMMALN", "GAMALN"}, {"GAMMALN.PRECISE", "GAMALN.DUYARLI"}, {"GCD", "OBEB"}, {"GEOMEAN", "GEOORT"}, {"GESTEP", "BESINIR"},
    {"GETPIVOTDATA", "ÖZETVERİAL"}, {"GROWTH", "BÜYÜME"}, {"HARMEAN", "HARORT"}, {"HLOOKUP", "YATAYARA"}, {"HOUR", "SAAT"}, {"HSTACK", "YATAYYIĞ"},
    {"HYPERLINK", "KÖPRÜ"}, {"HYPGEOM.DIST", "HİPERGEOM.DAĞ"}, {"HYPGEOMDIST", "HİPERGEOMDAĞ"}, {"IF", "EĞER"}, {"IFERROR", "EĞERHATA"},
    {"IFNA", "EĞERYOKSA"}, {"IFS", "ÇOKEĞER"}, {"IMABS", "SANMUTLAK"}, {"IMAGINARY", "SANAL"}, {"IMARGUMENT", "SANBAĞ_DEĞİŞKEN"},
    {"IMCONJUGATE", "SANEŞLENEK"}, {"IMCOS", "SANCOS"}, {"IMCOSH", "SANCOSH"}, {"IMCOT", "SANCOT"}, {"IMCSC", "SANCSC"}, {"IMCSCH", "SANCSCH"},
    {"IMDIV", "SANBÖL"}, {"IMEXP", "SANÜS"}, {"IMLN", "SANLN"}, {"IMLOG10", "SANLOG10"}, {"IMLOG2", "SANLOG2"}, {"IMPOWER", "SANKUVVET"},
    {"IMPRODUCT", "SANÇARP"}, {"IMREAL", "SANGERÇEK"}, {"IMSEC", "SANSEC"}, {"IMSECH", "SANSECH"}, {"IMSIN", "SANSIN"}, {"IMSINH", "SANSINH"},
    {"IMSQRT", "SANKAREKÖK"}, {"IMSUB", "SANTOPLA"}, {"IMSUM", "SANÇIKAR"}, {"IMTAN", "SANTAN"}, {"INDEX", "İNDİS"}, {"INDIRECT", "DOLAYLI"},
    {"INFO", "BİLGİ"}, {"INT", "TAMSAYI"}, {"INTERCEPT", "KESMENOKTASI"}, {"INTRATE", "FAİZORANI"}, {"IPMT", "FAİZTUTARI"}, {"IRR", "İÇ_VERİM_ORANI"},
    {"ISBLANK", "EBOŞSA"}, {"ISERR", "EHATA"}, {"ISERROR", "EHATALIYSA"}, {"ISEVEN", "ÇİFTMİ"}, {"ISFORMULA", "EFORMÜLSE"},
    {"ISLOGICAL", "EMANTIKSALSA"}, {"ISNA", "EYOKSA"}, {"ISNONTEXT", "EMETİNDEĞİLSE"}, {"ISNUMBER", "ESAYIYSA"}, {"ISO.CEILING", "ISO.TAVAN"},
    {"ISODD", "TEKMİ"}, {"ISOWEEKNUM", "ISOHAFTASAY"}, {"ISREF", "EREFSE"}, {"ISTEXT", "EMETİNSE"}, {"KURT", "BASIKLIK"}, {"LARGE", "BÜYÜK"},
    {"LCM", "OKEK"}, {"LEFT", "SOLDAN"}, {"LEFTB", "SOLB"}, {"LEN", "UZUNLUK"}, {"LENB", "UZUNLUKB"}, {"LINEST", "DOT"}, {"LOGEST", "LOT"},
    {"LOGINV", "LOGTERS"}, {"LOGNORM.DIST", "LOGNORM.DAĞ"}, {"LOGNORM.INV", "LOGNORM.TERS"}, {"LOGNORMDIST", "LOGNORMDAĞ"}, {"LOOKUP", "ARA"},
    {"LOWER", "KÜÇÜKHARF"}, {"MATCH", "KAÇINCI"}, {"MAX", "MAK"}, {"MAXA", "MAKA"}, {"MAXIFS", "ÇOKEĞERMAK"}, {"MDETERM", "DETERMİNANT"},
    {"MDURATION", "MSÜRE"}, {"MEDIAN", "ORTANCA"}, {"MID", "PARÇAAL"}, {"MIDB", "ORTAB"}, {"MIN", "MİN"}, {"MINA", "MİNA"}, {"MINIFS", "ÇOKEĞERMİN"},
    {"MINUTE", "DAKİKA"}, {"MINVERSE", "DİZEY_TERS"}, {"MIRR", "D_İÇ_VERİM_ORANI"}, {"MMULT", "DÇARP"}, {"MODE", "ENÇOK_OLAN"},
    {"MODE.MULT", "ENÇOK_OLAN.ÇOK"}, {"MODE.SNGL", "ENÇOK_OLAN.TEK"}, {"MONTH", "AY"}, {"MROUND", "KYUVARLA"}, {"MULTINOMIAL", "ÇOKTERİMLİ"},
    {"MUNIT", "BİRİMMATRİS"}, {"N", "S"}, {"NA", "YOKSAY"}, {"NEGBINOM.DIST", "NEGBİNOM.DAĞ"}, {"NEGBINOMDIST", "NEGBİNOMDAĞ"},
    {"NETWORKDAYS", "TAMİŞGÜNÜ"}, {"NETWORKDAYS.INTL", "TAMİŞGÜNÜ.ULUSL"}, {"NOMINAL", "NOMİNAL"}, {"NORM.DIST", "NORM.DAĞ"},
    {"NORM.INV", "NORM.TERS"}, {"NORM.S.DIST", "NORM.S.DAĞ"}, {"NORM.S.INV", "NORM.S.TERS"}, {"NORMDIST", "NORMDAĞ"}, {"NORMINV", "NORMTERS"},
    {"NORMSDIST", "NORMSDAĞ"}, {"NORMSINV", "NORMSTERS"}, {"NOT", "DEĞİL"}, {"NOW", "ŞİMDİ"}, {"NPER", "TAKSİT_SAYISI"}, {"NPV", "NBD"},
    {"NUMBERVALUE", "SAYIDEĞERİ"}, {"ODD", "TEK"}, {"ODDFPRICE", "TEKYDEĞER"}, {"ODDFYIELD", "TEKYÖDEME"}, {"ODDLPRICE", "TEKSDEĞER"},
    {"ODDLYIELD", "TEKSÖDEME"}, {"OFFSET", "KAYDIR"}, {"OR", "YADA"}, {"PDURATION", "PSÜRE"}, {"PERCENTILE", "YÜZDEBİRLİK"},
    {"PERCENTILE.EXC", "YÜZDEBİRLİK.HRC"}, {"PERCENTILE.INC", "YÜZDEBİRLİK.DHL"}, {"PERCENTRANK", "YÜZDERANK"}, {"PERCENTRANK.EXC", "YÜZDERANK.HRC"},
    {"PERCENTRANK.INC", "YÜZDERANK.DHL"}, {"PERMUT", "PERMÜTASYON"}, {"PERMUTATIONA", "PERMÜTASYONA"}, {"PHONETIC", "SES"}, {"PI", "Pİ"},
    {"PMT", "DEVRESEL_ÖDEME"}, {"POISSON.DIST", "POISSON.DAĞ"}, {"POWER", "KUVVET"}, {"PPMT", "ANA_PARA_ÖDEMESİ"}, {"PRICE", "DEĞER"},
    {"PRICEDISC", "DEĞERİND"}, {"PRICEMAT", "DEĞERVADE"}, {"PROB", "OLASILIK"}, {"PRODUCT", "ÇARPIM"}, {"PROPER", "YAZIM.DÜZENİ"}, {"PV", "BD"},
    {"QUARTILE", "DÖRTTEBİRLİK"}, {"QUARTILE.EXC", "DÖRTTEBİRLİK.HRC"}, {"QUARTILE.INC", "DÖRTTEBİRLİK.DHL"}, {"QUOTIENT", "BÖLÜM"},
    {"RADIANS", "RADYAN"}, {"RAND", "S_SAYI_ÜRET"}, {"RANDARRAY", "RASGDİZİ"}, {"RANDBETWEEN", "RASTGELEARADA"}, {"RANK.AVG", "RANK.ORT"},
    {"RANK.EQ", "RANK.EŞİT"}, {"RATE", "FAİZ_ORANI"}, {"RECEIVED", "GETİRİ"}, {"REPLACE", "DEĞİŞTİR"}, {"REPLACEB", "DEĞİŞTİRB"}, {"REPT", "YİNELE"},
    {"RIGHT", "SAĞDAN"}, {"RIGHTB", "SAĞB"}, {"ROMAN", "ROMEN"}, {"ROUND", "YUVARLA"}, {"ROUNDDOWN", "AŞAĞIYUVARLA"}, {"ROUNDUP", "YUKARIYUVARLA"},
    {"ROW", "SATIR"}, {"ROWS", "SATIRSAY"}, {"RRI", "GERÇEKLEŞENYATIRIMGETİRİSİ"}, {"RSQ", "RKARE"}, {"RTD", "GZV"}, {"SEARCH", "MBUL"},
    {"SEARCHB", "ARAB"}, {"SECOND", "SANİYE"}, {"SEQUENCE", "SIRALI"}, {"SERIESSUM", "SERİTOPLA"}, {"SHEET", "SAYFA"}, {"SHEETS", "SAYFALAR"},
    {"SIGN", "İŞARET"}, {"SIN", "SİN"}, {"SINH", "SİNH"}, {"SKEW", "ÇARPIKLIK"}, {"SKEW.P", "ÇARPIKLIK.P"}, {"SLN", "DA"}, {"SLOPE", "EĞİM"},
    {"SMALL", "KÜÇÜK"}, {"SORT", "SIRALA"}, {"SORTBY", "SIRALAÖLÇÜT"}, {"SQRT", "KAREKÖK"}, {"SQRTPI", "KAREKÖKPİ"},
    {"STANDARDIZE", "STANDARTLAŞTIRMA"}, {"STDEV", "STDSAPMA"}, {"STDEV.P", "STDSAPMA.P"}, {"STDEV.S", "STDSAPMA.S"}, {"STDEVA", "STDSAPMAA"},
    {"STDEVP", "STDSAPMAS"}, {"STDEVPA", "STDSAPMASA"}, {"STEYX", "STHYX"}, {"SUBSTITUTE", "YERİNEKOY"}, {"SUBTOTAL", "ALTTOPLAM"}, {"SUM", "TOPLA"},
    {"SUMIF", "ETOPLA"}, {"SUMIFS", "ÇOKETOPLA"}, {"SUMPRODUCT", "TOPLA.ÇARPIM"}, {"SUMSQ", "TOPKARE"}, {"SUMX2MY2", "TOPX2EY2"},
    {"SUMX2PY2", "TOPX2AY2"}, {"SUMXMY2", "TOPXEY2"}, {"SWITCH", "İLKEŞLEŞEN"}, {"SYD", "YAT"}, {"T", "M"}, {"T.DIST", "T.DAĞ"},
    {"T.DIST.2T", "T.DAĞ.2K"}, {"T.DIST.RT", "T.DAĞ.SAĞK"}, {"T.INV", "T.TERS"}, {"T.INV.2T", "T.TERS.2K"}, {"TAKE", "AL"}, {"TBILLEQ", "HTAHEŞ"},
    {"TBILLPRICE", "HTAHDEĞER"}, {"TBILLYIELD", "HTAHÖDEME"}, {"TDIST", "TDAĞ"}, {"TEXT", "METNEÇEVİR"}, {"TEXTAFTER", "SONRAKİMETİN"},
    {"TEXTBEFORE", "ÖNCEKİMETİN"}, {"TEXTJOIN", "METİNBİRLEŞTİR"}, {"TEXTSPLIT", "METİNBÖL"}, {"TIME", "ZAMAN"}, {"TIMEVALUE", "ZAMANSAYISI"},
    {"TINV", "TTERS"}, {"TOCOL", "SÜTUNA"}, {"TODAY", "BUGÜN"}, {"TOROW", "SATIRA"}, {"TRANSPOSE", "DEVRİK_DÖNÜŞÜM"}, {"TREND", "EĞİLİM"},
    {"TRIM", "KIRP"}, {"TRIMMEAN", "KIRPORTALAMA"}, {"TRUE", "DOĞRU"}, {"TRUNC", "NSAT"}, {"TYPE", "TÜR"}, {"UNICHAR", "UNICODEKARAKTERİ"},
    {"UNIQUE", "BENZERSİZ"}, {"UPPER", "BÜYÜKHARF"}, {"VALUE", "SAYIYAÇEVİR"}, {"VALUETOTEXT", "DEĞERMETİN"}, {"VARP", "VARS"}, {"VARPA", "VARSA"},
    {"VDB", "DAB"}, {"VLOOKUP", "DÜŞEYARA"}, {"VSTACK", "DÜŞEYYIĞ"}, {"WEEKDAY", "HAFTANINGÜNÜ"}, {"WEEKNUM", "HAFTASAY"},
    {"WEIBULL.DIST", "WEIBULL.DAĞ"}, {"WORKDAY", "İŞGÜNÜ"}, {"WORKDAY.INTL", "İŞGÜNÜ.ULUSL"}, {"WRAPCOLS", "SÜTUNSAR"}, {"WRAPROWS", "SATIRSAR"},
    {"XIRR", "AİÇVERİMORANI"}, {"XLOOKUP", "ÇAPRAZARA"}, {"XMATCH", "ÇAPRAZEŞLEŞTİR"}, {"XNPV", "ANBD"}, {"XOR", "ÖZELVEYA"}, {"YEAR", "YIL"},
    {"YEARFRAC", "YILORAN"}, {"YIELD", "ÖDEME"}, {"YIELDDISC", "ÖDEMEİND"}, {"YIELDMAT", "ÖDEMEVADE"}};

/// A key that ignores case and the difference between ı and i: "eğer", "MİN" and "MIN" are found.
std::string key(std::string_view name) {
    std::string out;
    for (char32_t c : text::toUtf32(name)) {
        if (c == U'I' || c == U'\u0130' || c == U'\u0131') c = U'i';
        text::appendUtf8(out, c);
    }
    return text::lower(out);
}

const std::string_view* toEnglish(std::string_view name) {
    static const auto map = [] {
        std::unordered_map<std::string, std::string_view> m;
        for (const auto& [english, turkish] : kFunctions) m.emplace(key(turkish), english);
        return m;
    }();
    const auto it = map.find(key(name));
    return it == map.end() ? nullptr : &it->second;
}

const std::string_view* toTurkishName(std::string_view name) {
    static const auto map = [] {
        std::unordered_map<std::string_view, std::string_view> m;
        for (const auto& [english, turkish] : kFunctions) m.emplace(english, turkish);
        return m;
    }();
    const auto it = map.find(name);
    return it == map.end() ? nullptr : &it->second;
}

bool isWordStart(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '$' || static_cast<unsigned char>(c) >= 0x80;
}

}  // namespace

std::string Calculation::fromTurkish(std::string_view s) {
    std::string out;
    int braces = 0;
    for (std::size_t i = 0; i < s.size();) {
        const char c = s[i];
        if (c == '"' || c == '\'') {
            // Text and quoted sheet names pass through unchanged; a doubled quote is an escape.
            std::size_t end = i + 1;
            while (end < s.size() && (s[end] != c || (end + 1 < s.size() && s[end + 1] == c))) end += s[end] == c ? 2 : 1;
            end = end < s.size() ? end + 1 : s.size();
            out += s.substr(i, end - i);
            i = end;
        } else if (c == '#') {
            bool found = false;
            for (std::size_t code = 0; code < std::size(detail::kTurkishErrors) && !found; ++code) {
                if (!text::startsWith(s.substr(i), detail::kTurkishErrors[code])) continue;
                out += errorText(static_cast<ErrorCode>(code));
                i += detail::kTurkishErrors[code].size();
                found = true;
            }
            if (!found) out += s[i++];
        } else if (text::isDigit(c) || (c == ',' && i + 1 < s.size() && text::isDigit(s[i + 1]) && (i == 0 || !text::isDigit(s[i - 1])))) {
            while (i < s.size() && text::isDigit(s[i])) out += s[i++];
            if (i + 1 < s.size() && s[i] == ',' && text::isDigit(s[i + 1])) {
                out += '.';
                ++i;
                while (i < s.size() && text::isDigit(s[i])) out += s[i++];
            }
            if (i + 1 < s.size() && (s[i] == 'E' || s[i] == 'e') && (text::isDigit(s[i + 1]) || s[i + 1] == '+' || s[i + 1] == '-')) {
                out += s[i++];
                out += s[i++];
                while (i < s.size() && text::isDigit(s[i])) out += s[i++];
            }
        } else if (isWordStart(c)) {
            std::size_t end = i;
            while (end < s.size() && (isWordStart(s[end]) || text::isDigit(s[end]) || s[end] == '.')) ++end;
            const std::string_view word = s.substr(i, end - i);
            i = end;
            const bool call = end < s.size() && s[end] == '(';
            const bool sheet = end < s.size() && s[end] == '!';
            const std::string_view* english = sheet ? nullptr : toEnglish(word);
            // A name without parentheses is translated only if it is TRUE/FALSE; the others may be defined
            // names.
            if (english && (call || *english == "TRUE" || *english == "FALSE")) out += *english;
            else out += word;
        } else {
            if (c == '{') ++braces;
            if (c == '}') --braces;
            if (c == ';') out += braces > 0 ? ';' : ',';
            else if (c == '\\' && braces > 0) out += ',';
            else out += c;
            ++i;
        }
    }
    return out;
}

std::string Calculation::toTurkish(std::string_view source) {
    using Type = formula::TokenType;
    std::string out;
    std::size_t copied = 0;
    int braces = 0;
    for (const formula::Token& token : formula::tokenize(source)) {
        std::string replacement;
        switch (token.type) {
            case Type::Number: replacement = text::replaceAll(std::string(source.substr(token.begin, token.end - token.begin)), ".", ","); break;
            case Type::Function:
            case Type::Name: {
                const std::string name = text::asciiUpper(token.text);
                const std::string_view* turkish = toTurkishName(name);
                if (!turkish || (token.type == Type::Name && name != "TRUE" && name != "FALSE")) continue;
                replacement = std::string(*turkish);
                break;
            }
            case Type::Error: replacement = std::string(detail::kTurkishErrors[static_cast<std::size_t>(token.error)]); break;
            case Type::OpenBrace: ++braces; continue;
            case Type::CloseBrace: --braces; continue;
            case Type::Comma: replacement = braces > 0 ? "\\" : ";"; break;
            default: continue;
        }
        out += source.substr(copied, token.begin - copied);
        out += replacement;
        copied = token.end;
    }
    return out += source.substr(copied);
}

}  // namespace sharpexcel
