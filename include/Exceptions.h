#pragma once
#include <stdexcept>
#include <string>

namespace lifeline {

// Unit V: custom exception hierarchy
class LifeLineException : public std::runtime_error {
public:
    explicit LifeLineException(const std::string& m) : std::runtime_error(m) {}
};
class InvalidInputException : public LifeLineException {
public:
    explicit InvalidInputException(const std::string& m) : LifeLineException("Invalid input: " + m) {}
};
class FileException : public LifeLineException {
public:
    explicit FileException(const std::string& m) : LifeLineException("File error: " + m) {}
};
class ExpiredUnitException : public LifeLineException {
public:
    explicit ExpiredUnitException(const std::string& m) : LifeLineException("Expired unit: " + m) {}
};
class NoCompatibleUnitException : public LifeLineException {
public:
    explicit NoCompatibleUnitException(const std::string& m) : LifeLineException("No compatible unit: " + m) {}
};
class DonorNotEligibleException : public LifeLineException {
public:
    explicit DonorNotEligibleException(const std::string& m) : LifeLineException("Donor not eligible: " + m) {}
};
// Not a LifeLineException on purpose: it must reach main() and end the program
class InputClosedException : public std::runtime_error {
public:
    InputClosedException() : std::runtime_error("input closed") {}
};

}  // namespace lifeline