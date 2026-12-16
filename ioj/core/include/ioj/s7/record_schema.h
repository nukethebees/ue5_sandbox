#pragma once

namespace ioj::s7 {
template <typename T>
struct RecordSchema;

template <typename T>
struct TypeReader;

template <typename T>
concept Record = requires { RecordSchema<T>::field_names; };
}
