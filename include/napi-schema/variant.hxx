#pragma once

#include "schema.hxx"

#include <cstddef>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace schema {
namespace detail {
template <typename... Schemas> struct SchemaList {};

template <typename Head, typename... Tail> struct SchemaList<Head, Tail...> {
	Head head;
	SchemaList<Tail...> tail;
};

constexpr SchemaList<> makeSchemaList() {
	return {};
}

template <typename Head, typename... Tail> constexpr SchemaList<Head, Tail...> makeSchemaList(Head head, Tail... tail) {
	return {std::move(head), makeSchemaList(std::move(tail)...)};
}

template <std::size_t Index, typename Head, typename... Tail>
constexpr const auto &schemaAt(const SchemaList<Head, Tail...> &list) {
	if constexpr (Index == 0)
		return list.head;
	else
		return schemaAt<Index - 1>(list.tail);
}
} // namespace detail

template <typename... Schemas>
class VariantSchema : public Schema<VariantSchema<Schemas...>, std::variant<typename Schemas::result_type...>> {
  public:
	using result_type = std::variant<typename Schemas::result_type...>;

	explicit constexpr VariantSchema(Schemas... schemas) : alternatives(detail::makeSchemaList(std::move(schemas)...)) {
		static_assert(sizeof...(Schemas) > 0, "schema::variant() requires at least one schema");
	}

	result_type parseValue(const Napi::Value &value, const ParseContext &context) const {
		std::vector<std::string> errors;
		errors.reserve(sizeof...(Schemas));

		return parseOne<0>(value, context, errors);
	}

  private:
	template <std::size_t Index>
	result_type parseOne(
		const Napi::Value &value,
		const ParseContext &context,
		std::vector<std::string> &errors
	) const {
		if constexpr (Index >= sizeof...(Schemas)) {
			std::string message = "does not match any allowed type";

			if (!errors.empty()) {
				message += ":";

				for (const auto &error : errors)
					message += "\n  - " + error;
			}

			detail::fail(value.Env(), context, message);
		} else {
			const auto &schema = detail::schemaAt<Index>(alternatives);

			try {
				using Parsed = typename std::decay_t<decltype(schema)>::result_type;
				return result_type(std::in_place_type<Parsed>, schema.parseAt(value, context));
			} catch (const Napi::Error &error) {
				errors.push_back(error.Message());
				return parseOne<Index + 1>(value, context, errors);
			}
		}
	}

  public:
	detail::SchemaList<Schemas...> alternatives;
};

template <typename... Schemas> constexpr VariantSchema<std::decay_t<Schemas>...> variant(Schemas... schemas) {
	return VariantSchema<std::decay_t<Schemas>...>(std::move(schemas)...);
}
} // namespace schema
