#pragma once

#include "context.hxx"

#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace schema {
template <typename InnerSchema> class OptionalSchema;

template <typename InnerSchema> class DefaultSchema;

namespace detail {
template <typename SchemaT> struct AcceptsMissing : std::false_type {};

template <typename InnerSchema> struct AcceptsMissing<OptionalSchema<InnerSchema>> : std::true_type {};

template <typename InnerSchema> struct AcceptsMissing<DefaultSchema<InnerSchema>> : std::true_type {};

template <typename SchemaT>
concept CoercibleSchema = requires(const SchemaT &schema) {
	{ schema.coerce() };
};
} // namespace detail

template <typename Derived, typename Result> class Schema {
  public:
	using result_type = Result;

	Result parse(const Napi::Value &value) const {
		return derived().parseValue(value, ParseContext{std::string(derived().rootPath())});
	}

	/**
	 * The path `parse` reports errors relative to.
	 */
	constexpr std::string_view rootPath() const {
		return "$";
	}

	Result parseAt(const Napi::Value &value, const ParseContext &context) const {
		return derived().parseValue(value, context);
	}

	constexpr OptionalSchema<Derived> optional() const {
		return OptionalSchema<Derived>(derived());
	}

	template <typename DefaultValue> constexpr DefaultSchema<Derived> defaultTo(DefaultValue &&value) const {
		return DefaultSchema<Derived>(derived(), Result(std::forward<DefaultValue>(value)));
	}

  private:
	constexpr const Derived &derived() const {
		return static_cast<const Derived &>(*this);
	}
};

template <typename InnerSchema>
class OptionalSchema : public Schema<OptionalSchema<InnerSchema>, std::optional<typename InnerSchema::result_type>> {
  public:
	using inner_schema_type = InnerSchema;
	using inner_type = typename InnerSchema::result_type;
	using result_type = std::optional<inner_type>;

	explicit constexpr OptionalSchema(InnerSchema inner) : inner(std::move(inner)) {
	}

	result_type parseValue(const Napi::Value &value, const ParseContext &context) const {
		if (value.IsUndefined() || value.IsNull())
			return std::nullopt;

		return inner.parseAt(value, context);
	}

	constexpr auto coerce() const
		requires detail::CoercibleSchema<InnerSchema>
	{
		return OptionalSchema<decltype(inner.coerce())>(inner.coerce());
	}

	constexpr std::string_view rootPath() const {
		return inner.rootPath();
	}

	InnerSchema inner;
};

template <typename InnerSchema>
class DefaultSchema : public Schema<DefaultSchema<InnerSchema>, typename InnerSchema::result_type> {
  public:
	using inner_schema_type = InnerSchema;
	using result_type = typename InnerSchema::result_type;

	constexpr DefaultSchema(InnerSchema inner, result_type fallback)
		: inner(std::move(inner)), fallback(std::move(fallback)) {
	}

	result_type parseValue(const Napi::Value &value, const ParseContext &context) const {
		if (value.IsUndefined() || value.IsNull())
			return fallback;

		return inner.parseAt(value, context);
	}

	constexpr auto coerce() const
		requires detail::CoercibleSchema<InnerSchema>
	{
		auto coerced = inner.coerce();
		return DefaultSchema<decltype(coerced)>(std::move(coerced), fallback);
	}

	constexpr std::string_view rootPath() const {
		return inner.rootPath();
	}

	InnerSchema inner;
	result_type fallback;
};
} // namespace schema
