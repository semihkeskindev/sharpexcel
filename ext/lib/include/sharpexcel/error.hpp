// Exception classes. All of them derive from sharpexcel::Exception.
#pragma once

#include <stdexcept>
#include <string>

namespace sharpexcel {

class Exception : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// The file could not be read: damaged, encrypted or in an unsupported format.
class ReaderException : public Exception {
public:
    using Exception::Exception;
};

/// The file expands to more memory than allowed (a zip bomb, for example).
class LimitException : public ReaderException {
public:
    using ReaderException::ReaderException;
};

/// The file could not be written.
class WriterException : public Exception {
public:
    using Exception::Exception;
};

/// The formula could not be calculated (syntax error, circular reference). Excel errors such as #DIV/0! are not
/// exceptions; they are returned as cell values.
class CalculationException : public Exception {
public:
    using Exception::Exception;
};

}  // namespace sharpexcel
