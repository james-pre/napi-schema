#pragma once

#include "schema.hxx"

#include <cstdint>
#include <type_traits>
#include <utility>
#include <vector>

namespace schema
{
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

	template <typename InnerSchema>
	ArraySchema<std::decay_t<InnerSchema>> array(InnerSchema inner)
	{
		return ArraySchema<std::decay_t<InnerSchema>>(std::move(inner));
	}
}
