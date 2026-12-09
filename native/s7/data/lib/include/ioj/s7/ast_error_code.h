#pragma once

namespace ioj::s7 {
enum class AstErrorCode {
    FileOpenFailed,
    FileReadFailed,
    EvaluationFailed,
    UnsupportedValue,
    ImproperList,
    CyclicStructure,
    LimitExceeded,
    ExpectedRecord,
    InvalidType,
    InvalidNumber,
    UnknownSymbol,
    InvalidSymbol
};
}
