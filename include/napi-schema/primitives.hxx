#pragma once

#include "schema.hxx"

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>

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

namespace detail {
/**
 * The largest integer a JS number represents exactly.
 */
constexpr double maxSafeInteger = 9007199254740991.0;
} // namespace detail

/**
 * Parses a JS number that is an integer within `minimum` and `maximum`, which are also limited to the safe integer range.
 */
template <typename T> class IntegerSchema : public Schema<IntegerSchema<T>, T> {
	static_assert(std::is_integral_v<T> && !std::is_same_v<T, bool>, "schema::integer<T>() requires an integer type");

  public:
	T parseValue(const Napi::Value &value, const ParseContext &context) const {
		if (!coerced && !value.IsNumber())
			detail::failExpected(value, context, description());

		double number = coerced ? value.ToNumber().DoubleValue() : value.As<Napi::Number>().DoubleValue();

		bool integral = std::isfinite(number) && number == std::trunc(number);
		std::string got = Napi::Number::New(value.Env(), number).ToString().Utf8Value();

		if (integral && std::abs(number) > detail::maxSafeInteger)
			detail::fail(value.Env(), context, "must be a safe integer, got " + got);

		if (!integral || number < lower() || number > upper())
			detail::fail(value.Env(), context, "must be " + description() + ", got " + got);

		return static_cast<T>(number);
	}

	std::string description() const {
		bool lowerBounded = lower() > -detail::maxSafeInteger;
		bool upperBounded = upper() < detail::maxSafeInteger;

		if (!lowerBounded && !upperBounded)
			return "an integer";

		if (!upperBounded && minimum == 0)
			return "a non-negative integer";

		if (!upperBounded)
			return "an integer of at least " + std::to_string(minimum);

		if (!lowerBounded)
			return "an integer of at most " + std::to_string(maximum);

		return "an integer between " + std::to_string(minimum) + " and " + std::to_string(maximum);
	}

	constexpr IntegerSchema coerce() const {
		auto copy = *this;
		copy.coerced = true;
		return copy;
	}

	constexpr IntegerSchema min(T value) const {
		auto copy = *this;
		copy.minimum = value;
		return copy;
	}

	constexpr IntegerSchema max(T value) const {
		auto copy = *this;
		copy.maximum = value;
		return copy;
	}

	T minimum = std::numeric_limits<T>::min();
	T maximum = std::numeric_limits<T>::max();
	bool coerced = false;

  private:
	constexpr double lower() const {
		double bound = static_cast<double>(minimum);
		return bound < -detail::maxSafeInteger ? -detail::maxSafeInteger : bound;
	}

	constexpr double upper() const {
		double bound = static_cast<double>(maximum);
		return bound > detail::maxSafeInteger ? detail::maxSafeInteger : bound;
	}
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

template <typename T = std::int64_t> constexpr IntegerSchema<T> integer() {
	return IntegerSchema<T>{};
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
