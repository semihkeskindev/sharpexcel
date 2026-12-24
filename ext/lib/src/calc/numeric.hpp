// Fonksiyonların ortak sayısal yöntemleri. Excel hatalarını FormulaError ile bildirirler.
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

namespace sharpexcel::calc::numeric {

inline constexpr double kPi = 3.14159265358979323846;

/// 15 anlamlı basamağa yuvarlar; 3*0.1 = 0.30000000000000004 → 0.3
double tidy(double v);
/// Bölümün yuvarlama artığını yok sayarak taban/tavan: 0.3/0.1 → 3
double stableFloor(double q);
double stableCeil(double q);
/// places basamağa sıfıra doğru (up=false) ya da sıfırdan uzağa (up=true) yuvarlar.
double cutDecimal(double v, int places, bool up);

double factorial(double n);
double combinations(double n, double k);
/// ln(n!) — büyük n için
double logFactorial(double n);

// Olasılık dağılımları
double normalPdf(double z) noexcept;
double normalCdf(double z) noexcept;
double normalInverse(double p);
double gammaP(double a, double x);  ///< düzenlenmiş alt tamamlanmamış gama
double gammaQ(double a, double x);
double betaRegularized(double x, double a, double b);
double studentCdf(double t, double df);
double studentUpper(double t, double df);  ///< P(T > t)
double fUpper(double f, double d1, double d2);
/// f monoton iken f(x) = target çözümü; [low, high] gerekirse genişletilir.
double invert(const std::function<double(double)>& f, double target, double low, double high, bool increasing);

// Tanımlayıcı istatistik
double sum(const std::vector<double>& v) noexcept;  ///< Kahan toplamı
double mean(const std::vector<double>& v);
double sumOfSquaredDeviations(const std::vector<double>& v);
double percentileInclusive(std::vector<double> v, double k);
double percentileExclusive(std::vector<double> v, double k);

/// Newton + ikiye bölme ile f(x) = 0. Bulunamazsa #NUM!
double solve(const std::function<double(double)>& f, double guess, double lowest);

/// En küçük kareler: y ≈ X·b (satır öncelikli, n×k). Sabit terim istenirse sona eklenir.
struct Regression {
    std::vector<double> coefficients;   ///< x1..xk, sabit
    std::vector<double> standardErrors;
    double rSquared = 0;
    double standardError = 0;
    double fStatistic = 0;
    double degreesOfFreedom = 0;
    double regressionSum = 0;
    double residualSum = 0;
};
Regression regress(const std::vector<double>& y, const std::vector<double>& x, std::size_t k, bool constant);

/// Tersini alır (satır öncelikli n×n); tekilse false.
bool invertMatrix(std::vector<double>& m, std::size_t n);
double determinant(std::vector<double> m, std::size_t n);

double besselJ(int n, double x);
double besselY(int n, double x);
double besselI(int n, double x);
double besselK(int n, double x);

// Tarih hesapları (1900 takviminin seri numaraları). Excel'in tarih aralığı dışında #NUM!: denetlenmeyen
// 1E+300 gibi bir tarih, yılları tek tek sayan hesapları bitmez hale getirirdi.
/// Günün saatini atar; 0 – 31.12.9999 dışındaysa #NUM!
double requireDay(double serial);
/// 30/360 gün sayısı: europeanMethod = false ise ABD (NASD) kuralı
double days360(double start, double end, bool europeanMethod);
/// basis: 0 ABD 30/360, 1 gerçek/gerçek, 2 gerçek/360, 3 gerçek/365, 4 Avrupa 30/360
double yearFraction(double start, double end, int basis);
double addMonths(double serial, double months, bool endOfMonth);

}  // namespace sharpexcel::calc::numeric
