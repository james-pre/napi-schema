#pragma once

#include "schema.hxx"

#include <cstdint>
#include <string>

namespace schema {
class BooleanSchema : public Schema<BooleanSchema, bool> {
  public:
	bool parseValue(const Napi::Value &value, const ParseContext &context) const {
		if (coerced)
			return value.ToBoolean().Value();

		if (!value.IsBoolean())
			detail::failExpected(value, context, "a boolean");

		return value.As<Napi::Boolean>().Value();
	}

	constexpr BooleanSchema coerce() const {
		auto copy = *this;
		copy.coerced = true;
		return copy;
	}

	bool coerced = false;
};

class StringSchema : public Schema<StringSchema, std::string> {
  public:
	std::string parseValue(const Napi::Value &value, const ParseContext &context) const {
		if (coerced)
			return value.ToString().Utf8Value();

		if (!value.IsString())
			detail::failExpected(value, context, "a string");

		return value.As<Napi::String>().Utf8Value();
	}

	constexpr StringSchema coerce() const {
		auto copy = *this;
		copy.coerced = true;
		return copy;
	}

	bool coerced = false;
};

class NumberSchema : public Schema<NumberSchema, double> {
  public:
	double parseValue(const Napi::Value &value, const ParseContext &context) const {
		if (coerced)
			return value.ToNumber().DoubleValue();

		if (!value.IsNumber())
			detail::failExpected(value, context, "a number");

		return value.As<Napi::Number>().DoubleValue();
	}

	constexpr NumberSchema coerce() const {
		auto copy = *this;
		copy.coerced = true;
		return copy;
	}

	bool coerced = false;
};

class BigIntSchema : public Schema<BigIntSchema, std::uint64_t> {
  public:
	std::uint64_t parseValue(const Napi::Value &value, const ParseContext &context) const {
		if (!value.IsBigInt())
			detail::failExpected(value, context, "a bigint");

		bool lossless = false;
		std::uint64_t result = value.As<Napi::BigInt>().Uint64Value(&lossless);

		if (!lossless)
			detail::fail(value.Env(), context, "must be a lossless unsigned 64-bit bigint");

		return result;
	}
};

class FunctionSchema : public Schema<FunctionSchema, Napi::Function> {
  public:
	Napi::Function parseValue(const Napi::Value &value, const ParseContext &context) const {
		if (!value.IsFunction())
			detail::failExpected(value, context, "a function");

		return value.As<Napi::Function>();
	}
};

class ValueSchema : public Schema<ValueSchema, Napi::Value> {
  public:
	Napi::Value parseValue(const Napi::Value &value, const ParseContext &) const {
		return value;
	}
};

constexpr BooleanSchema boolean() {
	return BooleanSchema{};
}

constexpr StringSchema string() {
	return StringSchema{};
}

constexpr NumberSchema number() {
	return NumberSchema{};
}

constexpr BigIntSchema bigint() {
	return BigIntSchema{};
}

constexpr FunctionSchema function() {
	return FunctionSchema{};
}

constexpr ValueSchema js_value() {
	return ValueSchema{};
}
} // namespace schema
