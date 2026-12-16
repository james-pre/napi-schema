#pragma once

#include "schema.hxx"

#include <functional>
#include <type_traits>
#include <utility>

namespace schema {
template <typename Getter>
class LazySchema
	: public Schema<LazySchema<Getter>, typename std::remove_cvref_t<std::invoke_result_t<Getter>>::result_type> {
  public:
	using schema_type = std::remove_cvref_t<std::invoke_result_t<Getter>>;
	using result_type = typename schema_type::result_type;

	explicit constexpr LazySchema(Getter getter) : getter(std::move(getter)) {
	}

	result_type parseValue(const Napi::Value &value, const ParseContext &context) const {
		return std::invoke(getter).parseAt(value, context);
	}

	Getter getter;
};

template <typename Getter> constexpr LazySchema<std::decay_t<Getter>> lazy(Getter getter) {
	return LazySchema<std::decay_t<Getter>>(std::move(getter));
}
} // namespace schema
