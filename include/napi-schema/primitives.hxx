#pragma once

#include "schema.hxx"

#include <cstdint>
#include <string>

namespace schema
{
	class BooleanSchema : public Schema<BooleanSchema, bool>
	{
	public:
		bool parseValue(const Napi::Value &value, const ParseContext &context) const
		{
			if (coerce_)
				return value.ToBoolean().Value();

			if (!value.IsBoolean())
				detail::failExpected(value, context, "a boolean");

			return value.As<Napi::Boolean>().Value();
		}

		BooleanSchema coerce() const
		{
			auto copy = *this;
			copy.coerce_ = true;
			return copy;
		}

	private:
		bool coerce_ = false;
	};

	class StringSchema : public Schema<StringSchema, std::string>
	{
	public:
		std::string parseValue(const Napi::Value &value, const ParseContext &context) const
		{
			if (coerce_)
				return value.ToString().Utf8Value();

			if (!value.IsString())
				detail::failExpected(value, context, "a string");

			return value.As<Napi::String>().Utf8Value();
		}

		StringSchema coerce() const
		{
			auto copy = *this;
			copy.coerce_ = true;
			return copy;
		}

	private:
		bool coerce_ = false;
	};

	class NumberSchema : public Schema<NumberSchema, double>
	{
	public:
		double parseValue(const Napi::Value &value, const ParseContext &context) const
		{
			if (coerce_)
				return value.ToNumber().DoubleValue();

			if (!value.IsNumber())
				detail::failExpected(value, context, "a number");

			return value.As<Napi::Number>().DoubleValue();
		}

		NumberSchema coerce() const
		{
			auto copy = *this;
			copy.coerce_ = true;
			return copy;
		}

	private:
		bool coerce_ = false;
	};

	class BigIntSchema : public Schema<BigIntSchema, std::uint64_t>
	{
	public:
		std::uint64_t parseValue(const Napi::Value &value, const ParseContext &context) const
		{
			if (!value.IsBigInt())
				detail::failExpected(value, context, "a bigint");

			bool lossless = false;
			std::uint64_t result = value.As<Napi::BigInt>().Uint64Value(&lossless);

			if (!lossless)
				detail::fail(value.Env(), context, "must be a lossless unsigned 64-bit bigint");

			return result;
		}
	};

	class FunctionSchema : public Schema<FunctionSchema, Napi::Function>
	{
	public:
		Napi::Function parseValue(const Napi::Value &value, const ParseContext &context) const
		{
			if (!value.IsFunction())
				detail::failExpected(value, context, "a function");

			return value.As<Napi::Function>();
		}
	};

	class ValueSchema : public Schema<ValueSchema, Napi::Value>
	{
	public:
		Napi::Value parseValue(const Napi::Value &value, const ParseContext &) const
		{
			return value;
		}
	};

	inline BooleanSchema boolean()
	{
		return BooleanSchema{};
	}

	inline StringSchema string()
	{
		return StringSchema{};
	}

	inline NumberSchema number()
	{
		return NumberSchema{};
	}

	inline BigIntSchema bigint()
	{
		return BigIntSchema{};
	}

	inline FunctionSchema function()
	{
		return FunctionSchema{};
	}

	inline ValueSchema js_value()
	{
		return ValueSchema{};
	}
}
