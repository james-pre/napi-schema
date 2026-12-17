#pragma once

#include "object.hxx"

#if defined(__cpp_impl_reflection)

#include <meta>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace schema {
/**
 * Object parsing options, used as an annotation on a struct to set the defaults for `schema::object<T>()`.
 */
struct ObjectOptions {
	bool coerced = false;
	bool allowUnknown = false;
	bool emptyWhenMissing = false;

	constexpr ObjectOptions coerce() const {
		auto copy = *this;
		copy.coerced = true;
		return copy;
	}

	constexpr ObjectOptions strict() const {
		auto copy = *this;
		copy.allowUnknown = false;
		return copy;
	}

	constexpr ObjectOptions loose() const {
		auto copy = *this;
		copy.allowUnknown = true;
		return copy;
	}

	constexpr ObjectOptions orEmpty() const {
		auto copy = *this;
		copy.emptyWhenMissing = true;
		return copy;
	}
};

constexpr ObjectOptions object() {
	return ObjectOptions{};
}

namespace detail {
enum class Setting : unsigned char { inherit, off, on };

constexpr bool resolve(Setting setting, bool fallback) {
	if (setting == Setting::inherit)
		return fallback;

	return setting == Setting::on;
}

template <typename T>
concept SchemaType = requires { typename T::result_type; } && std::is_base_of_v<Schema<T, typename T::result_type>, T>;

template <typename T> constexpr bool isSchema = SchemaType<T>;

consteval std::meta::info annotationType(std::meta::info annotation) {
	return std::meta::remove_cv(std::meta::type_of(annotation));
}

consteval std::vector<std::meta::info> schemaAnnotations(std::meta::info member) {
	std::vector<std::meta::info> found;

	for (std::meta::info annotation : std::meta::annotations_of(member)) {
		if (std::meta::extract<bool>(std::meta::substitute(
				^^isSchema,
				{
					annotationType(annotation)
				}
			)))
			found.push_back(annotation);
	}

	return found;
}

template <typename T> consteval std::span<const std::meta::info> schemaMembers() {
	std::vector<std::meta::info> members;

	for (std::meta::info member : std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unchecked())) {
		if (!schemaAnnotations(member).empty())
			members.push_back(member);
	}

	return std::define_static_array(members);
}

template <typename T> consteval ObjectOptions objectOptions() {
	std::vector<std::meta::info> found = std::meta::annotations_of_with_type(^^T, ^^ObjectOptions);

	if (found.empty())
		return ObjectOptions{};

	return std::meta::extract<ObjectOptions>(found.front());
}

template <typename T> const std::set<std::string> &knownFields() {
	static const std::set<std::string> names = [] {
		std::set<std::string> names;

		template for (constexpr std::meta::info member : schemaMembers<T>())
			names.emplace(std::meta::identifier_of(member));

		return names;
	}();

	return names;
}

/**
 * Parses one annotated member; a missing value keeps the member's default member initializer if it has one.
 */
template <std::meta::info Member, typename Owner>
void parseMember(Owner &owner, const Napi::Object &object, const ParseContext &context) {
	static_assert(schemaAnnotations(Member).size() == 1, "a member can only have one schema annotation");

	constexpr std::meta::info annotation = schemaAnnotations(Member).front();
	using SchemaT = typename[:annotationType(annotation):];
	using MemberT = typename[:std::meta::type_of(Member):];
	using Parsed = typename SchemaT::result_type;

	static_assert(
		std::is_convertible_v<Parsed, MemberT> && std::is_assignable_v<MemberT &, Parsed>,
		"schema annotation result type is not assignable to the member type"
	);

	constexpr SchemaT schema = std::meta::extract<SchemaT>(annotation);
	constexpr std::string_view name = std::meta::identifier_of(Member);

	ParseContext fieldContext = context.child(name);
	Napi::Value value = object.Get(std::string(name));

	if (value.IsUndefined()) {
		if constexpr (std::meta::has_default_member_initializer(Member))
			return;
		else if constexpr (!schema.acceptsMissing())
			fail(object.Env(), fieldContext, "is required");
	}

	owner.[:Member:] = schema.parseAt(value, fieldContext);
}
} // namespace detail

/**
 * Parses `T` from the members of `T` annotated with a schema, using each member's name as its key.
 */
template <typename T> class ReflectedObjectSchema : public Schema<ReflectedObjectSchema<T>, T> {
  public:
	using result_type = T;

	T parseValue(const Napi::Value &value, const ParseContext &context) const {
		static_assert(std::is_default_constructible_v<T>, "schema::object<T>() requires T to be default-constructible");

		constexpr ObjectOptions defaults = detail::objectOptions<T>();

		if (acceptsMissing() && (value.IsUndefined() || value.IsNull()))
			return parseValue(Napi::Object::New(value.Env()), context);

		Napi::Object object = detail::objectFromValue(value, context, detail::resolve(coerced, defaults.coerced), true);

		if (!detail::resolve(allowUnknown, defaults.allowUnknown))
			detail::validateKnownFields(object, context, detail::knownFields<T>());

		T result{};

		template for (constexpr std::meta::info member : detail::schemaMembers<T>())
			detail::parseMember<member>(result, object, context);

		return result;
	}

	constexpr std::string_view rootPath() const {
		if constexpr (std::meta::has_identifier(^^T))
			return std::meta::identifier_of(^^T);
		else
			return "$";
	}

	constexpr bool acceptsMissing() const {
		return detail::resolve(emptyWhenMissing, detail::objectOptions<T>().emptyWhenMissing);
	}

	constexpr ReflectedObjectSchema coerce() const {
		auto copy = *this;
		copy.coerced = detail::Setting::on;
		return copy;
	}

	constexpr ReflectedObjectSchema strict() const {
		auto copy = *this;
		copy.allowUnknown = detail::Setting::off;
		return copy;
	}

	constexpr ReflectedObjectSchema loose() const {
		auto copy = *this;
		copy.allowUnknown = detail::Setting::on;
		return copy;
	}

	/**
	 * Parses a missing value (`undefined` or `null`) as an empty object, so member defaults still apply.
	 */
	constexpr ReflectedObjectSchema orEmpty() const {
		auto copy = *this;
		copy.emptyWhenMissing = detail::Setting::on;
		return copy;
	}

	detail::Setting coerced = detail::Setting::inherit;
	detail::Setting allowUnknown = detail::Setting::inherit;
	detail::Setting emptyWhenMissing = detail::Setting::inherit;
};

template <typename T> constexpr ReflectedObjectSchema<T> object() {
	return ReflectedObjectSchema<T>{};
}

template <typename T> T parse(const Napi::Value &value) {
	return ReflectedObjectSchema<T>{}.parse(value);
}
} // namespace schema

#endif
