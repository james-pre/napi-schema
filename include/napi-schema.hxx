#pragma once

#include <napi.h>

#ifndef NAPI_CPP_EXCEPTIONS
#error "napi-schema requires node-addon-api C++ exceptions (define NODE_ADDON_API_CPP_EXCEPTIONS)"
#endif

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace schema
{
	namespace detail
	{
		inline bool isIdentifier(std::string_view key)
		{
			if (key.empty())
				return false;

			unsigned char first = static_cast<unsigned char>(key.front());
			if (!(std::isalpha(first) || key.front() == '_' || key.front() == '$'))
				return false;

			for (char character : key.substr(1))
			{
				unsigned char byte = static_cast<unsigned char>(character);
				if (!(std::isalnum(byte) || character == '_' || character == '$'))
					return false;
			}

			return true;
		}

		inline std::string quotePathKey(std::string_view key)
		{
			std::string quoted;
			quoted.reserve(key.size() + 4);
			quoted += "[\"";

			for (char character : key)
			{
				switch (character)
				{
				case '\\':
					quoted += "\\\\";
					break;
				case '"':
					quoted += "\\\"";
					break;
				case '\n':
					quoted += "\\n";
					break;
				case '\r':
					quoted += "\\r";
					break;
				case '\t':
					quoted += "\\t";
					break;
				default:
					quoted += character;
					break;
				}
			}

			quoted += "\"]";
			return quoted;
		}
	}

	struct ParseContext
	{
		std::string path = "$";

		ParseContext child(std::string_view key) const
		{
			if (detail::isIdentifier(key))
				return ParseContext{path + "." + std::string(key)};

			return ParseContext{path + detail::quotePathKey(key)};
		}

		ParseContext index(std::size_t index) const
		{
			return ParseContext{path + "[" + std::to_string(index) + "]"};
		}
	};

	namespace detail
	{
		inline std::string typeName(const Napi::Value &value)
		{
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

		[[noreturn]] inline void fail(const Napi::Env &env, const ParseContext &context, const std::string &message)
		{
			throw Napi::TypeError::New(env, context.path + " " + message);
		}

		[[noreturn]] inline void failExpected(const Napi::Value &value, const ParseContext &context, std::string_view expected)
		{
			throw Napi::TypeError::New(value.Env(), context.path + " must be " + std::string(expected) + ", got " + typeName(value));
		}

		inline Napi::Object objectFromValue(const Napi::Value &value, const ParseContext &context, bool coerce, bool plainOnly)
		{
			if (value.IsUndefined() || value.IsNull())
				failExpected(value, context, "an object");

			if (plainOnly && (value.IsArray() || value.IsFunction()))
				failExpected(value, context, "an object");

			if (coerce)
				return value.ToObject();

			if (!value.IsObject())
				failExpected(value, context, "an object");

			return value.As<Napi::Object>();
		}

		inline void validateKnownFields(const Napi::Object &object, const ParseContext &context, const std::set<std::string> &knownFields)
		{
			Napi::Array names = object.GetPropertyNames();

			for (std::uint32_t i = 0; i < names.Length(); ++i)
			{
				std::string name = names.Get(i).ToString().Utf8Value();

				if (!knownFields.contains(name))
					throw Napi::TypeError::New(object.Env(), context.child(name).path + " is not a recognized field");
			}
		}

		template <auto MemberPointer>
		struct MemberPointerTraits;

		template <typename Owner, typename Member, Member Owner::*MemberPointer>
		struct MemberPointerTraits<MemberPointer>
		{
			using owner_type = Owner;
			using member_type = Member;
		};

		template <typename SchemaT>
		struct AcceptsMissing : std::false_type
		{
		};

		template <typename SchemaT>
		concept CoercibleSchema = requires(const SchemaT &schema) {
			{ schema.coerce() };
		};
	}

	template <typename InnerSchema>
	class OptionalSchema;

	template <typename InnerSchema>
	class DefaultSchema;

	template <typename Derived, typename Result>
	class Schema
	{
	public:
		using result_type = Result;

		Result parse(const Napi::Value &value) const
		{
			return derived().parseValue(value, ParseContext{path_});
		}

		Result parseAt(const Napi::Value &value, const ParseContext &context) const
		{
			return derived().parseValue(value, context);
		}

		Derived withPath(std::string path) const
		{
			auto copy = derived();
			copy.path_ = std::move(path);
			return copy;
		}

		const std::string &path() const
		{
			return path_;
		}

		OptionalSchema<Derived> optional() const
		{
			return OptionalSchema<Derived>(derived());
		}

		template <typename DefaultValue>
		DefaultSchema<Derived> defaultTo(DefaultValue &&value) const
		{
			return DefaultSchema<Derived>(derived(), Result(std::forward<DefaultValue>(value)));
		}

	protected:
		std::string path_ = "$";

	private:
		const Derived &derived() const
		{
			return static_cast<const Derived &>(*this);
		}
	};

	template <typename Owner>
	class Field
	{
	public:
		using ApplyFunction = std::function<void(Owner &, const Napi::Object &, const ParseContext &)>;

		Field(std::string name, ApplyFunction apply) : name_(std::move(name)), apply_(std::move(apply))
		{
		}

		const std::string &name() const
		{
			return name_;
		}

		void apply(Owner &owner, const Napi::Object &object, const ParseContext &context) const
		{
			apply_(owner, object, context);
		}

	private:
		std::string name_;
		ApplyFunction apply_;
	};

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

	class NativeObjectSchema : public Schema<NativeObjectSchema, Napi::Object>
	{
	public:
		Napi::Object parseValue(const Napi::Value &value, const ParseContext &context) const
		{
			return detail::objectFromValue(value, context, coerce_, plainOnly_);
		}

		NativeObjectSchema coerce() const
		{
			auto copy = *this;
			copy.coerce_ = true;
			return copy;
		}

		NativeObjectSchema strict() const
		{
			auto copy = *this;
			copy.plainOnly_ = true;
			return copy;
		}

		NativeObjectSchema loose() const
		{
			auto copy = *this;
			copy.plainOnly_ = false;
			return copy;
		}

	private:
		bool coerce_ = false;
		bool plainOnly_ = true;
	};

	template <typename InnerSchema>
	class OptionalSchema : public Schema<OptionalSchema<InnerSchema>, std::optional<typename InnerSchema::result_type>>
	{
	public:
		using inner_schema_type = InnerSchema;
		using inner_type = typename InnerSchema::result_type;
		using result_type = std::optional<inner_type>;

		explicit OptionalSchema(InnerSchema inner) : inner_(std::move(inner))
		{
		}

		result_type parseValue(const Napi::Value &value, const ParseContext &context) const
		{
			if (value.IsUndefined() || value.IsNull())
				return std::nullopt;

			return inner_.parseAt(value, context);
		}

		auto coerce() const
			requires detail::CoercibleSchema<InnerSchema>
		{
			return OptionalSchema<decltype(inner_.coerce())>(inner_.coerce());
		}

	private:
		InnerSchema inner_;
	};

	template <typename InnerSchema>
	class DefaultSchema : public Schema<DefaultSchema<InnerSchema>, typename InnerSchema::result_type>
	{
	public:
		using inner_schema_type = InnerSchema;
		using result_type = typename InnerSchema::result_type;

		DefaultSchema(InnerSchema inner, result_type fallback) : inner_(std::move(inner)), fallback_(std::move(fallback))
		{
		}

		result_type parseValue(const Napi::Value &value, const ParseContext &context) const
		{
			if (value.IsUndefined() || value.IsNull())
				return fallback_;

			return inner_.parseAt(value, context);
		}

		auto coerce() const
			requires detail::CoercibleSchema<InnerSchema>
		{
			auto coerced = inner_.coerce();
			return DefaultSchema<decltype(coerced)>(std::move(coerced), fallback_);
		}

	private:
		InnerSchema inner_;
		result_type fallback_;
	};

	template <typename Getter>
	class LazySchema : public Schema<
						   LazySchema<Getter>,
						   typename std::remove_cvref_t<std::invoke_result_t<Getter>>::result_type>
	{
	public:
		using schema_type = std::remove_cvref_t<std::invoke_result_t<Getter>>;
		using result_type = typename schema_type::result_type;

		explicit LazySchema(Getter getter) : getter_(std::move(getter))
		{
		}

		result_type parseValue(const Napi::Value &value, const ParseContext &context) const
		{
			return std::invoke(getter_).parseAt(value, context);
		}

	private:
		Getter getter_;
	};

	namespace detail
	{
		template <typename InnerSchema>
		struct AcceptsMissing<OptionalSchema<InnerSchema>> : std::true_type
		{
		};

		template <typename InnerSchema>
		struct AcceptsMissing<DefaultSchema<InnerSchema>> : std::true_type
		{
		};
	}

	template <typename InnerSchema>
	class ArraySchema : public Schema<ArraySchema<InnerSchema>, std::vector<typename InnerSchema::result_type>>
	{
	public:
		using inner_schema_type = InnerSchema;
		using value_type = typename InnerSchema::result_type;
		using result_type = std::vector<value_type>;

		explicit ArraySchema(InnerSchema inner) : inner_(std::move(inner))
		{
		}

		result_type parseValue(const Napi::Value &value, const ParseContext &context) const
		{
			if (!value.IsArray())
				detail::failExpected(value, context, "an array");

			Napi::Array array = value.As<Napi::Array>();

			result_type result;
			result.reserve(array.Length());

			for (std::uint32_t i = 0; i < array.Length(); ++i)
				result.push_back(inner_.parseAt(array.Get(i), context.index(i)));

			return result;
		}

	private:
		InnerSchema inner_;
	};

	template <typename T>
	class ObjectSchema : public Schema<ObjectSchema<T>, T>
	{
	public:
		using result_type = T;

		ObjectSchema() = default;

		ObjectSchema(std::initializer_list<Field<T>> fields) : fields_(fields)
		{
			for (const auto &field : fields_)
			{
				if (!knownFields_.insert(field.name()).second)
					throw std::invalid_argument("duplicate schema field: " + field.name());
			}
		}

		T parseValue(const Napi::Value &value, const ParseContext &context) const
		{
			static_assert(std::is_default_constructible_v<T>, "schema::object<T>() requires T to be default-constructible");

			Napi::Object object = detail::objectFromValue(value, context, coerce_, true);

			if (strict_)
				detail::validateKnownFields(object, context, knownFields_);

			T result{};

			for (const auto &field : fields_)
				field.apply(result, object, context);

			return result;
		}

		ObjectSchema coerce() const
		{
			auto copy = *this;
			copy.coerce_ = true;
			return copy;
		}

		ObjectSchema strict() const
		{
			auto copy = *this;
			copy.strict_ = true;
			return copy;
		}

		ObjectSchema loose() const
		{
			auto copy = *this;
			copy.strict_ = false;
			return copy;
		}

	private:
		std::vector<Field<T>> fields_;
		std::set<std::string> knownFields_;
		bool coerce_ = false;
		bool strict_ = true;
	};

	class ValueSchema : public Schema<ValueSchema, Napi::Value>
	{
	public:
		Napi::Value parseValue(const Napi::Value &value, const ParseContext &) const
		{
			return value;
		}
	};

	template <typename... Schemas>
	class VariantSchema : public Schema<VariantSchema<Schemas...>, std::variant<typename Schemas::result_type...>>
	{
	public:
		using result_type = std::variant<typename Schemas::result_type...>;

		explicit VariantSchema(Schemas... schemas) : schemas_(std::move(schemas)...)
		{
			static_assert(sizeof...(Schemas) > 0, "schema::variant() requires at least one schema");
		}

		result_type parseValue(const Napi::Value &value, const ParseContext &context) const
		{
			std::vector<std::string> errors;
			errors.reserve(sizeof...(Schemas));

			return parseOne<0>(value, context, errors);
		}

	private:
		template <std::size_t Index>
		result_type parseOne(const Napi::Value &value, const ParseContext &context, std::vector<std::string> &errors) const
		{
			if constexpr (Index >= sizeof...(Schemas))
			{
				std::string message = "does not match any allowed type";

				if (!errors.empty())
				{
					message += ":";

					for (const auto &error : errors)
						message += "\n  - " + error;
				}

				detail::fail(value.Env(), context, message);
			}
			else
			{
				const auto &schema = std::get<Index>(schemas_);

				try
				{
					using Parsed = typename std::decay_t<decltype(schema)>::result_type;
					return result_type(std::in_place_type<Parsed>, schema.parseAt(value, context));
				}
				catch (const Napi::Error &error)
				{
					errors.push_back(error.Message());
					return parseOne<Index + 1>(value, context, errors);
				}
			}
		}

		std::tuple<Schemas...> schemas_;
	};

	template <auto MemberPointer, typename InnerSchema>
	auto field(std::string name, InnerSchema inner)
	{
		using Traits = detail::MemberPointerTraits<MemberPointer>;
		using Owner = typename Traits::owner_type;
		using Member = typename Traits::member_type;
		using SchemaT = std::decay_t<InnerSchema>;
		using Parsed = typename SchemaT::result_type;

		static_assert(std::is_assignable_v<Member &, Parsed>, "schema::field member type is not assignable from the schema result type");

		auto apply = [name, inner = SchemaT(std::move(inner))](Owner &owner, const Napi::Object &object, const ParseContext &context)
		{
			ParseContext fieldContext = context.child(name);
			Napi::Value value = object.Get(name);

			if (value.IsUndefined() && !detail::AcceptsMissing<SchemaT>::value)
				detail::fail(object.Env(), fieldContext, "is required");

			owner.*MemberPointer = inner.parseAt(value, fieldContext);
		};

		return Field<Owner>(std::move(name), std::move(apply));
	}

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

	inline NativeObjectSchema object()
	{
		return NativeObjectSchema{};
	}

	template <typename T>
	ObjectSchema<T> object(std::initializer_list<Field<T>> fields)
	{
		return ObjectSchema<T>(fields);
	}

	template <typename InnerSchema>
	ArraySchema<std::decay_t<InnerSchema>> array(InnerSchema inner)
	{
		return ArraySchema<std::decay_t<InnerSchema>>(std::move(inner));
	}

	inline ValueSchema js_value()
	{
		return ValueSchema{};
	}

	template <typename... Schemas>
	VariantSchema<std::decay_t<Schemas>...> variant(Schemas... schemas)
	{
		return VariantSchema<std::decay_t<Schemas>...>(std::move(schemas)...);
	}

	template <typename Getter>
	LazySchema<std::decay_t<Getter>> lazy(Getter getter)
	{
		return LazySchema<std::decay_t<Getter>>(std::move(getter));
	}
}
