#pragma once

#include "schema.hxx"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

namespace schema {
template <std::size_t Length, typename T> struct Choice {
	char name[Length];
	T value;
};

/**
 * Pairs the JS string `name` with `value` for `schema::enumeration`.
 */
template <std::size_t Length, typename T> constexpr Choice<Length, T> choice(const char (&name)[Length], T value) {
	Choice<Length, T> result{};

	for (std::size_t i = 0; i < Length; ++i)
		result.name[i] = name[i];

	result.value = value;
	return result;
}

/**
 * Parses one of a fixed set of strings into its value; `names` holds each name followed by a null terminator.
 */
template <typename T, std::size_t Count, std::size_t Size>
class EnumerationSchema : public Schema<EnumerationSchema<T, Count, Size>, T> {
  public:
	T parseValue(const Napi::Value &value, const ParseContext &context) const {
		if (!value.IsString())
			detail::failExpected(value, context, "a string");

		std::string name = value.As<Napi::String>().Utf8Value();
		std::size_t offset = 0;

		for (std::size_t i = 0; i < Count; ++i) {
			std::string_view candidate(names + offset);

			if (candidate == name)
				return values[i];

			offset += candidate.size() + 1;
		}

		detail::fail(value.Env(), context, "must be one of " + list() + ", got '" + name + "'");
	}

	std::string list() const {
		std::string result;
		std::size_t offset = 0;

		for (std::size_t i = 0; i < Count; ++i) {
			std::string_view candidate(names + offset);

			if (i)
				result += ", ";

			result += "'" + std::string(candidate) + "'";
			offset += candidate.size() + 1;
		}

		return result;
	}

	char names[Size];
	T values[Count];
};

/**
 * Maps each choice's name to its value, converted to `T`; `T` defaults to the common type of the values.
 */
template <typename T = void, std::size_t... Lengths, typename... Values>
constexpr auto enumeration(const Choice<Lengths, Values> &...choices) {
	static_assert(sizeof...(choices) > 0, "schema::enumeration() requires at least one choice");

	using Result = std::conditional_t<std::is_void_v<T>, std::common_type_t<Values...>, T>;

	EnumerationSchema<Result, sizeof...(choices), (Lengths + ...)> schema{};
	std::size_t offset = 0;
	std::size_t index = 0;

	auto append = [&](const auto &choice) {
		std::string_view name(choice.name);

		for (std::size_t start = 0; start < offset; start += std::string_view(schema.names + start).size() + 1) {
			if (std::string_view(schema.names + start) == name)
				throw std::invalid_argument("duplicate enumeration name");
		}

		for (char character : name)
			schema.names[offset++] = character;

		schema.names[offset++] = '\0';
		schema.values[index++] = static_cast<Result>(choice.value);
	};

	(append(choices), ...);

	return schema;
}
} // namespace schema
