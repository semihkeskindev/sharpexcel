// İstisna sınıfları. Hepsi sharpexcel::Exception'dan türer.
#pragma once

#include <stdexcept>
#include <string>

namespace sharpexcel {

class Exception : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Dosya okunamadı: bozuk, şifreli ya da desteklenmeyen biçim.
class ReaderException : public Exception {
public:
    using Exception::Exception;
};

/// Dosya, izin verilenden büyük bir belleğe açılıyor (zip bombası gibi).
class LimitException : public ReaderException {
public:
    using ReaderException::ReaderException;
};

/// Dosya yazılamadı.
class WriterException : public Exception {
public:
    using Exception::Exception;
};

/// Formül hesaplanamadı (sözdizimi hatası, döngüsel başvuru). #DIV/0! gibi
/// Excel hataları istisna değildir; hücre değeri olarak döner.
class CalculationException : public Exception {
public:
    using Exception::Exception;
};

}  // namespace sharpexcel
