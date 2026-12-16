#pragma once

#include "schema.hxx"

#include <functional>
#include <type_traits>
#include <utility>

namespace schema
{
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

	template <typename Getter>
	LazySchema<std::decay_t<Getter>> lazy(Getter getter)
	{
		return LazySchema<std::decay_t<Getter>>(std::move(getter));
	}
}
