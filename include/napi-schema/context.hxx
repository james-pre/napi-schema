#pragma once

#include <napi.h>

#ifndef NAPI_CPP_EXCEPTIONS
#error "napi-schema requires node-addon-api C++ exceptions (define NODE_ADDON_API_CPP_EXCEPTIONS)"
#endif

#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>

namespace schema {
namespace detail {
inline bool isIdentifier(std::string_view key) {
	if (key.empty())
		return false;

	unsigned char first = static_cast<unsigned char>(key.front());
	if (!(std::isalpha(first) || key.front() == '_' || key.front() == '$'))
		return false;

	for (char character : key.substr(1)) {
		unsigned char byte = static_cast<unsigned char>(character);
		if (!(std::isalnum(byte) || character == '_' || character == '$'))
			return false;
	}

	return true;
}

inline std::string quotePathKey(std::string_view key) {
	std::string quoted;
	quoted.reserve(key.size() + 4);
	quoted += "[\"";

	for (char character : key) {
		switch (character) {
			case '\\': quoted += "\\\\"; break;
			case '"': quoted += "\\\""; break;
			case '\n': quoted += "\\n"; break;
			case '\r': quoted += "\\r"; break;
			case '\t': quoted += "\\t"; break;
			default: quoted += character; break;
		}
	}

	quoted += "\"]";
	return quoted;
}
} // namespace detail

struct ParseContext {
	std::string path = "$";

	ParseContext child(std::string_view key) const {
		if (detail::isIdentifier(key))
			return ParseContext{path + "." + std::string(key)};

		return ParseContext{path + detail::quotePathKey(key)};
	}

	ParseContext index(std::size_t index) const {
		return ParseContext{path + "[" + std::to_string(index) + "]"};
	}
};

namespace detail {
inline std::string typeName(const Napi::Value &value) {
	if (value.IsUndefined())
		return "undefined";
	if (value.IsNull())
		return "null";
	if (value.IsBoolean())
		return "boolean";
	if (value.IsNumber())
		return "number";
	if (value.IsBigInt())
		return "bigint";
	if (value.IsString())
		return "string";
	if (value.IsArray())
		return "array";
	if (value.IsFunction())
		return "function";
	if (value.IsObject())
		return "object";
	if (value.IsSymbol())
		return "symbol";

	return "value";
}
} // namespace detail

/**
 * Throws a `TypeError` whose message is the path of `context` followed by `message`.
 */
[[noreturn]] inline void fail(const Napi::Env &env, const ParseContext &context, const std::string &message) {
	throw Napi::TypeError::New(env, context.path + " " + message);
}

/**
 * Throws a `TypeError` saying the value at `context` must be `expected`, followed by the value's type.
 */
[[noreturn]] inline void failExpected(
	const Napi::Value &value,
	const ParseContext &context,
	std::string_view expected
) {
	throw Napi::TypeError::New(
		value.Env(), context.path + " must be " + std::string(expected) + ", got " + detail::typeName(value)
	);
}

namespace detail {
using schema::fail;
using schema::failExpected;
} // namespace detail
} // namespace schema
