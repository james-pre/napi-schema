#pragma once

#include "context.hxx"

#include <optional>
#include <string>
#include <type_traits>
#include <utility>

namespace schema
{
	template <typename InnerSchema>
	class OptionalSchema;

	template <typename InnerSchema>
	class DefaultSchema;

	namespace detail
	{
		template <typename SchemaT>
		struct AcceptsMissing : std::false_type
		{
		};

		template <typename InnerSchema>
		struct AcceptsMissing<OptionalSchema<InnerSchema>> : std::true_type
		{
		};

		template <typename InnerSchema>
		struct AcceptsMissing<DefaultSchema<InnerSchema>> : std::true_type
		{
		};

		template <typename SchemaT>
		concept CoercibleSchema = requires(const SchemaT &schema) {
			{ schema.coerce() };
		};
	}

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
}
